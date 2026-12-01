/* SPDX-License-Identifier: MIT */
#include "common/map_edit.h"
#include "common/mapcheck.h"
#include "common/map_playtest.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Game g;
static Map old;
static MapCheck check;
static void template_test(void) {
    char error[64];
    for (int size = 0; size < MAP_SIZES; size++)
        for (int mode = MAP_MODE_FLAG; mode <= MAP_MODE_TDM; mode++)
            for (int players = 2; players <= 8; players += 2) {
                memset(&g, 0, sizeof g);
                g.biome = BIOME_DESERT;
                assert(!map_edit_template(&g, mode, players, size, error));
                assert(!map_custom_error(&g.map, g.bases));
                map_check_playability(&g, &check, mode);
                if (check.errors) {
                    for (int i = 0; i < check.count; i++)
                        puts(check.issues[i].text);
                }
                assert(!check.errors);
            }
}
static void history_test(void) {
    char error[64], name[64] = "Original";
    int modes = 2;
    MapHistory h;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 4, SIZE_LARGE, error));
    assert(!map_history_init(&h, 1024 * 1024));
    old = g.map;
    assert(!map_history_begin(&h, &g, name, modes));
    map_set(&g.map, 50, 50, TILE_WALL);
    map_set(&g.map, 51, 50, TILE_WALL);
    strcpy(name, "Changed");
    strcpy(g.map.details.author, "Author");
    g.map.music = 1;
    assert(map_history_commit(&h, &g, name, modes) == 1 && h.un == 1 && h.bytes <= h.budget);
    assert(map_history_move(&h, &g, name, &modes, 0));
    assert(!memcmp(&g.map, &old, sizeof old) && !strcmp(name, "Original"));
    assert(!map_history_dirty(&h));
    assert(map_history_move(&h, &g, name, &modes, 1));
    assert(g.map.type[50][50] == TILE_WALL && !strcmp(name, "Changed"));
    map_history_saved(&h);
    assert(!map_history_dirty(&h));
    assert(map_history_move(&h, &g, name, &modes, 0));
    assert(map_history_dirty(&h));
    assert(map_history_move(&h, &g, name, &modes, 1));
    assert(!map_history_dirty(&h));
    for (int i = 0; i < 100; i++) {
        map_history_begin(&h, &g, name, modes);
        map_set(&g.map, 60 + i % 20, 60, (TileType)(i % 2 ? TILE_WALL : TILE_ROAD));
        map_history_commit(&h, &g, name, modes);
        assert(h.bytes <= h.budget && h.un <= MAP_HISTORY_MAX);
    }
    map_history_begin(&h, &g, name, modes);
    assert(!map_history_commit(&h, &g, name, modes));
    assert(map_history_move(&h, &g, name, &modes, 0));
    assert(h.rn);
    map_history_begin(&h, &g, name, modes);
    g.map.details.description[0] = 'X';
    assert(map_history_commit(&h, &g, name, modes) == 1);
    assert(!h.rn && !map_history_move(&h, &g, name, &modes, 1));
    map_history_free(&h);
    assert(!map_history_init(&h, 2 * sizeof(MapEditState) + 1));
    map_history_begin(&h, &g, name, modes);
    map_set(&g.map, 60, 60, g.map.type[60][60] == TILE_ROAD ? TILE_SAND : TILE_ROAD);
    assert(map_history_commit(&h, &g, name, modes) == -1);
    assert(h.bytes <= h.budget && !h.un && map_history_dirty(&h));
    map_history_free(&h);
}
static void clipboard_test(void) {
    char error[64];
    MapClip clip = {0}, saved;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 4, SIZE_LARGE, error));
    int garage = -1;
    for (int i = 0; i < g.map.num_st; i++)
        if (g.map.st[i].type == ST_GARAGE) {
            garage = i;
            break;
        }
    assert(garage >= 0);
    Structure *st = &g.map.st[garage];
    assert(map_clip_copy(&clip, &g.map, st->x, st->y, st->x + 1, st->y + 1, error));
    assert(!clip.w);
    assert(!map_clip_copy(&clip, &g.map, st->x, st->y, st->x + 2, st->y + 2, error));
    saved = clip;
    old = g.map;
    assert(map_clip_paste(&g.map, g.bases, &clip, 40, 40, 1, g.biome, error));
    assert(!memcmp(&g.map, &old, sizeof old)); /* no team area */
    assert(map_clip_paste(&g.map, g.bases, &clip, 7, 40, 1, g.biome, error));
    assert(!memcmp(&g.map, &old, sizeof old)); /* garage quota */
    map_set(&g.map, 55, 55, TILE_ROAD);
    map_set(&g.map, 56, 55, TILE_TREE);
    assert(!map_clip_copy(&clip, &g.map, 55, 55, 56, 56, error));
    old = g.map;
    assert(!map_clip_paste(&g.map, g.bases, &clip, 70, 70, 0, g.biome, error));
    assert(!memcmp(&g.map, &old, sizeof old));
    assert(!map_clip_paste(&g.map, g.bases, &clip, 70, 70, 1, g.biome, error));
    assert(g.map.type[70][70] == TILE_ROAD);
    assert(!map_clip_transform(&clip, 1, 0, 0, error));
    assert(clip.tiles[0][1] == TILE_ROAD);
    assert(!map_clip_transform(&clip, 0, 1, 0, error));
    assert(clip.tiles[0][0] == TILE_ROAD);
    clip.tiles[0][0] = TILE_ICE;
    old = g.map;
    assert(map_clip_paste(&g.map, g.bases, &clip, 70, 70, 1, BIOME_DESERT, error));
    assert(!memcmp(&g.map, &old, sizeof old));
    clip = saved;
    assert(!map_clip_transform(&clip, 2, 0, 0, error));
    memset(&clip, 0, sizeof clip);
    clip.w = 8;
    clip.h = 5;
    clip.n = 1;
    clip.st[0] = (MapClipStructure){ST_HQ, 1, 1, TEAM_PLAYER};
    saved = clip;
    assert(map_clip_transform(&clip, 1, 0, 0, error));
    assert(!memcmp(&clip, &saved, sizeof clip));
    assert(!map_clip_transform(&clip, 2, 0, 0, error));
    assert(clip.st[0].x == 3 && clip.st[0].y == 1);
}
static void symmetry_test(void) {
    char error[64];
    assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
    old = g.map;
    assert(!map_edit_stamp(&g.map, g.bases, 10, 45, 1, TILE_ROAD, 0, MAP_SYMMETRY_HORIZONTAL, error));
    assert(g.map.type[45][10] == TILE_ROAD && g.map.type[45][53] == TILE_ROAD);
    old = g.map;
    assert(map_edit_stamp(&g.map, g.bases, 0, 45, 1, TILE_WALL, 0, MAP_SYMMETRY_HORIZONTAL, error));
    assert(!memcmp(&g.map, &old, sizeof old));
    g.map.num_spawns = 1;
    g.map.spawn_tx[0] = 53;
    g.map.spawn_ty[0] = 45;
    old = g.map;
    assert(map_edit_stamp(&g.map, g.bases, 10, 45, 1, TILE_ROCK, 0, MAP_SYMMETRY_HORIZONTAL, error));
    assert(!memcmp(&g.map, &old, sizeof old));
}
static void bounded_check_test(void) {
    char error[64];
    assert(!map_edit_template(&g, MAP_MODE_CONQUEST, 8, SIZE_HUGE, error));
    MapCheckJob *job = map_check_begin(&g, &check, MAP_MODE_CONQUEST);
    assert(job);
    unsigned n = 0;
    while (!map_check_step(job, 17)) {
        n++;
        assert(n < 200000);
    }
    assert(n > 100 && !check.errors);
    assert(check.metric_count[0] >= 12 && check.metric_count[1] >= 12);
    map_check_cancel(job);
}
static void secondary_exit_test(void) {
    char error[64];
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 4, SIZE_LARGE, error));
    int found = 0;
    for (int i = 0; i < g.map.num_st; i++) {
        Structure *s = &g.map.st[i];
        if (s->type == ST_GARAGE && s->team == 0 && ++found == 2) {
            map_set(&g.map, s->x + 1, s->y + 3, TILE_ROCK);
            break;
        }
    }
    assert(found == 2);
    map_check_playability(&g, &check, MAP_MODE_FLAG);
    assert(check.errors);
    int diagnosed = 0;
    for (int i = 0; i < check.errors; i++)
        diagnosed |= strstr(check.issues[i].text, "GARAGE 2 EXIT BLOCKED") != NULL;
    assert(diagnosed);
}

