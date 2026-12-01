/* SPDX-License-Identifier: MIT
 * Shallow and deep water: the tile and the map setting in files, what they do to a tank,
 * the computer's tanks keeping out of the deep, a flag that can't sink, the checksum. */
#include <stdio.h>
#include <string.h>
#include "core/game.h"
#include "core/match.h"
#include "common/rules.h"
#include "common/mapcheck.h"

static Game game;
static char text[MAPFILE_MAX];
static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, #c); failures++; } } while (0)

static MatchSetup setup(int world)
{
    MatchSetup ms = {0};
    ms.seed = 91; ms.biome = (uint8_t)world; ms.camp_garages = 4;
    ms.versus = 1; ms.players = 2; ms.lives = 5; ms.no_powerups = 1;
    ms.cls[0] = ms.cls[1] = TANK_MEDIUM; ms.team[1] = TEAM_ENEMY;
    return ms;
}

/* open ground, nothing on it, tank 0 at tile 40,40 facing north (tank 1 well away). MAP_WATER_BARRIER:
 * as a recording from before deep water sank tanks (legacy_water) would play */
static void field(int world, int water)
{
    MatchSetup ms = setup(world);
    ms.legacy_water = water == MAP_WATER_BARRIER;
    CHECK(match_start(&game, &ms, NULL) == 0);
    CHECK(game.water_sinks == (water == MAP_WATER_SINKS));
    map_fill(&game.map, TILE_SAND);
    game.num_props = 0;
    memset(game.men, 0, sizeof game.men);
    memset(game.helis, 0, sizeof game.helis);
    memset(game.mines, 0, sizeof game.mines);
    memset(game.pickups, 0, sizeof game.pickups);
    game.tanks[0].x = game.tanks[0].prev_x = FX(40 * 16 + 8);
    game.tanks[0].y = game.tanks[0].prev_y = FX(40 * 16 + 8);
    game.tanks[0].angle = 0; game.tanks[0].speed = 0; game.tanks[0].fuel = 60000;
    game.tanks[1].x = game.tanks[1].prev_x = FX(90 * 16 + 8);
    game.tanks[1].y = game.tanks[1].prev_y = FX(90 * 16 + 8);
}

static void rows(int y0, int y1, TileType t)
{
    int x, y;
    for (y = y0; y <= y1; y++) for (x = 30; x <= 50; x++) map_set(&game.map, x, y, t);
}

static int drive(int ticks)                              /* tank 0 north: the tiles it got */
{
    InputBits in[MAX_TANKS] = { IN_UP };
    fx y = game.tanks[0].y;
    int i;
    for (i = 0; i < ticks && game.tanks[0].active && !game.tanks[0].respawn; i++) game_tick(&game, in);
    return (int)((y - game.tanks[0].y) >> 20);
}

static void file_round_trip(void)
{
    Base bases[2];
    Map *m = &game.map;
    char again[MAPFILE_MAX];
    Biome biome;
    int x = 0, y, px = 0, py = 0;
    game_init(&game, 5, BIOME_JUNGLE);
    for (y = 4; y < m->h - 4 && !px; y++)                /* open ground, away from anything built */
        for (x = 4; x < m->w - 4 && !px; x++)
            if (m->type[y][x] == TILE_SAND && m->type[y][x + 1] == TILE_SAND && !m->sid[y][x] && !m->sid[y][x + 1] &&
                !m->sid[y - 1][x] && !m->sid[y + 1][x + 1]) { px = x; py = y; }
    map_set(m, px, py, TILE_SHALLOW); map_set(m, px + 1, py, TILE_WATER); map_set(m, px + 1, py + 1, TILE_BRIDGE);
    map_set(m, px, py + 1, TILE_WRECK); m->bridges_fixed = 1;
    m->water = MAP_WATER_SINKS;
    CHECK(mapfile_save(m, game.bases, BIOME_JUNGLE, "Water", text, sizeof text) > 0);
    CHECK(strstr(text, "\nwater=sinks") != NULL);
    memset(&game, 0, sizeof game);
    CHECK(mapfile_load(&game.map, bases, &biome, NULL, 0, text, 5) == 0);
    CHECK(px && game.map.type[py][px] == TILE_SHALLOW && game.map.type[py][px + 1] == TILE_WATER &&
          game.map.type[py + 1][px + 1] == TILE_BRIDGE && game.map.type[py + 1][px] == TILE_WRECK && game.map.bridges_fixed);
    CHECK(game.map.water == MAP_WATER_SINKS);
    CHECK(mapfile_save(&game.map, bases, biome, "Water", again, sizeof again) > 0 && strstr(again, "\nwater=sinks"));
    m->water = MAP_WATER_BARRIER;                        /* (the original's: not written at all) */
    CHECK(mapfile_save(m, bases, biome, "Water", text, sizeof text) > 0 && !strstr(text, "water="));
}

