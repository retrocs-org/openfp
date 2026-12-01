/* SPDX-License-Identifier: MIT */
#include "common/endurance.h"
#include "common/build_info.h"
#include "common/server.h"
#include <string.h>

static void sample(FILE *f, const EnduranceOptions *o, unsigned cycle, const char *event,
                   const NetClient *c, const Game *g, unsigned long memory, unsigned long aux)
{
    fprintf(f, "%s,%s,%u,%s,%u,%u,%u,%08x,%u,%08x,%d,%lu,%lu\n", o->platform,
            OFP_SOURCE_REVISION, cycle, event, (unsigned)c->assignment, (unsigned)c->ms.seed,
            (unsigned)c->ms.biome, (unsigned)c->map_hash, (unsigned)g->tick,
            (unsigned)game_checksum(g), c->rtt, memory, aux);
    fflush(f);
}

int endurance_run(Game *g, NetClient *c, const EnduranceOptions *o,
                  FILE *report, EndurancePump pump, void *ctx)
{
    uint8_t key[32];
    unsigned cycle;
    uint32_t previous_match = 0;
    int failed = 0;
    unsigned long memory = 0, aux = 0;
    if (!o || !o->host || !o->name || !o->platform || !report || !o->cycles ||
        o->cycles > 10000 || !o->timeout_ms) return -1;
    net_random(key, sizeof key);
    memset(c, 0, sizeof *c); c->sock = -1;
    fprintf(report, "platform,revision,cycle,event,assignment,seed,world,match_hash,tick,checksum,rtt_ms,memory,aux_memory\n");
    for (cycle = 1; cycle <= o->cycles && !failed; cycle++) {
        uint32_t start = net_ms(), next = 0, last_sample = start, lobby_at = 0;
        uint32_t match_id = 0, seed = 0, hash = 0;
        uint32_t reconnect_at = o->reconnect_tick;
        int playing = 0, reconnected = 0, returning = 0, finished = 0, chat = 0, side = 0;
        memset(g, 0, sizeof *g);
        if (netc_open(c, o->host, o->port, o->name, o->password ? o->password : "", key,
                      TANK_MEDIUM, STEER_TANK)) { failed = 1; break; }
        while (!finished && !failed) {
            uint32_t now = net_ms();
            int state;
            if (pump && pump(ctx, g, c, cycle, &memory, &aux)) {
                sample(report, o, cycle, "cancelled", c, g, memory, aux); failed = 1; break;
            }
            state = netc_step(c);
            if (now - start > o->timeout_ms) {
                sample(report, o, cycle, "timeout", c, g, memory, aux); failed = 1; break;
            }
            if (state == NC_FAILED || c->reason == NR_DESYNC || netc_take_restart(c)) {
                sample(report, o, cycle, "network_or_desync_failure", c, g, memory, aux); failed = 1; break;
            }
            if (state == NC_LOBBY) {
                if (returning) {
                    if (c->server_state == SRV_LOBBY) {
                        previous_match = match_id; finished = 1;
                        sample(report, o, cycle, "completed", c, g, memory, aux);
                    }
                    net_sleep(2); continue;
                }
                if (!lobby_at) {
                    lobby_at = now;
                    netc_chat(c, "OpenFP endurance check");
                    /* Switch both ways, then auto-balance; do this before READY. */
                    netc_side(c, SIDE_CAMP); side = 1;
                    sample(report, o, cycle, "lobby", c, g, memory, aux);
                }
                if (side == 1 && now - lobby_at >= 100) { netc_side(c, SIDE_FORTRESS); side = 2; }
                if (side == 2 && now - lobby_at >= 200) { netc_side(c, SIDE_ANY); side = 3; }
                if (!c->out_text[0]) chat = 1;
                if (side == 3 && chat && !c->ready) netc_ready(c, 1, (int)(cycle % 3));
                if (reconnected && c->server_state == SRV_RUNNING) netc_join(c, 1);
            }
            if (state == NC_RUNNING && !playing) {
                if (match_start(g, &c->ms, c->map_len ? c->map : NULL) ||
                    g->num_tanks != c->tanks || g->biome != c->ms.biome ||
                    match_hash(&c->ms, c->map_len ? c->map : NULL) != c->map_hash) {
                    sample(report, o, cycle, "match_mismatch", c, g, memory, aux); failed = 1; break;
                }
                if (reconnected && (match_id != c->assignment || seed != c->ms.seed || hash != c->map_hash)) {
                    sample(report, o, cycle, "rejoin_mismatch", c, g, memory, aux); failed = 1; break;
                }
                if (!reconnected && previous_match && previous_match == c->assignment) {
                    sample(report, o, cycle, "stale_match", c, g, memory, aux); failed = 1; break;
                }
                if (!reconnected && o->reconnect_tick)
                    reconnect_at += (uint32_t)(c->slot % MATCH_PLAYERS) * TICK_RATE;
                match_id = c->assignment; seed = c->ms.seed; hash = c->map_hash;
                playing = 1; next = 0;
                sample(report, o, cycle, reconnected ? "rejoined" : "started", c, g, memory, aux);
            }
            if (playing && !returning && (state == NC_RUNNING || state == NC_ENDED)) {
                InputBits inputs[MAX_TANKS];
                int steps = 0;
                while (state == NC_RUNNING && c->slot != 255 && c->mine_hi <= next + (uint32_t)c->delay + 2) {
                    uint32_t t = c->mine_hi;
                    netc_input(c, t, (InputBits)(IN_FIRE | ((t / 80) % 2 ? IN_UP : IN_RIGHT)));
                }
                while ((state == NC_ENDED || steps++ < 16) && netc_tick(c, next, inputs)) {
                    game_tick(g, inputs);
                    if ((next + 1) % NET_CHECK_EVERY == 0) {
                        if (c->slot != 255) netc_check(c, next, game_checksum(g));
                        sample(report, o, cycle, "checkpoint", c, g, memory, aux);
                    }
                    next++;
                }
                if (state == NC_RUNNING && !reconnected && o->reconnect_tick && next >= reconnect_at &&
                    (g->winner < 0 && !g->time_up)) {
                    sample(report, o, cycle, "disconnect", c, g, memory, aux);
                    netc_close(c); netc_close(c); /* also checks idempotent cleanup */
                    if (netc_open(c, o->host, o->port, o->name, o->password ? o->password : "",
                                  key, TANK_MEDIUM, STEER_TANK)) { failed = 1; break; }
                    reconnected = 1; playing = 0; lobby_at = 0;
                }
            }
            if (playing && state == NC_ENDED && !returning) {
                if (g->winner < 0 && !g->time_up && g->ffa_winner < 0) {
                    sample(report, o, cycle, "incomplete_match", c, g, memory, aux); failed = 1; break;
                }
                if (o->reconnect_tick && (!reconnected || next < reconnect_at + NET_CHECK_EVERY)) {
                    sample(report, o, cycle, "match_too_short", c, g, memory, aux); failed = 1; break;
                }
                sample(report, o, cycle, "ended", c, g, memory, aux);
                netc_back_to_lobby(c); returning = 1;
            }
            if (now - last_sample >= 5000u) { sample(report, o, cycle, "memory", c, g, memory, aux); last_sample = now; }
            net_sleep(2);
        }
        netc_close(c); netc_close(c);
        /* Compare cycles after releasing the connection's map and receive state. */
        if (pump && pump(ctx, g, c, cycle, &memory, &aux) && !failed) {
            sample(report, o, cycle, "cancelled", c, g, memory, aux);
            failed = 1;
        }
        sample(report, o, cycle, failed ? "failed" : "closed", c, g, memory, aux);
    }
    netc_close(c);
    fflush(report);
    return failed ? -1 : 0;
}