static void shape_test(void) {
    char error[64];
    MapShapeMask mask;
    assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
    MapShape shape = {MAP_SHAPE_LINE, 10, 40, 20, 45, 1, MAP_SYMMETRY_HORIZONTAL};
    assert(!map_shape_mask(&g.map, &shape, &mask, error));
    assert(map_shape_has(&mask, 10, 40) && map_shape_has(&mask, 53, 40));
    old = g.map;
    assert(!map_shape_paint(&g.map, g.bases, &mask, TILE_ROAD, g.biome, 0, error));
    assert(!memcmp(&old, &g.map, sizeof old));
    assert(!map_shape_paint(&g.map, g.bases, &mask, TILE_ROAD, g.biome, 1, error));
    assert(g.map.type[40][10] == TILE_ROAD);
    shape = (MapShape){MAP_SHAPE_RECTANGLE, 40, 35, 50, 45, 1, 0};
    assert(!map_shape_mask(&g.map, &shape, &mask, error) && mask.count == 40);
    shape = (MapShape){MAP_SHAPE_CIRCLE, 40, 40, 44, 40, 1, 0};
    assert(!map_shape_mask(&g.map, &shape, &mask, error));
    assert(map_shape_has(&mask, 40, 36) && map_shape_has(&mask, 44, 40) && !map_shape_has(&mask, 40, 40));
    shape.kind = MAP_SHAPE_FILLED_CIRCLE;
    assert(!map_shape_mask(&g.map, &shape, &mask, error));
    assert(mask.count == 49 && map_shape_has(&mask, 40, 40) && !map_shape_has(&mask, 44, 44));
    shape = (MapShape){MAP_SHAPE_FILLED_RECTANGLE, 50, 45, 40, 35, 1, 0};
    assert(!map_shape_mask(&g.map, &shape, &mask, error) && mask.count == 121);
    assert(map_shape_has(&mask, 45, 40));
    shape = (MapShape){MAP_SHAPE_FILLED_CIRCLE, 40, 40, 44, 40, 1, 0};
    shape.x0 = 1;
    shape.x1 = 9;
    assert(map_shape_mask(&g.map, &shape, &mask, error));
}
static void pocket(Map *m, int x0, int y0, int n) {      /* a walled square of open sand, n inside */
    for (int y = y0; y <= y0 + n + 1; y++)
        for (int x = x0; x <= x0 + n + 1; x++)
            map_set(m, x, y, (x == x0 || y == y0 || x == x0 + n + 1 || y == y0 + n + 1) ? TILE_WALL : TILE_SAND);
}
static void fill_test(void) {
    char error[64];
    MapShapeMask mask;
    assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
    pocket(&g.map, 20, 20, 9);
    pocket(&g.map, g.map.w - 1 - 29, 20, 9);             /* its left/right mirror */
    assert(!map_fill_mask(&g.map, g.bases, 25, 25, TILE_ROAD, 0, &mask, error) && mask.count == 81);
    assert(map_shape_has(&mask, 21, 21) && map_shape_has(&mask, 29, 29) && !map_shape_has(&mask, 20, 25));
    old = g.map;
    assert(!map_shape_paint(&g.map, g.bases, &mask, TILE_ROAD, g.biome, 1, error));
    assert(g.map.type[25][25] == TILE_ROAD && g.map.type[25][20] == TILE_WALL && g.map.type[19][25] == old.type[19][25]);
    assert(map_fill_mask(&g.map, g.bases, 25, 25, TILE_ROAD, 0, &mask, error) && strstr(error, "ALREADY"));
    /* symmetry: the mirrored pocket too, one transaction */
    assert(!map_fill_mask(&g.map, g.bases, 25, 25, TILE_WATER, MAP_SYMMETRY_HORIZONTAL, &mask, error) && mask.count == 162);
    assert(map_shape_has(&mask, g.map.w - 1 - 25, 25));
    /* a building or a blocked spawn stops it; buildings are never filled over */
    pocket(&g.map, 20, 34, 9);
    assert(map_place_structure(&g.map, ST_BUNKER, 24, 38, TEAM_INDEPENDENT) >= 0);
    assert(!map_fill_mask(&g.map, g.bases, 21, 35, TILE_ROCK, 0, &mask, error) && mask.count == 81 - 4);
    assert(!map_shape_has(&mask, 24, 38));
    assert(map_fill_mask(&g.map, g.bases, 24, 38, TILE_ROCK, 0, &mask, error));
    g.map.spawn_tx[0] = 22; g.map.spawn_ty[0] = 36; g.map.num_spawns = 1;
    assert(!map_fill_mask(&g.map, g.bases, 21, 35, TILE_ROCK, 0, &mask, error) && !map_shape_has(&mask, 22, 36));
    assert(!map_fill_mask(&g.map, g.bases, 21, 35, TILE_ROAD, 0, &mask, error) && map_shape_has(&mask, 22, 36));
    g.map.num_spawns = 0;
    /* the world's ground only: ice is Winter's */
    g.biome = BIOME_DESERT;
    assert(!map_fill_mask(&g.map, g.bases, 21, 35, TILE_ICE, 0, &mask, error));
    assert(map_shape_paint(&g.map, g.bases, &mask, TILE_ICE, g.biome, 0, error));
    /* a generated base's ground is never part of a fill */
    game_init(&g, 31, BIOME_CLASSIC);
    {
        int bx = g.bases[0].x0 - 2, by = g.bases[0].y0 + 3, x, y, inside = 0;
        if (g.map.type[by][bx] == TILE_ROAD) map_set(&g.map, bx, by, TILE_SAND);
        if (!map_fill_mask(&g.map, g.bases, bx, by, TILE_ROAD, 0, &mask, error))
            for (y = g.bases[0].y0; y <= g.bases[0].y1; y++)
                for (x = g.bases[0].x0; x <= g.bases[0].x1; x++) inside += map_shape_has(&mask, x, y);
        assert(!inside);
    }
    assert(map_fill_mask(&g.map, g.bases, g.bases[0].x0 + 3, g.bases[0].y0 + 3, TILE_ROAD, 0, &mask, error));
    puts("Fill: bounded regions, symmetry, buildings, spawns, world ground and generated bases ok");
}
static void coverage_test(void) {
    char error[64];
    static MapCoverage cov;
    assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
    for (int y = 25; y < 40; y++)
        for (int x = 20; x < 50; x++) map_set(&g.map, x, y, TILE_SAND);
    int gun = map_place_structure(&g.map, ST_T_CANNON, 30, 30, TEAM_ENEMY);
    assert(gun >= 0);
    assert(game_turret_threat(&g.map, gun, 35, 30) == 2);      /* due east: on a lane, it fires */
    assert(game_turret_threat(&g.map, gun, 35, 32) == 1);      /* in sight, between lanes */
    assert(game_turret_threat(&g.map, gun, 33, 33) == 2);      /* the diagonal is a lane too */
    assert(game_turret_threat(&g.map, gun, 44, 30) == 0);      /* out of its 170 px */
    map_set(&g.map, 32, 30, TILE_WALL);
    assert(game_turret_threat(&g.map, gun, 35, 30) == 0);      /* a wall in the way */
    assert(map_coverage(&g.map, TEAM_PLAYER, &cov) == 1 && cov.guns[32][35] == 1 && !cov.lanes[32][35]);
    assert(!cov.guns[30][35] && cov.lanes[30][28] == 1 && cov.most == 1);
    assert(map_coverage(&g.map, TEAM_ENEMY, &cov) == 0 && !cov.guns[30][28]);   /* its own side's tanks: safe */
    int mortar = map_place_structure(&g.map, ST_T_MORTAR, 40, 34, TEAM_INDEPENDENT);
    assert(mortar >= 0);
    for (int y = 31; y < 39; y++) map_set(&g.map, 38, y, TILE_WALL);
    assert(game_turret_threat(&g.map, mortar, 34, 35) == 2);   /* lobbed over the wall, any angle */
    assert(map_coverage(&g.map, TEAM_ENEMY, &cov) == 1 && cov.lanes[35][34] == 1);   /* independent: both sides */
    assert(map_coverage(&g.map, TEAM_PLAYER, &cov) == 2 && cov.guns[33][33] == 2 && cov.most >= 2);
    g.map.st[gun].hp = 0;
    assert(game_turret_threat(&g.map, gun, 33, 33) == 0);      /* destroyed: no threat */
    {   /* the overlay agrees with real combat: a parked tank on a lane is shot, one between lanes isn't */
        int lane_hit = 0, off_hit = 0;
        for (int trial = 0; trial < 2; trial++) {
            InputBits in[MAX_TANKS] = {0};
            assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
            for (int y = 25; y < 40; y++)
                for (int x = 20; x < 50; x++) map_set(&g.map, x, y, TILE_SAND);
            int cannon = map_place_structure(&g.map, ST_T_CANNON, 30, 30, TEAM_ENEMY);
            int tx = 36, ty = trial ? 32 : 30, t;
            assert(game_turret_threat(&g.map, cannon, tx, ty) == (trial ? 1 : 2));
            g.num_tanks = 0; g.winner = -1;
            t = game_add_tank(&g, TANK_MEDIUM, TEAM_PLAYER, FX(tx * TILE_SIZE + 8), FX(ty * TILE_SIZE + 8));
            assert(t == 0);
            int fired = 0;                               /* (the cannon's own shots: helicopters and soldiers aside) */
            for (int k = 0; k < 400; k++) {
                game_tick(&g, in);
                for (int q = 0; q < MAX_SHOTS; q++)
                    fired += g.shots[q].active && g.shots[q].src_sid == cannon + 1;
            }
            if (fired) { if (trial) off_hit = 1; else lane_hit = 1; }
        }
        assert(lane_hit && !off_hit);
    }
    puts("Coverage: range, sight, firing lanes, mortars, teams and destroyed guns ok; matches real turret fire");
}
static Game gen_a, gen_b;
static int tiles_of(const Game *x, int t) {
    int n = 0;
    for (int y = 0; y < x->map.h; y++)
        for (int xx = 0; xx < x->map.w; xx++) n += x->map.type[y][xx] == t;
    return n;
}
static int near_base(const Game *x, int tx, int ty) {
    for (int k = 0; k < 2; k++) {
        const Base *b = &x->bases[k];
        if (tx >= b->x0 - 2 && tx <= b->x1 + 2 && ty >= b->y0 - 2 && ty <= b->y1 + 7) return 1;
    }
    return 0;
}
static void generator_test(void) {
    WorldgenStyle plain = WORLDGEN_STYLE_DEFAULT, dry = plain, woods = plain, sym = plain;
    /* the default style is exactly the generator matches use: every world and size */
    for (int biome = 0; biome < BIOME_COUNT; biome++)
        for (int size = 0; size < MAP_SIZES; size++) {
            map_set_next_size(size); game_init(&gen_a, 977u + (unsigned)biome, (Biome)biome);
            map_set_next_size(size); worldgen_set_next_style(&plain); game_init(&gen_b, 977u + (unsigned)biome, (Biome)biome);
            assert(!memcmp(&gen_a, &gen_b, sizeof gen_a));
        }
    map_set_next_size(SIZE_LARGE);
    /* one use only: the next map is the usual again */
    dry.water = 0;
    worldgen_set_next_style(&dry); game_init(&gen_b, 4242, BIOME_JUNGLE);
    game_init(&gen_a, 4242, BIOME_JUNGLE);
    assert(tiles_of(&gen_b, TILE_WATER) == 0 && tiles_of(&gen_a, TILE_WATER) > 100);
    game_init(&gen_b, 4242, BIOME_JUNGLE);
    assert(!memcmp(&gen_a, &gen_b, sizeof gen_a));
    woods.forest = 200;
    worldgen_set_next_style(&woods); game_init(&gen_b, 4242, BIOME_JUNGLE);
    assert(tiles_of(&gen_b, TILE_TREE) + tiles_of(&gen_b, TILE_CANOPY) >
           (tiles_of(&gen_a, TILE_TREE) + tiles_of(&gen_a, TILE_CANOPY)) * 3 / 2);
    /* symmetry: the ground is each half turned round (the camp's helipads and its cleared guns aside) */
    sym.symmetric = 1;
    for (int size = 0; size < MAP_SIZES; size++)
        for (unsigned seed = 1; seed < 5; seed++) {
            map_set_next_size(size); worldgen_set_next_style(&sym); game_init(&gen_b, seed * 31u, BIOME_DESERT);
            for (int y = 1; y < gen_b.map.h - 1; y++)
                for (int x = 1; x < gen_b.map.w - 1; x++) {
                    int mx = gen_b.map.w - 1 - x, my = gen_b.map.h - 1 - y, t = gen_b.map.type[y][x], u = gen_b.map.type[my][mx];
                    if (near_base(&gen_b, x, y) || near_base(&gen_b, mx, my) || t == u) continue;
                    assert(t == TILE_BUILDING || t == TILE_FLOOR || u == TILE_BUILDING || u == TILE_FLOOR);
                }
            const Base *c = &gen_b.bases[TEAM_PLAYER], *f = &gen_b.bases[TEAM_ENEMY];
            assert(abs((c->x0 + c->x1) - (2 * gen_b.map.w - 2 - (f->x0 + f->x1))) <= 2);   /* the bases in mirrored corners */
        }
    map_set_next_size(SIZE_LARGE);
    puts("Generator styles: default unchanged, one use, water/forest amounts, 180-degree symmetry ok");
}
static void balance_test(void) {
    MapPlaytestStats st;
    static MapCheck mc;
    char v[48], r[48];
    memset(&st, 0, sizeof st);
    map_balance_lines(&st, NULL, v, r);
    assert(!strcmp(v, "BALANCE: NO PLAYTEST YET") && !r[0]);
    st.completed = 8; st.wins[0] = 6; st.wins[1] = 2;
    map_balance_lines(&st, NULL, v, r);
    assert(strstr(v, "TOO FEW DECIDED MATCHES (8)"));
    st.completed = 40; st.wins[0] = 22; st.wins[1] = 18;   /* 55%: inside chance for 40 (margin 15) */
    map_balance_lines(&st, NULL, v, r);
    assert(!strcmp(v, "BALANCE: EVEN - CAMP WON 55% OF 40"));
    st.wins[0] = 29; st.wins[1] = 9; st.draws = 2;         /* 76% of 38 decided */
    map_balance_lines(&st, NULL, v, r);
    assert(!strcmp(v, "BALANCE: CAMP FAVOURED - 76% OF 38"));
    st.wins[0] = 5; st.wins[1] = 35;
    map_balance_lines(&st, NULL, v, r);
    assert(!strcmp(v, "BALANCE: FORTRESS FAVOURED - 88% OF 40"));
    memset(&mc, 0, sizeof mc);
    mc.metric_count[0] = 2; mc.metrics[0][0].distance = 40; mc.metrics[0][1].distance = 60;   /* mean 50 */
    mc.metric_count[1] = 1; mc.metrics[1][0].distance = 61;                                   /* mean 61 */
    map_balance_lines(&st, &mc, v, r);
    assert(!strcmp(r, "CAMP ROUTES 18% SHORTER"));
    mc.metrics[1][0].distance = 52;
    map_balance_lines(&st, &mc, v, r);
    assert(!strcmp(r, "ROUTES EVEN - 4% APART"));
    mc.metric_count[1] = 0;
    map_balance_lines(&st, &mc, v, r);
    assert(!r[0]);
    puts("Balance lines: no run, too few, even within chance, favoured sides, route comparison ok");
}
static void selection_test(void) {
    char error[64];
    assert(!map_edit_template(&g, MAP_MODE_TDM, 2, SIZE_SMALL, error));
    map_set(&g.map, 30, 40, TILE_ROAD);
    map_set(&g.map, 31, 40, TILE_WALL);
    MapSelection r = {30, 40, 31, 41};
    old = g.map;
    assert(!map_selection_edit(&g.map, g.bases, r, MAP_SELECTION_MOVE, 35, 40, 0, 0, g.biome, 0, error) &&
           !memcmp(&old, &g.map, sizeof old));
    assert(!map_selection_edit(&g.map, g.bases, r, MAP_SELECTION_MOVE, 31, 40, 0, 0, g.biome, 1, error));
    assert(g.map.type[40][30] == TILE_SAND && g.map.type[40][31] == TILE_ROAD &&
           g.map.type[40][32] == TILE_WALL);
    r = (MapSelection){31, 40, 32, 41};
    assert(!map_selection_edit(&g.map, g.bases, r, MAP_SELECTION_REPLACE, 0, 0, TILE_ROAD, TILE_WATER,
                               g.biome, 1, error));
    assert(g.map.type[40][31] == TILE_WATER && g.map.type[40][32] == TILE_WALL);
    old = g.map;
    assert(map_selection_edit(&g.map, g.bases, r, MAP_SELECTION_MOVE, 63, 63, 0, 0, g.biome, 1, error) &&
           !memcmp(&old, &g.map, sizeof old));
    assert(!map_selection_edit(&g.map, g.bases, r, MAP_SELECTION_DELETE, 0, 0, 0, 0, g.biome, 1, error));
    assert(g.map.type[40][32] == TILE_SAND);
}
static void resize_test(void) {
    char error[64];
    MapResizeInfo info;
    assert(!map_edit_template(&g, MAP_MODE_CONQUEST, 2, SIZE_SMALL, error));
    map_set(&g.map, 40, 40, TILE_ROAD);
    old = g.map;
    assert(!map_edit_resize(&g, SIZE_MEDIUM, 0, &info, error) && !memcmp(&old, &g.map, sizeof old));
    assert(!map_edit_resize(&g, SIZE_MEDIUM, 1, &info, error));
    assert(g.map.w == 96 && g.map.type[40][40] == TILE_ROAD && g.map.type[40][63] == TILE_SAND &&
           g.map.type[40][95] == TILE_ROCK);
    int i = map_place_structure(&g.map, ST_BUNKER, 70, 70, TEAM_ENEMY);
    assert(i >= 0);
    g.map.num_points = 1;
    g.map.point_tx[0] = 80;
    g.map.point_ty[0] = 80;
    old = g.map;
    assert(!map_edit_resize(&g, SIZE_SMALL, 0, &info, error) && info.buildings == 1 && info.objectives == 1 &&
           !memcmp(&old, &g.map, sizeof old));
    assert(!map_edit_resize(&g, SIZE_SMALL, 1, &info, error));
    assert(g.map.type[40][40] == TILE_ROAD && g.map.st[i].type == ST_NONE && !g.map.num_points);
    assert(!map_custom_error(&g.map, g.bases));
}

