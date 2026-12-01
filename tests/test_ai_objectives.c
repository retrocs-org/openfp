/* SPDX-License-Identifier: MIT */
#include "core/match.h"
#include <assert.h>
#include <stdio.h>
static Game g;
int main(void){
    MatchSetup ms={0};ms.seed=7919;ms.bot_commands=1;ms.players=4;ms.versus=1;ms.team[2]=ms.team[3]=TEAM_ENEMY;ms.biome=BIOME_JUNGLE;ms.extras=EXTRA_HILL;ms.map_size=SIZE_SMALL+1;
    for(int i=0;i<4;i++)ms.bot[i]=AI_NORMAL|MATCH_BOT_RAIDER;
    assert(!match_start(&g,&ms,NULL));
    // Keep opponents at their own base and both flags home: no higher-priority emergency.
    g.hill_holder=TEAM_PLAYER;g.tick=200;g.tanks[0].x=FX(g.hill_tx*TILE_SIZE);g.tanks[0].y=FX(g.hill_ty*TILE_SIZE);
    ai_think(&g,0);assert(g.ai[0].mode==AIM_HILL);
    g.bot_commands=0;ai_think(&g,0);assert(g.ai[0].mode!=AIM_HILL);g.bot_commands=1;
    g.hill_holder=TEAM_ENEMY;ai_think(&g,0);assert(g.ai[0].mode==AIM_HILL);
    g.tanks[0].has_flag=1;ai_think(&g,0);assert(g.ai[0].mode==AIM_HOME);g.tanks[0].has_flag=0;
    g.tanks[0].armor=1;ai_think(&g,0);assert(g.ai[0].mode==AIM_REPAIR);
    puts("AI objectives: hold owned hill; contest enemy hill; flag return and critical repair retain priority");return 0;
}
