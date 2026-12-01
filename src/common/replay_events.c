/* SPDX-License-Identifier: MIT */
#include <stdlib.h>
#include <string.h>
#include "common/replay_events.h"
const char *replay_event_name(int kind)
{
    static const char *const names[] = {"FLAG CAPTURE", "CHECKPOINT CAPTURE", "SOLDIERS RESCUED", "TANK DESTROYED", "FLAG TAKEN"};
    return (unsigned)kind < sizeof names / sizeof names[0] ? names[kind] : "EVENT";
}
static void add_event(ReplayEvents *index, const Game *g, int kind, int tank, int team, fx x, fx y, uint32_t value)
{
    ReplayEvent *event;
    if (index->count == REPLAY_EVENTS_MAX) { index->truncated = 1; return; }
    if (index->count == index->capacity) {
        unsigned capacity = index->capacity ? index->capacity * 2 : 64;
        ReplayEvent *events = realloc(index->events, capacity * sizeof *events);
        if (!events) { index->truncated = 1; return; }
        index->events = events; index->capacity = capacity;
    }
    event = &index->events[index->count++];
    event->tick = g->tick; event->kind = (uint8_t)kind; event->tank = (uint8_t)tank;
    event->team = (uint8_t)team; event->x = (int16_t)fx_to_int(x); event->y = (int16_t)fx_to_int(y); event->value = value;
}
void replay_events_sample(ReplayEvents *index, const Game *g)
{
    int i;
    for (i = 0; i < g->num_tanks; i++) {
        const Tank *t = &g->tanks[i];
        if (index->initialized) {
            if (t->saved > index->prior[i].saved) add_event(index,g,RE_RESCUE,i,t->team,t->x,t->y,t->saved-index->prior[i].saved);
            if (t->flags_captured > index->prior[i].flags) add_event(index,g,RE_FLAG,i,t->team,t->x,t->y,1);
            if (t->lost > index->prior[i].lost) {
                add_event(index,g,RE_DEATH,i,t->team,index->prior[i].x,index->prior[i].y,index->prior[i].alive);
                index->prior[i].alive = 0;
            } else if (t->active && !t->respawn && !t->out) index->prior[i].alive++;
        }
        index->prior[i].saved = t->saved; index->prior[i].flags = t->flags_captured; index->prior[i].lost = t->lost;
        index->prior[i].x = t->x; index->prior[i].y = t->y;
    }
    for (i = 0; i < g->num_cp; i++) {
        if (index->initialized && (g->extras & EXTRA_CONQUEST) && g->cp_owner[i] >= 0 && index->owner[i] != g->cp_owner[i])
            add_event(index,g,RE_CHECKPOINT,255,g->cp_owner[i],FX(g->cp_tx[i]*TILE_SIZE),FX(g->cp_ty[i]*TILE_SIZE),(unsigned)i+1);
        index->owner[i] = g->cp_owner[i];
    }
    for (i = 0; i < 2; i++) {
        if (index->initialized && g->flags[i].state == FLAG_CARRIED && index->flag[i] != FLAG_CARRIED)
            add_event(index,g,RE_FLAG_TAKEN,g->flags[i].carrier,1-i,g->flags[i].x,g->flags[i].y,1);
        index->flag[i] = g->flags[i].state;
    }
    index->initialized = 1;
}
int replay_events_begin(ReplayEvents *index, const Replay *replay)
{
    memset(index, 0, sizeof *index); index->replay = replay;
    index->scan = malloc(sizeof *index->scan);
    if (!index->scan || match_start_recorded(index->scan, &replay->setup, replay->map, replay->tanks)) {
        free(index->scan); index->scan = NULL; index->failed = index->complete = 1; return -1;
    }
    replay_events_sample(index, index->scan); return 0;
}
int replay_events_step(ReplayEvents *index, unsigned ticks)
{
    if (index->complete) return 1;
    if (!index->scan || !index->replay) return -1;
    while (ticks-- && index->through < index->replay->ticks) {
        InputBits in[MAX_TANKS] = {0}; uint32_t tick = index->through;
        memcpy(in, index->replay->inputs + (size_t)tick * (size_t)index->replay->tanks, (size_t)index->replay->tanks);
        game_tick(index->scan, in); index->through++;
        if (index->through % REPLAY_CHECK_EVERY == 0) {
            uint32_t k = index->through / REPLAY_CHECK_EVERY - 1;
            if (k < index->replay->nchecks && index->replay->checks[k] != game_checksum(index->scan)) {
                index->failed = index->complete = 1; index->count = 0; free(index->scan); index->scan = NULL; return -1;
            }
        }
        replay_events_sample(index, index->scan);
    }
    if (index->through == index->replay->ticks) { index->complete = 1; free(index->scan); index->scan = NULL; }
    return index->complete;
}
void replay_events_finish(ReplayEvents *index)
{ if (!index->complete) index->truncated = 1; free(index->scan); index->scan = NULL; index->complete = 1; }
void replay_events_free(ReplayEvents *index)
{ free(index->events); free(index->scan); memset(index, 0, sizeof *index); }
int replay_event_find(const ReplayEvents *index, uint32_t tick, int direction)
{
    unsigned i;
    if (index->failed) return -1;
    if (direction > 0) { for (i = 0; i < index->count; i++) if (index->events[i].tick > tick) return (int)i; }
    else { for (i = index->count; i > 0; i--) if (index->events[i-1].tick < tick) return (int)i-1; }
    return -1;
}