static void object_inspector_test(void) {
    MapObjectInfo info;
    char line[16];
    TurretSpecs specs;
    memset(&g, 0, sizeof g);
    map_set_next_size(SIZE_SMALL);
    map_fill(&g.map, TILE_SAND);
    int garage = map_place_structure(&g.map, ST_GARAGE, 20, 20, TEAM_PLAYER);
    assert(map_object_at(&g.map, 20, 20) == garage && map_object_at(&g.map, 21, 21) == garage);
    assert(map_object_at(&g.map, -1, 20) == -1 && map_object_at(&g.map, 0, 0) == -1);
    old = g.map;
    assert(map_object_inspect(&g.map, garage, &info));
    assert(info.index == garage && info.w == 3 && info.h == 3 && info.team == TEAM_PLAYER &&
           info.indestructible);
    assert(info.space == 16 && info.free_space == 16 && !info.exit_blocked);
    assert(!memcmp(&g.map, &old, sizeof old));
    map_object_line(&info, 4, line);
    assert(!strcmp(line, "IMMUNE"));
    map_object_line(&info, 11, line);
    assert(!strcmp(line, "EXIT OK"));
    map_set(&g.map, 21, 23, TILE_WALL);
    old = g.map;
    assert(map_object_inspect(&g.map, garage, &info) && info.exit_blocked && info.free_space == 15);
    map_object_line(&info, 11, line);
    assert(!strcmp(line, "EXIT STOP"));
    assert(!memcmp(&g.map, &old, sizeof old));
    int gate = map_place_structure(&g.map, ST_GATE_H, 20, 23, TEAM_PLAYER);
    assert(map_object_inspect(&g.map, garage, &info) && !info.exit_blocked);
    g.map.st[gate].team = TEAM_ENEMY;
    assert(map_object_inspect(&g.map, garage, &info) && info.exit_blocked);
    int gun = map_place_structure(&g.map, ST_T_ROCKET, 40, 40, TEAM_INDEPENDENT);
    old = g.map;
    assert(map_object_inspect(&g.map, gun, &info));
    assert(info.weapon.damage == 6 && info.weapon.salvo == 2 && info.weapon.range_px == 220 &&
           info.weapon.rpm == 63);
    assert(info.score == 175 && info.hp == 8 && !info.indestructible && !memcmp(&old, &g.map, sizeof old));
    map_object_line(&info, 1, line);
    assert(!strcmp(line, "INDEP."));
    /* Compare the displayed per-projectile damage/salvo with actual combat. */
    g.winner = -1;
    assert(game_add_tank(&g, TANK_LIGHT, TEAM_PLAYER, FX(41 * 16), FX(41 * 16 + 60)) >= 0);
    InputBits inputs[MAX_TANKS] = {0};
    game_tick(&g, inputs);
    int shots = 0;
    for (int i = 0; i < MAX_SHOTS; i++)
        if (g.shots[i].active) {
            assert(g.shots[i].damage == info.weapon.damage && g.shots[i].kind == SHOT_ROCKET);
            shots++;
        }
    assert(shots == info.weapon.salvo);

    for (int type = 1; type < ST_TYPE_COUNT; type++) {
        int index = map_place_structure(&g.map, (StructType)type, 50, 50, TEAM_ENEMY);
        assert(map_object_inspect(&g.map, index, &info));
        for (int row = 0; row < 12; row++) {
            map_object_line(&info, row, line);
            assert(strlen(line) <= 9);
        }
        assert(game_turret_specs(type, &specs) == !!(struct_info[type].flags & SF_TURRET));
        if (specs.damage)
            assert(specs.rpm > 0 && specs.reload_ticks > 0 && specs.range_px > 0);
        for (int y = 50; y < 50 + info.h; y++)
            for (int x = 50; x < 50 + info.w; x++)
                map_set(&g.map, x, y, TILE_SAND);
        g.map.st[index].type = ST_NONE;
    }
    assert(!game_turret_specs(-1, &specs) && !specs.damage);
    assert(!game_turret_specs(ST_TYPE_COUNT, &specs) && !game_turret_specs(ST_T_MG, NULL));
    g.map.st[gun].hp = 0;
    assert(map_object_at(&g.map, 40, 40) == -1 && !map_object_inspect(&g.map, gun, &info));
    g.map.sid[10][10] = MAX_STRUCTS + 1;
    assert(map_object_at(&g.map, 10, 10) == -1);
    int edge = map_place_structure(&g.map, ST_BUNKER, 0, 0, TEAM_PLAYER);
    assert(map_object_inspect(&g.map, edge, &info) && info.free_space < info.space);
    assert(!map_object_inspect(&g.map, MAX_STRUCTS, &info) && info.index == -1);
    puts("Object inspector: read-only footprints/floors, ownership, combat stats, gate permissions and "
         "blocked garage exits ok");
}
static void exposure_test(void) {          /* guns and water on each side's routes */
    char error[64], fire[48], water[48];
    MapRouteExposure ex[2], base[2];
    int x, y, rx = -1, ry = -1;
    memset(&g, 0, sizeof g);
    g.biome = BIOME_DESERT;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 2, SIZE_LARGE, error));
    map_check_playability(&g, &check, MAP_MODE_FLAG);
    assert(map_route_exposure(&g.map, &check, base) && base[0].tiles > 10 && base[1].tiles > 10);
    for (y = 3; y < g.map.h - 3 && rx < 0; y++)         /* a camp route tile, open ground east of it */
        for (x = 3; x < g.map.w - 6; x++)
            if ((check.route[y][x] & 5) && !g.map.sid[y][x] && !g.map.sid[y][x + 3] && !g.map.sid[y][x + 2] &&
                !(tile_info[g.map.type[y][x]].flags & TF_SOLID) && !(tile_info[g.map.type[y][x + 1]].flags & TF_BLOCKS_SHOT) &&
                !(tile_info[g.map.type[y][x + 2]].flags & TF_BLOCKS_SHOT)) { rx = x; ry = y; break; }
    assert(rx > 0);
    assert(map_place_structure(&g.map, ST_T_CANNON, rx + 3, ry, TEAM_ENEMY) >= 0);
    map_set(&g.map, rx, ry, TILE_SHALLOW);
    assert(map_route_exposure(&g.map, &check, ex));
    assert(ex[0].fire > base[0].fire && ex[0].fords == base[0].fords + 1);
    map_exposure_lines(ex, fire, water);
    assert(strstr(fire, "UNDER FIRE") && strstr(water, "FORDS"));
    printf("route exposure: camp %d of %d tiles under fire (was %d), fortress %d of %d\n", ex[0].fire, ex[0].tiles, base[0].fire, ex[1].fire, ex[1].tiles);
}
static void diff_test(void) {              /* the changes between two versions of a map */
    static Map before, after;
    static uint8_t mask[MAP_H][MAP_W];
    MapDiffInfo info;
    char error[64];
    int i, moved = -1;
    memset(&g, 0, sizeof g);
    g.biome = BIOME_JUNGLE;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 2, SIZE_LARGE, error));
    before = after = g.map;
    assert(map_diff(&before, &after, mask, &info) == 0 && !info.tiles && !info.added && !info.removed);
    map_set(&after, 60, 60, TILE_WATER); map_set(&after, 61, 60, TILE_BRIDGE);
    assert(map_place_structure(&after, ST_BUNKER, 70, 70, TEAM_ENEMY) >= 0);
    for (i = 0; i < after.num_st && moved < 0; i++)
        if (after.st[i].type == ST_TOWER || after.st[i].type == ST_DEPOT) moved = i;
    after.triggers[0] = (MapTrigger){TRIG_TIME, 0, TRIGA_DRAW, 0, 0, 5, 0, 0, 0, 0, 0, 0, ""};
    after.num_triggers = 1;
    after.time = (uint8_t)((before.time + 1) % TIME_COUNT);
    map_diff(&before, &after, mask, &info);
    assert(info.tiles == 2 && info.added == 1 && info.removed == 0 && info.triggers == 1 && info.settings == 1);
    assert(mask[60][60] == MAP_DIFF_GROUND && mask[70][70] == MAP_DIFF_ADDED && mask[71][71] == MAP_DIFF_ADDED);
    map_diff(&after, &before, mask, &info);              /* (the other way: removed) */
    assert(info.removed == 1 && mask[70][70] == MAP_DIFF_REMOVED);
}
static void terrain_selection_and_restore(void)
{
    char error[64];
    MapSelection r = {50, 50, 51, 51};
    static Map version;
    static MapClip clip;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 2, SIZE_LARGE, error));
    g.biome = BIOME_JUNGLE;
    map_set(&g.map, 50, 50, TILE_ROAD);
    map_set(&g.map, 50, 51, TILE_TREE);
    int bunker = map_place_structure(&g.map, ST_BUNKER, 51, 50, TEAM_ENEMY);
    assert(bunker >= 0);
    g.map.zones[0] = (MapZone){1, 50, 50, 2, 2};
    assert(!map_clip_copy_terrain(&clip, &g.map, g.bases, r, error));
    assert(clip.terrain_only && !clip.n && clip.tiles[0][1] == TILE_COUNT);
    assert(!map_clip_paste(&g.map, g.bases, &clip, 60, 60, 1, g.biome, error));
    assert(g.map.type[60][60] == TILE_ROAD && g.map.type[60][61] == TILE_SAND);
    int destination = map_place_structure(&g.map, ST_TOWER, 62, 62, TEAM_PLAYER);
    assert(destination >= 0);
    old = g.map;
    assert(map_terrain_selection_edit(&g.map, g.bases, r, MAP_SELECTION_MOVE, 62, 62, 0, 0, g.biome, 1, error));
    assert(!memcmp(&g.map, &old, sizeof old));
    assert(!map_terrain_selection_edit(&g.map, g.bases, r, MAP_SELECTION_MOVE, 50, 51, 0, 0, g.biome, 1, error));
    assert(g.map.type[50][50] == TILE_SAND && g.map.type[51][50] == TILE_ROAD && g.map.type[52][50] == TILE_TREE);
    assert(g.map.sid[50][51] == bunker + 1 && g.map.zones[0].used);
    assert(!map_terrain_selection_edit(&g.map, g.bases, r, MAP_SELECTION_REPLACE, 0, 0, TILE_ROAD, TILE_RUBBLE, g.biome, 1, error));
    assert(g.map.type[51][50] == TILE_RUBBLE && g.map.sid[50][51] == bunker + 1);
    version = g.map;
    map_set(&g.map, 50, 50, TILE_WATER);
    g.map.st[bunker].team = TEAM_PLAYER;
    map_set(&g.map, 48, 48, TILE_ROCK);
    old = g.map;
    assert(map_restore_area(&g.map, g.bases, &version, r, g.biome, 1, error) < 0);
    assert(!memcmp(&old, &g.map, sizeof old));
    r.x1 = 53; r.y1 = 53;
    assert(map_restore_area(&g.map, g.bases, &version, r, g.biome, 0, error) > 0);
    assert(!memcmp(&old, &g.map, sizeof old));
    assert(map_restore_area(&g.map, g.bases, &version, r, g.biome, 1, error) > 0);
    assert(g.map.type[50][50] == TILE_SAND && g.map.type[48][48] == TILE_ROCK && g.map.zones[0].used);
    int sid = g.map.sid[50][51];
    assert(sid && g.map.st[sid - 1].type == ST_BUNKER && g.map.st[sid - 1].team == TEAM_ENEMY);
}

