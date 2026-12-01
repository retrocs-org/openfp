/* SPDX-License-Identifier: MIT */
#ifndef OFP_REPLAY_EVENTS_H
#define OFP_REPLAY_EVENTS_H
#include "common/replay.h"
enum { RE_FLAG, RE_CHECKPOINT, RE_RESCUE, RE_DEATH, RE_FLAG_TAKEN };
enum { REPLAY_EVENTS_MAX = 2048 };
typedef struct {
    uint32_t tick, value;
    int16_t x, y;
    uint8_t kind, tank, team;
} ReplayEvent;
typedef struct {
    ReplayEvent *events;
    unsigned count, capacity;
    uint32_t through;
    int complete, failed, truncated, initialized;
    const Replay *replay;
    Game *scan;
    struct { uint16_t saved, flags, lost; uint32_t alive; fx x, y; } prior[MAX_TANKS];
    int8_t owner[MAX_CP]; uint8_t flag[2];
} ReplayEvents;
int replay_events_begin(ReplayEvents *index, const Replay *replay);
/* Bounded work. Caller owns the replay until free; no simulation/UI state is changed. */
int replay_events_step(ReplayEvents *index, unsigned ticks);
void replay_events_finish(ReplayEvents *index); /* keep a partial index and release its scratch game */
void replay_events_free(ReplayEvents *index);
void replay_events_sample(ReplayEvents *index, const Game *game);
int replay_event_find(const ReplayEvents *index, uint32_t tick, int direction);
const char *replay_event_name(int kind);
#endif
