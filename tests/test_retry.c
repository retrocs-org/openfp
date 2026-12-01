/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/client.h"
static Server server;static NetClient client;static Game game;
static uint32_t next_tick;static int checks;
static void pump(void)
{
    InputBits in[MAX_TANKS];server_step(&server);netc_step(&client);
    if(client.state==NC_LOBBY&&!client.ready)netc_ready(&client,1,TANK_MEDIUM);
    if(client.state==NC_RUNNING){
        if(netc_take_restart(&client)||!next_tick){assert(!match_start(&game,&client.ms,client.map_len?client.map:NULL));next_tick=0;}
        while(client.mine_hi<=client.have+(uint32_t)client.delay+2)netc_input(&client,client.mine_hi,0);
        while(netc_tick(&client,next_tick,in)){game_tick(&game,in);if((next_tick+1)%NET_CHECK_EVERY==0){netc_check(&client,next_tick,game_checksum(&game));checks++;}next_tick++;}
    }
    net_sleep(1);
}
int main(void)
{
    ServerConfig cfg;uint8_t key[32]={7};uint32_t start,assignment;int slot,id;
    server_default_config(&cfg);cfg.min_players=1;cfg.max_players=2;cfg.fill_bots=1;cfg.countdown_ms=50;
    cfg.base.players=2;cfg.base.versus=1;cfg.base.seed=7788;cfg.base.biome=BIOME_WINTER;cfg.base.time_limit=60;
    strcpy(cfg.password,"retry-password");assert(!server_open(&server,0,&cfg,NULL));
    assert(!netc_open(&client,"127.0.0.1",net_port(server.sock),"RetryPilot","retry-password",key,TANK_MEDIUM,STEER_DIRECT));
    client.portrait=4;strcpy(client.cache_dir,"retry-cache");
    start=net_ms();while(next_tick<100){pump();assert(net_ms()-start<7000);}
    assignment=client.assignment;slot=client.slot;id=client.id;
    client.state=NC_FAILED;client.reason=0;assert(!netc_retry(&client));
    assert(!memcmp(client.key,key,32)&&!strcmp(client.password,"retry-password")&&client.portrait==4&&client.steer==STEER_DIRECT&&!strcmp(client.cache_dir,"retry-cache"));
    next_tick=0;start=net_ms();while(client.state!=NC_RUNNING||next_tick<150){pump();assert(net_ms()-start<7000);}
    assert(client.slot==slot&&client.id==id&&client.assignment==assignment&&checks>=4&&!server.desyncs);
    client.state=NC_FAILED;client.reason=NR_KICKED;assert(netc_retry(&client)==-1);
    netc_close(&client);server_close(&server);puts("Reconnect: same identity, password, match assignment, catch-up checksums and permanent refusal passed");return 0;
}
