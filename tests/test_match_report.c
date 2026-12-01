/* SPDX-License-Identifier: MIT */
#include "common/match_report.h"
#include "common/replay.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static Game game, played;
static void field(int mode)
{
    MatchSetup ms = {0};
    ms.seed = 77; ms.players = 2; ms.versus = 1; ms.camp_garages = 4;
    ms.biome = BIOME_DESERT; ms.cls[0] = ms.cls[1] = TANK_MEDIUM;
    ms.team[1] = TEAM_ENEMY; ms.extras = (uint8_t)mode;
    assert(match_start(&game, &ms, NULL) == 0);
    map_fill(&game.map, TILE_SAND);
    game.num_props = 0; game.map.num_st = 0;
    memset(game.men, 0, sizeof game.men); memset(game.helis, 0, sizeof game.helis);
    game.tanks[0].x = game.tanks[0].prev_x = FX(40 * TILE_SIZE + 8);
    game.tanks[0].y = game.tanks[0].prev_y = FX(40 * TILE_SIZE + 8);
    game.tanks[1].x = game.tanks[1].prev_x = FX(80 * TILE_SIZE + 8);
    game.tanks[1].y = game.tanks[1].prev_y = FX(80 * TILE_SIZE + 8);
    game.tanks[0].ai = game.tanks[1].ai = 0;
}
int main(void)
{
    InputBits idle[MAX_TANKS] = {0};
    uint32_t checksum;
    int i;
    field(EXTRA_CONQUEST);
    game.num_cp = 1; game.cp_tx[0] = game.cp_ty[0] = 40;
    game.cp_owner[0] = -1; game.cp_take[0] = CP_TAKE - 1;
    game_tick(&game, idle);
    assert(game.tanks[0].cp_captures == 1 && game.tanks[0].objective_ticks == 1);
    assert(!game.tanks[1].cp_captures && !game.tanks[1].objective_ticks);
    game_tick(&game, idle); assert(game.tanks[0].cp_captures == 1 && game.tanks[0].objective_ticks == 1);
    game.cp_take[0] = 0; game.cp_owner[0] = -1;
    game.tanks[1].x = game.tanks[0].x; game.tanks[1].y = game.tanks[0].y;
    game_tick(&game, idle); assert(game.tanks[0].objective_ticks == 1); /* contested */
    checksum = game_checksum(&game);
    game.tanks[0].flags_captured = 2; game.tanks[0].cp_captures = 3; game.tanks[0].objective_ticks = 400;
    assert(game_checksum(&game) == checksum); /* report data never changes lockstep */
    assert(match_report_seconds(&game.tanks[0]) == 8);
    game.winner = TEAM_PLAYER; assert(!strcmp(match_report_reason(&game), "CONQUEST"));
    game.time_up = 1; assert(!strcmp(match_report_reason(&game), "TIME LIMIT"));
    game.winner = -1; assert(!strcmp(match_report_reason(&game), "DRAW"));
    field(EXTRA_HILL);
    game.hill_tx = game.hill_ty = 40;
    for (i = 0; i < TICK_RATE; i++) game_tick(&game, idle);
    assert(match_report_seconds(&game.tanks[0]) == 1 && !game.tanks[1].objective_ticks);
    game.tanks[1].x = game.tanks[0].x; game.tanks[1].y = game.tanks[0].y;
    game_tick(&game, idle);
    assert(game.tanks[0].objective_ticks == TICK_RATE); /* contested hill */
    field(EXTRA_HARDPOINT);
    game.num_cp = 1; game.cp_tx[0] = game.cp_ty[0] = 40;
    for (i = 0; i < TICK_RATE; i++) game_tick(&game, idle);
    assert(match_report_seconds(&game.tanks[0]) == 1 && !game.tanks[1].objective_ticks);
    field(0);
    game.tanks[0].x = FX((game.bases[TEAM_PLAYER].x0 + 6) * TILE_SIZE);
    game.tanks[0].y = FX((game.bases[TEAM_PLAYER].y0 + 6) * TILE_SIZE);
    game.tanks[0].prev_x = game.tanks[0].x; game.tanks[0].prev_y = game.tanks[0].y;
    game.tanks[0].has_flag = 1;
    game_tick(&game, idle);
    assert(game.tanks[0].flags_captured == 1 && game.winner == TEAM_PLAYER);
    assert(!strcmp(match_report_reason(&game), "FLAG RETURNED"));
    field(0);
    game.tanks[0].angle=16384;game.tanks[1].x=game.tanks[0].x+FX(40);game.tanks[1].y=game.tanks[0].y;
    InputBits fire[MAX_TANKS]={IN_FIRE};game_tick(&game,fire);
    for(i=0;i<15;i++)game_tick(&game,idle);
    assert(game.tanks[0].shots_fired==1&&game.tanks[0].shots_hit==1&&game.tanks[0].damage_dealt==10);
    assert(match_report_accuracy(&game.tanks[0])==100);
    checksum=game_checksum(&game);game.tanks[0].damage_dealt++;game.tanks[0].shots_fired++;game.tanks[0].shots_hit++;assert(game_checksum(&game)==checksum);
    field(0);game.tanks[0].angle=16384;game.tanks[1].x=game.tanks[0].x+FX(40);game.tanks[1].y=game.tanks[0].y;game.tanks[1].armor=3;
    game_tick(&game,fire);for(i=0;i<15;i++)game_tick(&game,idle);assert(game.tanks[0].damage_dealt==3&&game.tanks[0].shots_hit==1);
    /* Real recorded inputs reconstruct the report counters along with the game. */
    {
        MatchSetup ms = {0}; Replay replay;
        ms.seed = 73; ms.players = 2; ms.versus = 1; ms.camp_garages = 4;
        ms.cls[0] = ms.cls[1] = TANK_MEDIUM; ms.team[1] = TEAM_ENEMY;
        ms.extras = EXTRA_CONQUEST;
        assert(match_start(&game, &ms, NULL) == 0);
        replay_begin(&replay, &ms, NULL, game.num_tanks);
        for (i = 0; i < 100; i++) { game_tick(&game, idle); replay_tick(&replay, idle, &game); }
        assert(replay_verify(&replay, &played) == -1);
        for (i = 0; i < game.num_tanks; i++) {
            assert(game.tanks[i].cp_captures == played.tanks[i].cp_captures);
            assert(game.tanks[i].objective_ticks == played.tanks[i].objective_ticks);
        }
        replay_free(&replay);
    }
    puts("Reports: objective attribution, contested points, result reason and replay checks passed.");
    return 0;
}