static void where_allowed(void)
{
    CHECK(map_surface_allowed(BIOME_DESERT, 0, TILE_SHALLOW));
    CHECK(map_surface_allowed(BIOME_VOLCANIC, 0, TILE_SHALLOW));   /* (there: a crust on the lava) */
    CHECK(!map_surface_allowed(BIOME_DESERT, 1, TILE_SHALLOW));    /* the original's rules: none */
    CHECK(!map_surface_allowed(BIOME_MOON, 0, TILE_SHALLOW));
    CHECK(!map_surface_allowed(BIOME_CLASSIC, 0, TILE_SHALLOW));
    map_fill(&game.map, TILE_SAND); map_set(&game.map, 3, 3, TILE_SHALLOW);
    map_normalize_surfaces(&game.map, BIOME_DESERT, 1);
    CHECK(game.map.type[3][3] == TILE_SAND);              /* (dry: a ford stays a way across) */
    CHECK(map_water_depth(TILE_SAND) == 0 && map_water_depth(TILE_SHALLOW) == 1 && map_water_depth(TILE_WATER) == 2);
}

static void shallow_is_slow(void)
{
    int dry, wet;
    field(BIOME_JUNGLE, MAP_WATER_BARRIER);
    dry = drive(150);
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); map_fill(&game.map, TILE_SHALLOW);
    wet = drive(150);
    CHECK(wet > 0 && wet * 10 < dry * 7);                /* about 60% speed */
    CHECK(game.tanks[0].lives == 5);                     /* (and nothing worse) */
    field(BIOME_JUNGLE, MAP_WATER_BARRIER);
    game.tanks[0].mines = 3; game.tanks[0].steer = STEER_DIRECT;
    rows(39, 42, TILE_SHALLOW);
    {   /* no mines in the water */
        InputBits in[MAX_TANKS] = { IN_DOWN | IN_FIRE };
        int i, any = 0;
        for (i = 0; i < 10; i++) game_tick(&game, in);
        for (i = 0; i < MAX_MINES; i++) any |= game.mines[i].active;
        CHECK(!any && game.tanks[0].mines == 3);
        rows(39, 42, TILE_SAND);                         /* (and on dry ground it does drop one) */
        for (i = 0; i < 10; i++) game_tick(&game, in);
        CHECK(game.tanks[0].mines == 2);
    }
}

static void crust_wears(void)
{
    InputBits in[MAX_TANKS] = {0};
    int i, start;
    field(BIOME_VOLCANIC, MAP_WATER_BARRIER); map_fill(&game.map, TILE_SHALLOW);
    start = game.tanks[0].armor;
    for (i = 0; i < 20 * TICK_RATE; i++) game_tick(&game, in);
    CHECK(game.tanks[0].armor < start && game.tanks[0].armor >= start - 6);
    game.tanks[0].armor = 1;
    for (i = 0; i < 10 * TICK_RATE; i++) game_tick(&game, in);
    CHECK(game.tanks[0].armor == 1 && !game.tanks[0].respawn);   /* (never the last of it) */
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); map_fill(&game.map, TILE_SHALLOW);
    start = game.tanks[0].armor;
    for (i = 0; i < 20 * TICK_RATE; i++) game_tick(&game, in);
    CHECK(game.tanks[0].armor == start);                 /* (plain water: cool) */
}

static void deep_water(void)
{
    int got, lives;
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); rows(30, 36, TILE_WATER);
    got = drive(200);
    CHECK(got >= 2 && got <= 3 && game.tanks[0].lives == 5 && !game.tanks[0].respawn);   /* a wall, as ever */

    field(BIOME_JUNGLE, MAP_WATER_SINKS); rows(37, 38, TILE_SHALLOW); rows(30, 36, TILE_WATER);
    lives = game.tanks[0].lives;
    drive(300);
    CHECK(game.tanks[0].respawn && game.tanks[0].lives == lives - 1);
    CHECK(game.tanks[0].msg == MSG_SANK && game.tanks[0].lost == 1);
    {
        int i, splash = 0;
        for (i = 0; i < MAX_EFFECTS; i++) splash |= game.effects[i].active && game.effects[i].kind == EFF_SPLASH;
        CHECK(splash);
    }

    field(BIOME_JUNGLE, MAP_WATER_SINKS); rows(30, 36, TILE_WATER);   /* the computer's: never in */
    game.tanks[0].ai = AI_HARD; game.bot_commands = 1;   /* (its buttons from us: straight at the water) */
    got = drive(200);
    CHECK(got >= 2 && got <= 3 && !game.tanks[0].respawn && game.tanks[0].lost == 0);

    {   /* the original's rules: deep water stays a wall, whatever the map says */
        MatchSetup ms = setup(BIOME_JUNGLE);
        ms.legacy_rules = 1;
        CHECK(match_start(&game, &ms, NULL) == 0);
        CHECK(!game.enhanced_rules);
    }
}

