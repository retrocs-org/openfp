/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/client.h"
static Server srv;
static NetClient clients[2];
static Game expected;
static void pump(unsigned ms)
{
    uint32_t start=net_ms();
    do{server_step(&srv);for(int i=0;i<2;i++)if(clients[i].socket_open)netc_step(&clients[i]);net_sleep(1);}while(net_ms()-start<ms);
}
int main(void)
{
    ServerConfig cfg;MatchBriefing before;MatchSetup setup={0};char rule[100];
    server_default_config(&cfg);cfg.manual_start=1;cfg.countdown_ms=100;cfg.base.biome=BIOME_DESERT;cfg.base.map_size=SIZE_SMALL+1;
    cfg.allow_bots=0;
    assert(!server_open(&srv,0,&cfg,NULL));
    { uint8_t data[16];Pack packet;pk_init(&packet,data,sizeof data);pk_header(&packet,NM_BRIEFREQ);pk_u32(&packet,1);
      server_fuzz_packet(&srv,data,packet.n,0x7f000001u,1);assert(!srv.briefing.key); }
    for(int i=0;i<2;i++){
        assert(!netc_open(&clients[i],"127.0.0.1",net_port(srv.sock),i?"Second":"First","",NULL,TANK_MEDIUM,0));
        for(int n=0;n<100&&!clients[i].lobby_social;n++)pump(10);
        assert(clients[i].state==NC_LOBBY);
    }
    /* Opening a briefing cannot ready a player or allocate a tank. */
    netc_briefing(&clients[0],1);
    for(int n=0;n<100&&!clients[0].brief_ready;n++)pump(10);
    assert(clients[0].brief_ready && !clients[0].ready && clients[0].slot<0);
    before=clients[0].briefing;assert(before.key && before.seed && before.count>=2);
    { uint8_t data[NET_MAX_PACKET];Pack packet;
      pk_init(&packet,data,sizeof data);pk_header(&packet,NM_BRIEF);pk_u32(&packet,clients[0].brief_seq);
      pk_u32(&packet,123);pk_u32(&packet,456);pk_str(&packet,"Invalid",31);
      pk_u16(&packet,0);pk_u16(&packet,0);pk_u16(&packet,0);
      for(int i=0;i<6;i++)pk_u8(&packet,0);
      for(int i=0;i<BRIEF_GRID*BRIEF_GRID;i++)pk_u8(&packet,0);
      pk_u8(&packet,255);netc_fuzz_packet(&clients[0],data,packet.n);
      assert(clients[0].briefing.key==before.key); }

    setup=cfg.base;setup.seed=before.seed;setup.players=2;setup.team[1]=TEAM_ENEMY;setup.cls[0]=setup.cls[1]=TANK_MEDIUM;
    assert(!match_start(&expected,&setup,NULL));
    assert(before.width==expected.map.w && before.height==expected.map.h);
    for(int y=0;y<BRIEF_GRID;y++)for(int x=0;x<BRIEF_GRID;x++)
        assert(before.tiles[y*BRIEF_GRID+x]==expected.map.type[y*expected.map.h/BRIEF_GRID][x*expected.map.w/BRIEF_GRID]);
    for(int i=0;i<before.count;i++)assert(before.marker[i].x<32 && before.marker[i].y<32 && before.marker[i].kind<=BM_SPAWN);
    briefing_rule(&before,rule,sizeof rule);assert(strstr(rule,"FLAG"));
    netc_ready(&clients[0],1,TANK_MEDIUM);netc_ready(&clients[1],1,TANK_MEDIUM);pump(30);
    netc_chat(&clients[0],"/start");
    for(int n=0;n<100&&srv.state!=SRV_RUNNING;n++)pump(10);
    assert(srv.state==SRV_RUNNING && srv.ms.seed==before.seed && !clients[0].brief_open);
    assert(srv.game.map.w==before.width && srv.game.map.h==before.height);
    for(int i=0;i<2;i++)netc_close(&clients[i]);server_close(&srv);

    server_default_config(&cfg);cfg.manual_start=1;
    assert(!server_open(&srv,0,&cfg,NULL));
    assert(!netc_open(&clients[0],"127.0.0.1",net_port(srv.sock),"First","",NULL,TANK_MEDIUM,0));
    for(int n=0;n<100&&!clients[0].lobby_social;n++)pump(10);
    netc_briefing(&clients[0],1);for(int n=0;n<100&&!clients[0].brief_ready;n++)pump(10);
    before=clients[0].briefing;
    cfg.base.biome=BIOME_WINTER;cfg.base.extras=EXTRA_CONQUEST;server_reconfigure(&srv,&cfg);
    for(int n=0;n<200&&clients[0].briefing.key==before.key;n++)pump(10);
    assert(clients[0].briefing.key!=before.key && clients[0].briefing.biome==BIOME_WINTER);
    briefing_rule(&clients[0].briefing,rule,sizeof rule);assert(strstr(rule,"300"));
    assert(!clients[0].ready && srv.state==SRV_LOBBY);
    netc_briefing(&clients[0],0);netc_close(&clients[0]);server_close(&srv);
    puts("Briefing: exact reserved random map, public markers/rules, no readiness changes, refresh and automatic close passed");return 0;
}