static void bridge_out(void)
{
    static MapBridgeReport report;
    memset(&g, 0, sizeof g);
    map_fill(&g.map, TILE_SAND);
    map_no_camps(g.bases);
    g.biome = BIOME_JUNGLE;
    g.map.arena = 1;
    g.map.num_spawns = 2;
    g.map.spawn_tx[0] = 30; g.map.spawn_ty[0] = 40;
    g.map.spawn_tx[1] = 90; g.map.spawn_ty[1] = 90;
    for (int y = 1; y < g.map.h - 1; y++)
        for (int x = 63; x <= 64; x++)
            map_set(&g.map, x, y, y == 60 ? TILE_BRIDGE : TILE_WATER);
    for (int fixed = 0; fixed < 2; fixed++) {
        g.map.bridges_fixed = (uint8_t)fixed;
        old = g.map;
        MapBridgeJob *job = map_bridge_check_begin(&g, 63, 60, MAP_MODE_CLASSIC, &report);
        assert(job && report.tiles == 2 && report.repairable == !fixed);
        while (!map_bridge_check_step(job, 1024)) {}
        map_bridge_check_cancel(job);
        assert(!memcmp(&old, &g.map, sizeof old));
        assert(report.count == 2 && report.losses[0].route.source == 1 && report.losses[1].route.source == 2);
        assert(!report.losses[0].breach_only && !report.losses[1].breach_only);
        assert(report.repair_reached[0] == !fixed && report.repair_reached[1] == !fixed);
    }
    map_set(&g.map, 63, 30, TILE_ROAD);
    map_set(&g.map, 64, 30, TILE_ROAD);
    MapBridgeJob *job = map_bridge_check_begin(&g, 64, 60, MAP_MODE_CLASSIC, &report);
    assert(job);
    while (!map_bridge_check_step(job, 1024)) {}
    map_bridge_check_cancel(job);
    assert(!report.count);
}