static void flag_goes_home(void)
{
    Flag *f;
    field(BIOME_JUNGLE, MAP_WATER_SINKS); rows(30, 36, TILE_WATER);
    f = &game.flags[TEAM_ENEMY];
    f->state = FLAG_CARRIED; f->carrier = 0; game.tanks[0].has_flag = 1;
    drive(300);
    CHECK(game.tanks[0].respawn && !game.tanks[0].has_flag);
    CHECK(f->state == FLAG_GROUND && f->x == f->home_x && f->y == f->home_y);
}

static void checksum(void)
{
    uint32_t a, b;
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); a = game_checksum(&game);
    game.water_sinks = 1; b = game_checksum(&game);
    CHECK(a != b);
    {   /* an old recording on a map that said water=sinks: it sank tanks then, and still does */
        MatchSetup ms = setup(BIOME_JUNGLE);
        ms.legacy_water = 1;
        game_init(&game, 5, BIOME_JUNGLE);
        game.map.water = MAP_WATER_SINKS;
        CHECK(mapfile_save(&game.map, game.bases, BIOME_JUNGLE, "W", text, sizeof text) > 0);
        CHECK(match_start(&game, &ms, text) == 0 && game.water_sinks);
        ms.legacy_water = 0; ms.legacy_rules = 1;      /* (the original's rules: never) */
        CHECK(match_start(&game, &ms, NULL) == 0 && !game.water_sinks);
    }
    CHECK(net_rules() != 0);
}

static int has(const MapIssue *issues, int n, const char *want)
{
    int i;
    for (i = 0; i < n; i++) if (strstr(issues[i].text, want)) return 1;
    return 0;
}

static void validation(void)
{
    MapIssue issues[8];
    int n, i, x, y;
    game_init(&game, 6, BIOME_DESERT);
    for (y = 1; y < game.map.h - 1; y++) for (x = 1; x < game.map.w - 1; x++)   /* (no water at all, to start) */
        if (game.map.type[y][x] == TILE_WATER && !game.map.sid[y][x]) map_set(&game.map, x, y, TILE_SAND);
    CHECK(map_water_problems(&game.map, BIOME_DESERT, issues, 8) == 0);
    for (i = 0; i < game.map.num_st; i++)                /* deep water just outside a garage */
        if (game.map.st[i].type == ST_GARAGE && game.map.st[i].team == TEAM_PLAYER) {
            map_set(&game.map, game.map.st[i].x + 1, game.map.st[i].y + 5, TILE_WATER);
            break;
        }
    n = map_water_problems(&game.map, BIOME_DESERT, issues, 8);
    CHECK(n >= 1 && has(issues, n, "TEAM 1 GARAGE") && has(issues, n, "DEEP WATER NEAR") && issues[0].x > 0);
    CHECK(map_water_problems(&game.map, BIOME_CLASSIC, issues, 8) == 0);   /* (Classic: a wall, harmless) */
    map_set(&game.map, 30, 30, TILE_SHALLOW);
    n = map_water_problems(&game.map, BIOME_MOON, issues, 8);
    CHECK(has(issues, n, "DRY LAND"));
    map_set(&game.map, 31, 30, TILE_WRECK);
    n = map_water_problems(&game.map, BIOME_SWAMP, issues, 8);
    CHECK(!has(issues, n, "REBUILT"));
    game.map.bridges_fixed = 1;
    n = map_water_problems(&game.map, BIOME_SWAMP, issues, 8);
    CHECK(has(issues, n, "CAN'T BE REBUILT"));
    {   /* and Validate Map lists them */
        MapCheck check;
        map_check_playability(&game, &check, MAP_MODE_CLASSIC);
        for (i = 0, n = 0; i < check.count; i++) n += strstr(check.issues[i].text, "DEEP WATER NEAR") != NULL;
        CHECK(n >= 1);
    }
}

