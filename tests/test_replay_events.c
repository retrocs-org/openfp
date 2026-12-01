/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/replay_events.h"
#include "common/mapcheck.h"
static Game g, original;
int main(void)
{
    ReplayEvents events={0}; Replay replay; MatchSetup setup={0};
    setup.seed=123;setup.players=2;setup.camp_garages=4;setup.biome=BIOME_DESERT;
    assert(!match_start(&g,&setup,NULL));original=g;
    replay_events_sample(&events,&g);assert(!events.count);
    g.tick++;g.tanks[0].saved+=3;g.tanks[0].flags_captured++;g.tanks[1].lost++;
    replay_events_sample(&events,&g);assert(events.count==3);
    assert(events.events[0].kind==RE_RESCUE&&events.events[0].value==3);
    assert(events.events[1].kind==RE_FLAG&&events.events[2].kind==RE_DEATH);
    assert(replay_event_find(&events,0,1)==0&&replay_event_find(&events,2,-1)==2);
    assert(replay_event_find(&events,1,1)==-1);
    g.tick++;g.extras|=EXTRA_CONQUEST;g.num_cp=1;g.cp_owner[0]=-1;
    replay_events_sample(&events,&g);
    g.tick++;g.cp_owner[0]=TEAM_PLAYER;g.cp_tx[0]=10;g.cp_ty[0]=12;
    g.flags[TEAM_ENEMY].state=FLAG_CARRIED;g.flags[TEAM_ENEMY].carrier=0;
    replay_events_sample(&events,&g);
    assert(events.count==5&&events.events[3].kind==RE_CHECKPOINT&&events.events[4].kind==RE_FLAG_TAKEN);
    assert(events.events[3].x==10*TILE_SIZE&&events.events[3].y==12*TILE_SIZE);
    assert(events.events[4].tank==0&&events.events[4].team==TEAM_PLAYER);
    replay_events_free(&events);
    g=original;replay_begin(&replay,&setup,NULL,g.num_tanks);
    for(int t=0;t<500;t++){InputBits in[MAX_TANKS]={IN_FIRE,0};game_tick(&g,in);replay_tick(&replay,in,&g);}
    assert(!replay_events_begin(&events,&replay));assert(!replay_events_step(&events,7)&&events.through==7);
    while(!events.complete)replay_events_step(&events,17);
    assert(!events.failed&&events.through==replay.ticks);assert(replay_verify(&replay,&original)==-1);
    replay_events_free(&events);
    assert(!replay_events_begin(&events,&replay));assert(!replay_events_step(&events,7));
    replay_events_finish(&events);assert(events.complete&&events.truncated&&!events.scan&&events.through==7);
    replay_events_free(&events);
    replay.checks[0]^=1;assert(!replay_events_begin(&events,&replay));while(!events.complete)replay_events_step(&events,23);
    assert(events.failed&&!events.count);replay_events_free(&events);replay_free(&replay);
    puts("Replay events: derived markers, bounded scanning, navigation and checksum mismatch rejection passed");return 0;
}
