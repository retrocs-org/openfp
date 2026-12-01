/* SPDX-License-Identifier: MIT */
#ifndef OFP_MATCH_REPORT_H
#define OFP_MATCH_REPORT_H
#include "core/game.h"
/* Contributions are shared credit: each tank present for a completed capture
 * gets one checkpoint. Objective time counts conquest capture progress, or
 * uncontested hill/hardpoint control; fully held conquest points add no time. */
static inline const char *match_report_reason(const Game *g)
{
    if (g->winner < 0 && g->ffa_winner < 0) return "DRAW";
    if (g->time_up) return "TIME LIMIT";
    if (g->extras & EXTRA_CONQUEST) return "CONQUEST";
    if (g->extras & EXTRA_HILL) return "HILL CONTROL";
    if (g->extras & EXTRA_HARDPOINT) return "HARDPOINT";
    if (g->extras & EXTRA_KILLCONF) return "KILL CONFIRMED";
    if (g->extras & EXTRA_TDM) return "TEAM DEATHMATCH";
    if (g->extras & EXTRA_ANNIHILATION) return "LAST TANK STANDING";
    if (g->extras & EXTRA_WARLORD) return "WARLORD";
    for (int i = 0; i < g->num_tanks; i++)
        if (g->tanks[i].flags_captured) return "FLAG RETURNED";
    return "OPPOSITION ELIMINATED";
}
static inline unsigned match_report_accuracy(const Tank *t){return t->shots_fired?(unsigned)((uint64_t)t->shots_hit*100/t->shots_fired):0;}
static inline unsigned match_report_seconds(const Tank *t) { return t->objective_ticks / TICK_RATE; }
#endif