static void random_shores(void)
{
    WorldgenStyle style = WORLDGEN_STYLE_DEFAULT;
    static Map plain;
    int x, y, shallow = 0, lonely = 0, in_camp = 0, k;
    game_init(&game, 31, BIOME_JUNGLE);
    plain = game.map;
    style.shores = 1;
    worldgen_set_next_style(&style);
    game_init(&game, 31, BIOME_JUNGLE);
    for (y = 1; y < game.map.h - 1; y++) for (x = 1; x < game.map.w - 1; x++) {
        int dx, dy, wet = 0;
        if (game.map.type[y][x] != TILE_SHALLOW) continue;
        shallow++;
        for (dy = -2; dy <= 2; dy++) for (dx = -2; dx <= 2; dx++) wet |= map_get(&game.map, x + dx, y + dy) == TILE_WATER;
        lonely += !wet;
        for (k = 0; k < 2; k++)
            in_camp += x >= game.bases[k].x0 && x <= game.bases[k].x1 && y >= game.bases[k].y0 && y <= game.bases[k].y1;
        if (plain.type[y][x] != TILE_SAND) lonely++;     /* (only open sand turned to shore) */
    }
    CHECK(shallow > 20 && !lonely && !in_camp);
    style.shores = 0;                                    /* (without: the same map as ever) */
    worldgen_set_next_style(&style);
    game_init(&game, 31, BIOME_JUNGLE);
    CHECK(!memcmp(plain.type, game.map.type, sizeof plain.type));
    style.shores = 1;                                    /* (Classic: never) */
    worldgen_set_next_style(&style);
    game_init(&game, 31, BIOME_CLASSIC);
    for (y = 0, shallow = 0; y < game.map.h; y++) for (x = 0; x < game.map.w; x++) shallow += game.map.type[y][x] == TILE_SHALLOW;
    CHECK(shallow == 0);
}

