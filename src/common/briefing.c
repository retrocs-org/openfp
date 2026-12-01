/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/briefing.h"
static void mark(MatchBriefing *b,int x,int y,int kind)
{
    if(b->count>=BRIEF_MARKERS || x<0 || y<0 || x>=b->width || y>=b->height)return;
    BriefMarker *m=&b->marker[b->count++];
    m->x=(uint8_t)(x*BRIEF_GRID/b->width);m->y=(uint8_t)(y*BRIEF_GRID/b->height);m->kind=(uint8_t)kind;
}
int briefing_build(MatchBriefing *b,const MatchSetup *setup,const char *map,const char *name)
{
    Game *game=malloc(sizeof *game);
    if(!game)return -1;
    if(match_start(game,setup,map)){free(game);return -1;}
    memset(b,0,sizeof *b);b->seed=setup->seed;b->width=(uint16_t)game->map.w;b->height=(uint16_t)game->map.h;
    b->seconds=(uint16_t)(game->time_limit/TICK_RATE);b->extras=game->extras;b->biome=(uint8_t)game->biome;
    b->lives=game->life_limit;b->time_rule=game->time_rule;b->versus=setup->versus;b->arena=game->map.arena;
    snprintf(b->name,sizeof b->name,"%.31s",name&&*name?name:"Random battlefield");
    for(int y=0;y<BRIEF_GRID;y++)for(int x=0;x<BRIEF_GRID;x++)
        b->tiles[y*BRIEF_GRID+x]=game->map.type[y*game->map.h/BRIEF_GRID][x*game->map.w/BRIEF_GRID];
    if(game->map.arena){
        for(int i=0;i<game->map.num_spawns;i++)mark(b,game->map.spawn_tx[i],game->map.spawn_ty[i],BM_SPAWN);
    }else{
        mark(b,game->bases[0].spawn_tx,game->bases[0].spawn_ty,BM_CAMP);
        mark(b,game->bases[1].spawn_tx,game->bases[1].spawn_ty,BM_FORTRESS);
    }
    if(b->extras&(EXTRA_CONQUEST|EXTRA_HARDPOINT))
        for(int i=0;i<game->num_cp;i++)mark(b,game->cp_tx[i],game->cp_ty[i],BM_POINT);
    if(b->extras&EXTRA_HILL)mark(b,game->hill_tx,game->hill_ty,BM_HILL);
    /* Never include hidden flag positions, player identities or simulation state. */
    free(game);return 0;
}
const char *briefing_goal(const MatchBriefing *b)
{
    return b->extras&EXTRA_HARDPOINT?"HARDPOINT":b->extras&EXTRA_KILLCONF?"KILL CONFIRMED":
        b->extras&EXTRA_CONQUEST?"CONQUEST":b->extras&EXTRA_ANNIHILATION?"ANNIHILATION":
        b->extras&EXTRA_TDM?"TEAM DEATHMATCH":b->extras&EXTRA_WARLORD?"WARLORD":b->extras&EXTRA_HILL?"FLAG + HILL":"CAPTURE THE FLAG";
}
void briefing_rule(const MatchBriefing *b,char *out,unsigned cap)
{
    if(b->extras&EXTRA_HARDPOINT)snprintf(out,cap,"HOLD ACTIVE POINT: %d POINTS WINS",HP_WIN);
    else if(b->extras&EXTRA_KILLCONF)snprintf(out,cap,"COLLECT ENEMY TAGS: %d WINS",KC_WIN);
    else if(b->extras&EXTRA_CONQUEST)snprintf(out,cap,"HOLD CHECKPOINTS: %d POINTS WINS",CONQUEST_WIN);
    else if(b->extras&EXTRA_ANNIHILATION)snprintf(out,cap,"LAST TANK STANDING WINS");
    else if(b->extras&EXTRA_TDM)snprintf(out,cap,"DESTROY %d ENEMY TANKS TO WIN",TDM_WIN);
    else if(b->extras&EXTRA_WARLORD)snprintf(out,cap,"DESTROY ENEMY WARLORD %d TIMES",JUG_WIN);
    else if(b->extras&EXTRA_HILL)snprintf(out,cap,"CAPTURE FLAG OR HOLD HILL %d SEC",HILL_WIN/TICK_RATE);
    else snprintf(out,cap,"BRING ENEMY FLAG TO YOUR BASE");
}
