/* SPDX-License-Identifier: MIT */
#include "common/replay.h"
#include <stdio.h>
#include <string.h>
static Game game;
int main(int argc,char **argv){
    if(argc!=2)return 2;
    for(int world=0;world<=BIOME_SWAMP;world++){
        if(world==BIOME_SCIFI)continue;
        MatchSetup ms={0};Replay replay;ms.seed=119;ms.players=2;ms.versus=1;ms.team[1]=TEAM_ENEMY;ms.biome=(uint8_t)world;ms.camp_garages=4;
        ms.cls[0]=TANK_RHINO;ms.cls[1]=TANK_HEAVY;ms.rocket_tanks=1;ms.bot_commands=1;ms.bot[1]=AI_HARD;ms.extras=EXTRA_CONQUEST;ms.legacy_rules=0;
        if(match_start(&game,&ms,NULL))return 1;replay_begin(&replay,&ms,NULL,game.num_tanks);
        for(int tick=0;tick<1500&&game.winner<0;tick++){
            InputBits input[MAX_TANKS]={0};input[0]=(InputBits)(IN_FIRE|((tick/100)%2?IN_UP:IN_RIGHT));
            game_tick_server(&game,input);replay_tick(&replay,input,&game);
        }
        char path[1200];snprintf(path,sizeof path,"%s/world-%d.ofprep",argv[1],world);
        if(replay_save(&replay,path))return 1;replay_free(&replay);
    }
    {   /* a map's scripted events: the browser's core must run them exactly as the game does */
        static char map[MAPFILE_MAX + 2048];
        char add[1024], *tiles;
        const Base *camp;
        MatchSetup ms={0};Replay replay;int k=0;
        game_init(&game,4244,BIOME_DESERT);camp=&game.bases[TEAM_PLAYER];
        if(!mapfile_save(&game.map,game.bases,BIOME_DESERT,"Events",map,sizeof map-sizeof add))return 1;
        k+=snprintf(add+k,sizeof add-(size_t)k,"\nzone=1 %d %d 12 12\nzone=2 %d %d 20 20",camp->spawn_tx-6,camp->spawn_ty-6,game.map.w/2-10,game.map.h/2-10);
        k+=snprintf(add+k,sizeof add-(size_t)k,"\ntrigger=enter 1 camp repeat -> message any Out of the garage"
                    "\ntrigger=time 3 -> build cannon fortress %d %d\ntrigger=time 6 -> destroy zone 2"
                    "\ntrigger=after 3 2 -> weather sandstorm\ntrigger=after 2 4 -> build mortar any %d %d"
                    "\ntrigger=kills fortress 1 -> message any First blood"
                    "\ntrigger=time 1 -> patrol fortress 2 1",game.map.w/2+12,game.map.h/2,game.map.w/2-14,game.map.h/2);
        tiles=strstr(map,"\ntiles\n");if(!tiles)return 1;
        memmove(tiles+k,tiles,strlen(tiles)+1);memcpy(tiles,add,(size_t)k);
        ms.seed=4244;ms.players=2;ms.versus=1;ms.team[1]=TEAM_ENEMY;ms.biome=BIOME_DESERT;ms.camp_garages=4;
        ms.cls[0]=TANK_MEDIUM;ms.cls[1]=TANK_HEAVY;ms.bot_commands=1;ms.bot[1]=AI_HARD;
        if(match_start(&game,&ms,map)||!game.map.num_triggers)return 1;replay_begin(&replay,&ms,map,game.num_tanks);
        for(int tick=0;tick<1500&&game.winner<0;tick++){
            InputBits input[MAX_TANKS]={0};input[0]=(InputBits)(IN_FIRE|((tick/90)%2?IN_UP:IN_LEFT));
            game_tick_server(&game,input);replay_tick(&replay,input,&game);
        }
        {char path[1200];snprintf(path,sizeof path,"%s/triggers.ofprep",argv[1]);if(replay_save(&replay,path))return 1;}
        replay_free(&replay);
    }
    {   /* water: an arena, each spawn an island ringed by a shallow shore, deep water (it sinks tanks), and
         * a shallow shore again; on Volcanic the same, lava and its crust */
        static const uint8_t worlds[2]={BIOME_JUNGLE,BIOME_VOLCANIC};
        static const char *const names[2]={"jungle","volcanic"};
        for(int w=0;w<2;w++){
            static char map[MAPFILE_MAX + 256];
            MatchSetup ms={0};Replay replay;Map *m=&game.map;int sp[2][2]={{40,40},{88,88}};
            game_init(&game,4245,(Biome)worlds[w]);
            m->arena=1;m->num_spawns=2;
            for(int k=0;k<2;k++){
                m->spawn_tx[k]=(int16_t)sp[k][0];m->spawn_ty[k]=(int16_t)sp[k][1];
                for(int y=sp[k][1]-10;y<=sp[k][1]+10;y++)for(int x=sp[k][0]-10;x<=sp[k][0]+10;x++){
                    int dx=x-sp[k][0],dy=y-sp[k][1],d=dx*dx+dy*dy;
                    if(m->sid[y][x]||d>81)continue;
                    map_set(m,x,y,d<=5?TILE_SAND:d<=16?TILE_SHALLOW:d<=49?TILE_WATER:TILE_SHALLOW);
                }
                for(int x=sp[k][0]+4;x<=sp[k][0]+7;x++)map_set(m,x,sp[k][1],TILE_BRIDGE);   /* (a bridge off each island) */
                map_set(m,sp[k][0]-5,sp[k][1],TILE_WRECK);                                  /* (and a broken one) */
            }
            if(!mapfile_save(m,game.bases,(Biome)worlds[w],"Water",map,sizeof map))return 1;
            ms.seed=4245;ms.players=2;ms.versus=1;ms.team[1]=TEAM_ENEMY;ms.biome=worlds[w];ms.camp_garages=4;ms.extras=EXTRA_TDM;
            ms.cls[0]=TANK_MEDIUM;ms.cls[1]=TANK_HEAVY;ms.bot_commands=1;ms.bot[1]=AI_HARD;
            if(match_start(&game,&ms,map)||!game.water_sinks)return 1;replay_begin(&replay,&ms,map,game.num_tanks);
            for(int tick=0;tick<1500&&game.winner<0;tick++){
                InputBits input[MAX_TANKS]={0};input[0]=(InputBits)(IN_FIRE|IN_UP|((tick/40)%4==3?IN_LEFT:0));
                game_tick_server(&game,input);replay_tick(&replay,input,&game);
            }
            if(!game.tanks[0].lost)return 1;                 /* (it must have gone under) */
            {char path[1200];snprintf(path,sizeof path,"%s/water-%s.ofprep",argv[1],names[w]);if(replay_save(&replay,path))return 1;}
            replay_free(&replay);
        }
    }
    return 0;
}
