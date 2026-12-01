/* SPDX-License-Identifier: MIT */
#ifndef OFP_BRIEFING_H
#define OFP_BRIEFING_H
#include "core/match.h"
enum { BRIEF_GRID=32, BRIEF_MARKERS=16, BM_CAMP=1, BM_FORTRESS, BM_POINT, BM_HILL, BM_SPAWN };
typedef struct { uint8_t x,y,kind; } BriefMarker;
typedef struct {
    uint32_t key, seed;
    uint16_t width,height,seconds;
    uint8_t biome,extras,lives,time_rule,versus,arena,count;
    char name[32];
    uint8_t tiles[BRIEF_GRID*BRIEF_GRID];
    BriefMarker marker[BRIEF_MARKERS];
} MatchBriefing;
int briefing_build(MatchBriefing *out,const MatchSetup *setup,const char *map,const char *name);
const char *briefing_goal(const MatchBriefing *b);
void briefing_rule(const MatchBriefing *b,char *out,unsigned cap);
#endif