static void layers_and_spawn_reachability(void)
{
    char error[64];
    static Map version;
    static MapReachability reach;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 2, SIZE_LARGE, error));
    g.biome = BIOME_JUNGLE;
    MapSelection area = {50, 50, 52, 52};
    map_set(&g.map, 50, 50, TILE_ROAD);
    map_set(&g.map, 65, 65, TILE_ICE);
    int id = map_place_structure(&g.map, ST_TOWER, 51, 51, TEAM_ENEMY);
    assert(id >= 0);
    g.map.zones[0] = (MapZone){1, 50, 50, 2, 2};
    g.map.triggers[0] = (MapTrigger){.cond=TRIG_ENTER,.cval=1,.act=TRIGA_WIN};
    g.map.num_triggers = 1;
    assert(map_zone_references(&g.map, area) == 1);
    assert(map_selection_layers(&g.map, g.bases, area, MAP_SELECTION_DELETE, 0, 0,
                                g.biome, MAP_LAYER_ZONES, 1, error) < 0);
    version = g.map;
    assert(!map_selection_layers(&g.map, g.bases, area, MAP_SELECTION_MOVE, 65, 65,
                                 g.biome, MAP_LAYER_BUILDINGS | MAP_LAYER_ZONES, 1, error));
    assert(g.map.type[50][50] == TILE_ROAD && g.map.type[65][65] == TILE_ICE);
    assert(!g.map.sid[51][51] && g.map.sid[66][66] && g.map.st[g.map.sid[66][66]-1].team == TEAM_ENEMY);
    assert(g.map.zones[0].x == 65 && g.map.triggers[0].cval == 1);
    assert(map_restore_area_layers(&g.map, g.bases, &version, area, g.biome, MAP_LAYER_ZONES, 1, error) < 0);
    MapSelection both = {50, 50, 66, 66};
    assert(map_restore_area_layers(&g.map, g.bases, &version, both, g.biome, MAP_LAYER_ZONES, 1, error) == 1);
    assert(g.map.zones[0].x == 50 && g.map.sid[66][66] && !g.map.sid[51][51]);
    assert(!map_selection_layers(&g.map, g.bases, area, MAP_SELECTION_DUPLICATE, 70, 70,
                                  g.biome, MAP_LAYER_ZONES, 1, error));
    assert(g.map.zones[1].x == 70 && g.map.num_triggers == 1);

    map_fill(&g.map, TILE_SAND);
    g.map.arena = 1;
    g.map.num_spawns = 2;
    g.map.spawn_tx[0] = 30; g.map.spawn_ty[0] = 60;
    g.map.spawn_tx[1] = 90; g.map.spawn_ty[1] = 90;
    for (int y = 1; y < g.map.h - 1; y++)
        map_set(&g.map, 63, y, y == 60 ? TILE_WALL : TILE_WATER);
    MapReachJob *job = map_reach_begin(&g.map, 30, 60, &reach);
    assert(job);
    while (!map_reach_step(job, 1024)) {}
    map_reach_cancel(job);
    assert(reach.open && reach.breach && reach.tiles[60][62] == 1 && reach.tiles[60][65] == 2);
    assert(reach.tiles[61][63] == 0 && !map_reach_begin(&g.map, 31, 60, &reach));
    job = map_reach_begin(&g.map, 90, 90, &reach);
    assert(job);
    while (!map_reach_step(job, 1024)) {}
    map_reach_cancel(job);
    assert(reach.tiles[60][62] == 2 && reach.tiles[60][65] == 1);
}

