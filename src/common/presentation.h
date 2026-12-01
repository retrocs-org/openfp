/* SPDX-License-Identifier: MIT
 * Read-only presentation of existing state; excluded from simulation/checksums. */
#ifndef OFP_PRESENTATION_H
#define OFP_PRESENTATION_H
#include <stdio.h>
#include <string.h>
#include "common/client.h"

typedef struct { char text[64]; int percent; } ConnectionFeedback;
static inline ConnectionFeedback connection_feedback(const NetClient *c, uint32_t tick, uint32_t now, int retrying)
{
    ConnectionFeedback f;
    f.text[0] = 0; f.percent = -1;
    if (retrying && (c->state == NC_FAILED || c->state == NC_CONNECTING))
        snprintf(f.text, sizeof f.text, "RECONNECTING TO SERVER...");
    else if (c->state == NC_CONNECTING) {
        if (c->queue_place) snprintf(f.text, sizeof f.text, "SERVER FULL - QUEUE POSITION %d", c->queue_place);
        else snprintf(f.text, sizeof f.text, "CONNECTING TO SERVER...");
    } else if (c->state == NC_LOADING) {
        if (c->map_len && c->map_got < c->map_len) {
            f.percent = (int)((uint64_t)c->map_got * 100 / c->map_len);
            snprintf(f.text, sizeof f.text, "DOWNLOADING MAP - %d%%", f.percent);
        } else snprintf(f.text, sizeof f.text, "MAP READY - WAITING FOR PLAYERS");
    } else if (c->state == NC_RUNNING) {
        if (c->catch_to > tick) {
            f.percent = (int)((uint64_t)tick * 100 / c->catch_to);
            snprintf(f.text, sizeof f.text, "CATCHING UP WITH MATCH - %d%%", f.percent);
        } else if (c->heard && (uint32_t)(now - c->heard) > 1500)
            snprintf(f.text, sizeof f.text, "WAITING FOR SERVER...");
    } else if (c->state == NC_LOBBY) {
        if (c->countdown > 0) snprintf(f.text, sizeof f.text, "MATCH STARTS IN %d", c->countdown);
        else snprintf(f.text, sizeof f.text, "WAITING FOR PLAYERS TO GET READY");
    }
    return f;
}

typedef struct {
    uint32_t tick, until;
    int initialized, team;
    uint16_t saved[MAX_TANKS], captured[MAX_TANKS];
    uint8_t flag[2], home[2], contested[MAX_CP];
    int8_t owner[MAX_CP];
    char text[40];
} ObjectiveFeedback;
static inline void objective_reset(ObjectiveFeedback *f) { memset(f, 0, sizeof *f); }
static inline int objective_observe(ObjectiveFeedback *f, const Game *g)
{
    char text[40] = "";
    int i, team = -1, priority = 0;
    int fresh = !f->initialized || g->tick < f->tick || g->tick - f->tick > 5 * TICK_RATE;
    if (!fresh && g->tick == f->tick) return 0;
    for (i = 0; i < g->num_tanks; i++) {
        const Tank *t = &g->tanks[i];
        if (!fresh && t->saved > f->saved[i] && priority < 1) {
            snprintf(text, sizeof text, "%u SOLDIER%s RESCUED", (unsigned)(t->saved - f->saved[i]), t->saved - f->saved[i] == 1 ? "" : "S"); team = t->team & 1; priority = 1;
        }
        if (!fresh && t->flags_captured > f->captured[i]) {
            snprintf(text, sizeof text, "%s CAPTURED THE FLAG", (t->team & 1) ? "FORTRESS" : "CAMP"); team = t->team & 1; priority = 4;
        }
        f->saved[i] = t->saved; f->captured[i] = t->flags_captured;
    }
    for (i = 0; i < 2; i++) {
        int home = g->flags[i].x == g->flags[i].home_x && g->flags[i].y == g->flags[i].home_y;
        if (!fresh && !g->map.arena && !(g->extras & (EXTRA_NOFLAGS | EXTRA_KILLCONF | EXTRA_HARDPOINT)) &&
            (f->flag[i] != g->flags[i].state || (home && !f->home[i])) && priority < 3) {
            int state = g->flags[i].state;
            snprintf(text, sizeof text, "%s FLAG %s", i ? "FORTRESS" : "CAMP", state == FLAG_CARRIED ? "TAKEN" : home ? (f->flag[i] == FLAG_HIDDEN ? "REVEALED" : "RETURNED") : "DROPPED");
            team = state == FLAG_CARRIED ? 1 - i : i; priority = 3;
        }
        f->flag[i] = g->flags[i].state; f->home[i] = (uint8_t)home;
    }
    for (i = 0; i < g->num_cp; i++) {
        int k, on[2] = {0, 0};
        int cx = g->cp_tx[i] * TILE_SIZE + TILE_SIZE / 2, cy = g->cp_ty[i] * TILE_SIZE + TILE_SIZE / 2;
        for (k = 0; k < g->num_tanks; k++) {
            const Tank *t = &g->tanks[k];
            int dx = fx_to_int(t->x) - cx, dy = fx_to_int(t->y) - cy;
            if (dx <= -CP_RADIUS * TILE_SIZE || dx >= CP_RADIUS * TILE_SIZE || dy <= -CP_RADIUS * TILE_SIZE || dy >= CP_RADIUS * TILE_SIZE) continue;
            if (t->active && !t->respawn && dx * dx + dy * dy < (CP_RADIUS * TILE_SIZE) * (CP_RADIUS * TILE_SIZE)) on[t->team & 1] = 1;
        }
        if (!fresh && (g->extras & EXTRA_CONQUEST) && g->cp_owner[i] >= 0 && f->owner[i] != g->cp_owner[i] && priority < 2) {
            snprintf(text, sizeof text, "CHECKPOINT %d CAPTURED", i + 1); team = g->cp_owner[i]; priority = 2;
        } else if (!fresh && ((g->extras & EXTRA_CONQUEST) || ((g->extras & EXTRA_HARDPOINT) && g->hp_active == i)) && on[0] && on[1] && !f->contested[i] && priority < 1) {
            snprintf(text, sizeof text, "CHECKPOINT %d CONTESTED", i + 1); team = -1; priority = 1;
        }
        f->owner[i] = g->cp_owner[i]; f->contested[i] = on[0] && on[1];
    }
    if (fresh) f->text[0] = 0;
    f->initialized = 1; f->tick = g->tick;
    if (text[0]) { snprintf(f->text, sizeof f->text, "%s", text); f->team = team; f->until = g->tick + 2 * TICK_RATE; return 1; }
    return 0;
}
static inline int objective_visible(const ObjectiveFeedback *f, uint32_t tick)
{ return f->text[0] && (int32_t)(f->until - tick) > 0; }
#endif