static void bridges(void)
{
    int got, x, i;
    InputBits in[MAX_TANKS] = {0};
    /* across the river and back: a deck to drive on, on a map where the water is a wall */
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); rows(30, 36, TILE_WATER);
    for (i = 30; i <= 36; i++) map_set(&game.map, 40, i, TILE_BRIDGE);
    CHECK(map_bridge_axis(&game.map, 40, 33) == 2 && map_bridge_axis(&game.map, 41, 33) == 0);
    got = drive(250);
    CHECK(got >= 10 && !game.tanks[0].respawn);          /* (all the way over) */
    /* shots along it: nothing; across it: it breaks, back to deep water, and the tank on it goes in */
    field(BIOME_JUNGLE, MAP_WATER_BARRIER); rows(30, 36, TILE_WATER);
    for (i = 30; i <= 36; i++) map_set(&game.map, 40, i, TILE_BRIDGE);
    for (i = 0; i < 300; i++) { in[0] = IN_FIRE; game_tick(&game, in); }   /* (north, along the deck) */
    for (i = 30; i <= 36; i++) CHECK(game.map.type[i][40] == TILE_BRIDGE);
    game.tanks[1].x = game.tanks[1].prev_x = FX(40 * 16 + 8); game.tanks[1].y = game.tanks[1].prev_y = FX(33 * 16 - 2);   /* (half on the tile shot at, clear of the shots) */
    game.tanks[1].speed = 0;
    game.tanks[0].x = game.tanks[0].prev_x = FX(34 * 16 + 8); game.tanks[0].y = game.tanks[0].prev_y = FX(33 * 16 + 8);
    game.tanks[0].angle = game.tanks[0].prev_angle = 0x4000;   /* (east: straight across it) */
    game.map.type[33][34] = TILE_SAND; game.map.type[33][35] = TILE_SAND;  /* (somewhere to stand) */
    game.tanks[1].armor = 255;
    map_set(&game.map, 39, 33, TILE_WRECK);
    map_set(&game.map, 41, 33, TILE_WRECK);
    CHECK(map_bridge_axis(&game.map, 40, 33) == 2);
    for (i = 0; i < 600 && game.map.type[33][40] == TILE_BRIDGE; i++) { in[0] = IN_FIRE; game_tick(&game, in); }
    CHECK(game.map.type[33][40] == TILE_WRECK);
    CHECK(game.tanks[1].respawn && game.tanks[1].msg == MSG_SANK);   /* (barrier map or not) */
    CHECK(map_bridge_axis(&game.map, 40, 32) == 2 && map_bridge_axis(&game.map, 40, 34) == 2);
    map_set(&game.map, 39, 33, TILE_WATER);
    map_set(&game.map, 41, 33, TILE_WATER);
    CHECK(game.map.type[32][40] == TILE_BRIDGE && game.map.type[34][40] == TILE_BRIDGE);   /* (only the tile hit) */
    for (x = 0; x < MAX_SHOTS; x++) game.shots[x].active = 0;
    /* rebuilding it: wait at the gap, three seconds a tile; drive off and it stops */
    game.tanks[0].x = game.tanks[0].prev_x = FX(40 * 16 + 8); game.tanks[0].y = game.tanks[0].prev_y = FX(34 * 16 + 8);
    game.tanks[0].speed = 0; game.tanks[0].respawn = 0; game.tanks[0].armor = 50;
    game.tanks[0].angle = game.tanks[0].prev_angle = 0;
    map_set(&game.map, 40, 32, TILE_WRECK);              /* (two broken: one after the other) */
    in[0] = 0;
    for (i = 0; i < 3 * TICK_RATE - 1; i++) game_tick(&game, in);
    CHECK(game.map.type[33][40] == TILE_WRECK && game.tanks[0].msg == MSG_REPAIR && game.tanks[0].repair > 0);
    game_tick(&game, in);
    CHECK(game.map.type[33][40] == TILE_BRIDGE && game.tanks[0].msg == MSG_REPAIRED);
    CHECK(game.map.hp[33][40] == tile_info[TILE_BRIDGE].hp && game.map.type[32][40] == TILE_WRECK);
    drive(80);                                           /* onto the rebuilt tile (the wreck stops it), then wait there */
    CHECK((fx_to_int(game.tanks[0].y) >> TILE_SHIFT) == 33 && !game.tanks[0].respawn);
    game.tanks[0].speed = 0;
    for (i = 0; i < 3 * TICK_RATE + 5; i++) game_tick(&game, in);
    CHECK(game.map.type[32][40] == TILE_BRIDGE);
    /* where bridges stay broken: a broken one is open water, and no rebuilding */
    field(BIOME_JUNGLE, MAP_WATER_SINKS); rows(30, 36, TILE_WATER);
    game.map.bridges_fixed = 1;
    map_set(&game.map, 40, 37, TILE_ROAD); map_set(&game.map, 40, 36, TILE_WRECK);
    game.tanks[0].y = game.tanks[0].prev_y = FX(37 * 16 + 8);
    for (i = 0; i < 4 * TICK_RATE; i++) game_tick(&game, in);
    CHECK(game.map.type[36][40] == TILE_WRECK && !game.tanks[0].repair);
    /* in files, and where they can't be */
    map_fill(&game.map, TILE_SAND); map_set(&game.map, 5, 5, TILE_BRIDGE);
    map_normalize_surfaces(&game.map, BIOME_JUNGLE, 1);
    CHECK(game.map.type[5][5] == TILE_ROAD);             /* (the original's rules: a causeway) */
    CHECK(!map_surface_allowed(BIOME_MOON, 0, TILE_BRIDGE) && map_surface_allowed(BIOME_DESERT, 0, TILE_BRIDGE));
}

static void scripted_bridge_collapse(void)
{
    InputBits in[MAX_TANKS] = {0};
    for (int fixed = 0; fixed <= 1; fixed++) {
        field(BIOME_JUNGLE, MAP_WATER_BARRIER);
        map_set(&game.map, 40, 40, TILE_BRIDGE);
        game.map.bridges_fixed = (uint8_t)fixed;
        game.map.num_triggers = 1;
        game.map.triggers[0] = (MapTrigger){.cond = TRIG_TIME, .act = TRIGA_DESTROY, .ax = 40, .ay = 40};
        game_tick(&game, in);
        CHECK(game.trig_count[0] == 1);
        CHECK(map_get(&game.map, 40, 40) == (fixed ? TILE_WATER : TILE_WRECK));
        CHECK(game.tanks[0].respawn && game.tanks[0].msg == MSG_SANK);
    }
}

int main(void)
{
    bridges();
    scripted_bridge_collapse();
    validation();
    random_shores();
    file_round_trip();
    where_allowed();
    shallow_is_slow();
    crust_wears();
    deep_water();
    flag_goes_home();
    checksum();
    if (failures) { fprintf(stderr, "test_water: %d failures\n", failures); return 1; }
    printf("test_water: ok\n");
    return 0;
}