static void crossing_route_warnings(void)
{
    static MapTerrainPlan plan;
    static uint8_t group[MAP_H][MAP_W];
    MapCrossingWarning warning;
    memset(&g, 0, sizeof g);
    map_fill(&g.map, TILE_SAND);
    g.biome = BIOME_JUNGLE;
    g.map.arena = 1;
    g.map.num_spawns = 2;
    g.map.spawn_tx[0] = 30; g.map.spawn_ty[0] = 60;
    g.map.spawn_tx[1] = 90; g.map.spawn_ty[1] = 60;
    for (int y = 1; y < g.map.h - 1; y++)
        map_set(&g.map, 63, y, y == 60 ? TILE_ROAD : TILE_WATER);
    plan.tiles[60][63] = TILE_WATER + 1;
    group[60][63] = 1;
    MapCrossingJob *job = map_crossing_check_begin(&g, MAP_MODE_CLASSIC, plan.tiles, group, 1, TILE_SHALLOW, &warning);
    assert(job);
    while (!map_crossing_check_step(job, 1024)) {}
    map_crossing_check_cancel(job);
    assert(warning.lost == 2 && warning.responsible_gaps == 1 && !warning.unavailable);
    assert(g.map.type[60][63] == TILE_ROAD);
    map_set(&g.map, 63, 50, TILE_BRIDGE);
    job = map_crossing_check_begin(&g, MAP_MODE_CLASSIC, plan.tiles, group, 1, TILE_SHALLOW, &warning);
    assert(job);
    while (!map_crossing_check_step(job, 1024)) {}
    map_crossing_check_cancel(job);
    assert(!warning.lost && !warning.responsible_gaps);
}

int main(void) {
    crossing_route_warnings();
    layers_and_spawn_reachability();
    terrain_selection_and_restore();
    bridge_out();
    diff_test();
    exposure_test();
    fill_test();
    coverage_test();
    generator_test();
    balance_test();
    object_inspector_test();
    shape_test();
    selection_test();
    resize_test();
    template_test();
    history_test();
    clipboard_test();
    symmetry_test();
    bounded_check_test();
    secondary_exit_test();
    puts("Shared map editing: templates, bounded history, atomic clipboard/transforms, symmetry and "
         "per-spawn validation passed");
    return 0;
}
