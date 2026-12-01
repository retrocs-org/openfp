/* SPDX-License-Identifier: MIT */
#include "common/server.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static Server s;
static int completed;
static void on_match(void *ctx,const Server *server,MatchResult *result,const Replay *replay){
    (void)ctx;(void)server;(void)replay;assert(result->winner==TEAM_PLAYER&&result->players==2);completed++;
}
int main(void){
    ServerConfig cfg;server_default_config(&cfg);cfg.manual_start=0;cfg.min_players=1;ServerHooks hooks={0};hooks.match_over=on_match;assert(!server_open(&s,0,&cfg,&hooks));
    char reply[200];server_set_maintenance(&s,1);assert(s.maintenance&&s.state==SRV_LOBBY);
    server_command(&s,"start",reply,sizeof reply);assert(strstr(reply,"paused")&&s.state==SRV_LOBBY);
    s.state=SRV_COUNTDOWN;s.start_host=1;server_set_maintenance(&s,0);server_set_maintenance(&s,1);assert(s.state==SRV_LOBBY&&!s.start_host);
    for(int i=0;i<NET_LOBBY_MAX;i++){s.c[i].used=s.c[i].authed=s.c[i].ready=1;s.c[i].heard=net_ms();}
    server_step(&s);assert(s.state==SRV_LOBBY);
    s.state=SRV_RUNNING;s.tick=77;server_set_maintenance(&s,0);server_set_maintenance(&s,1);assert(s.state==SRV_RUNNING&&s.tick==77);
    server_command(&s,"end",reply,sizeof reply);assert(strstr(reply,"finish")&&s.state==SRV_RUNNING);
    server_command(&s,"restart",reply,sizeof reply);assert(strstr(reply,"finish")&&s.state==SRV_RUNNING);
    for(int i=0;i<NET_LOBBY_MAX;i++)memset(&s.c[i],0,sizeof s.c[i]);
    for(int i=0;i<MATCH_PLAYERS;i++)s.in_match[i]=-1;
    s.ms.players=2;s.ms.seed=7919;s.ms.versus=1;s.ms.team[1]=TEAM_ENEMY;s.ms.bot[0]=s.ms.bot[1]=AI_NORMAL;
    assert(!match_start(&s.game,&s.ms,NULL));replay_begin(&s.replay,&s.ms,NULL,s.game.num_tanks);
    s.game.winner=TEAM_PLAYER;s.ended_at=net_ms()-3000u;
    server_step(&s);assert(completed==1&&s.state==SRV_LOBBY&&s.maintenance&&s.matches_played==1);
    for(int i=0;i<5;i++)server_step(&s);assert(completed==1&&s.state==SRV_LOBBY);
    server_set_maintenance(&s,0);assert(!s.maintenance);
    server_close(&s);puts("maintenance: lobby/countdown starts paused, current round preserved, cancellation restores starts");return 0;
}
