/* SPDX-License-Identifier: MIT
 * A map's scripted events (zone= and trigger= lines): read and written back, malformed lines left out,
 * every condition and action in a real match, "repeat" and "after", a build that waits for room, and
 * the same events on every run (they are part of the lockstep game). */
#include "core/match.h"
#include "core/game.h"
#include "common/mapcheck.h"
#include "common/map_edit.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Game g, g2;
static char base_text[MAPFILE_MAX], text[MAPFILE_MAX + 4096], again[MAPFILE_MAX + 4096];

/* the desert map, with these lines added before its tiles */
static const char *with_lines(const char *lines)
{
    const char *tiles = strstr(base_text, "\ntiles\n");
    size_t head = (size_t)(tiles - base_text);
    assert(tiles && head + strlen(lines) + strlen(tiles) + 2 < sizeof text);
    memcpy(text, base_text, head);
    text[head] = '\n';
    strcpy(text + head + 1, lines);
    strcat(text, tiles);
    return text;
}

static void start(const char *map, int players)
{
    MatchSetup ms;
    memset(&ms, 0, sizeof ms);
    ms.seed = 99; ms.biome = BIOME_DESERT; ms.camp_garages = 4; ms.players = (uint8_t)players; ms.versus = players > 1;
    ms.cls[0] = TANK_MEDIUM;
    if (players > 1) { ms.cls[1] = TANK_MEDIUM; ms.team[1] = TEAM_ENEMY; }
    assert(match_start(&g, &ms, map) == 0);
}

static void run(int ticks)
{
    InputBits in[MAX_TANKS] = {0};
    for (int k = 0; k < ticks; k++) game_tick(&g, in);
}

static void park(int tank, int tx, int ty)
{
    g.tanks[tank].x = g.tanks[tank].prev_x = FX(tx * TILE_SIZE + TILE_SIZE / 2);
    g.tanks[tank].y = g.tanks[tank].prev_y = FX(ty * TILE_SIZE + TILE_SIZE / 2);
    g.tanks[tank].speed = 0;
}

/* open sand away from both bases, w x h tiles at least, with a margin */
static void open_ground(int w, int h, int *ox, int *oy)
{
    for (int y = 20; y < g.map.h - 20; y++)
        for (int x = 20; x < g.map.w - 20; x++) {
            int ok = 1;
            for (int yy = y - 2; ok && yy < y + h + 2; yy++)
                for (int xx = x - 2; ok && xx < x + w + 2; xx++)
                    ok = g.map.type[yy][xx] == TILE_SAND && !g.map.sid[yy][xx];
            for (int k = 0; k < 2 && ok; k++)
                ok = x + w + 6 < g.bases[k].x0 || x > g.bases[k].x1 + 6 || y + h + 6 < g.bases[k].y0 || y > g.bases[k].y1 + 8;
            if (ok) { *ox = x; *oy = y; return; }
        }
    assert(!"no open ground");
}

static void file_test(void)
{
    static Map m;
    Base b[2];
    Biome biome;
    char name[64];
    const char *lines =
        "zone=3 40 50 10 8\nzone=16 1 1 2 2\nzone=0 5 5 2 2\nzone=4 190 1 5 5\n"
        "trigger=time 120 -> message camp Reinforcements are coming\n"
        "trigger=enter 3 fortress repeat -> destroy 44 52\n"
        "trigger=destroyed 60 20 -> win camp\n"
        "trigger=rescued any 5 -> build cannon fortress 70 71\n"
        "trigger=kills camp 3 -> weather storm\n"
        "trigger=after 1 30 -> destroy zone 3\n"
        "trigger=after 2 -> draw\n"
        "trigger=enter 99 camp -> message any bad zone\n"
        "trigger=time 5 message any no arrow\n"
        "trigger=time 5 -> build garage camp 3 3\n"
        "trigger=time 5 -> win any\n"
        "trigger=time 5 -> message any \n"
        "trigger=time -3 -> draw\n";
    with_lines(lines);
    assert(!mapfile_load(&m, b, &biome, name, sizeof name, text, 1));
    assert(m.zones[2].used && m.zones[2].x == 40 && m.zones[2].y == 50 && m.zones[2].w == 10 && m.zones[2].h == 8);
    assert(m.zones[15].used && !m.zones[0].used && !m.zones[3].used);   /* zone 0 and one past the edge: left out */
    assert(m.num_triggers == 7);                                       /* the six malformed ones: left out */
    assert(m.triggers[0].cond == TRIG_TIME && m.triggers[0].cval == 120 && m.triggers[0].act == TRIGA_MESSAGE &&
           m.triggers[0].act_side == TRIG_SIDE_CAMP && !strcmp(m.triggers[0].text, "Reinforcements are coming"));
    assert(m.triggers[1].cond == TRIG_ENTER && m.triggers[1].cval == 3 && m.triggers[1].cond_side == TRIG_SIDE_FORTRESS &&
           m.triggers[1].repeat && m.triggers[1].act == TRIGA_DESTROY && m.triggers[1].ax == 44 && m.triggers[1].ay == 52);
    assert(m.triggers[2].cond == TRIG_DESTROYED && m.triggers[2].cx == 60 && m.triggers[2].act == TRIGA_WIN &&
           m.triggers[2].act_side == TRIG_SIDE_CAMP);
    assert(m.triggers[3].cond == TRIG_RESCUED && m.triggers[3].cond_side == TRIG_SIDE_ANY && m.triggers[3].cval == 5 &&
           m.triggers[3].act == TRIGA_BUILD && m.triggers[3].aval == ST_T_CANNON && m.triggers[3].act_side == TRIG_SIDE_FORTRESS);
    assert(m.triggers[4].cond == TRIG_KILLS && m.triggers[4].act == TRIGA_WEATHER && m.triggers[4].aval == WEATHER_STORM);
    assert(m.triggers[5].cond == TRIG_AFTER && m.triggers[5].cval == 1 && m.triggers[5].cdelay == 30 &&
           m.triggers[5].act == TRIGA_DESTROY_ZONE && m.triggers[5].aval == 3);
    assert(m.triggers[6].cond == TRIG_AFTER && m.triggers[6].cdelay == 0 && m.triggers[6].act == TRIGA_DRAW);
    /* written back and read again: the same file */
    assert(mapfile_save(&m, b, biome, name, again, sizeof again));
    assert(strstr(again, "\nzone=3 40 50 10 8\n") && strstr(again, "\ntrigger=enter 3 fortress repeat -> destroy 44 52\n") &&
           strstr(again, "\ntrigger=after 1 30 -> destroy zone 3\n") && strstr(again, "\ntrigger=kills camp 3 -> weather thunderstorm\n") == NULL);
    {
        static Map m2;
        static char third[MAPFILE_MAX + 4096];
        assert(!mapfile_load(&m2, b, &biome, name, sizeof name, again, 1));
        assert(mapfile_save(&m2, b, biome, name, third, sizeof third) && !strcmp(again, third));
        assert(m2.num_triggers == 7 && !memcmp(m.triggers, m2.triggers, sizeof m.triggers) && !memcmp(m.zones, m2.zones, sizeof m.zones));
    }
    /* a map without them saves without them */
    assert(!mapfile_load(&m, b, &biome, name, sizeof name, base_text, 1) && !m.num_triggers);
    assert(mapfile_save(&m, b, biome, name, again, sizeof again) && !strstr(again, "trigger=") && !strstr(again, "zone="));
    puts("triggers: zone and trigger lines read, malformed ones left out, written back the same");
}

static void events_test(void)
{
    char lines[2048];
    int x, y, cx, cy, i, built;
    /* a message for the camp only, for about four seconds; a zone at the camp's garage entered at once */
    start(base_text, 1);
    cx = g.bases[TEAM_PLAYER].spawn_tx; cy = g.bases[TEAM_PLAYER].spawn_ty;
    snprintf(lines, sizeof lines, "zone=1 %d %d 6 6\ntrigger=time 1 -> message camp Hello camp\n"
             "trigger=enter 1 camp -> message fortress Seen", cx - 3, cy - 3);
    start(with_lines(lines), 1);
    run(2);
    assert(g.trig_count[1] == 1 && game_trigger_message(&g, TEAM_ENEMY) && !strcmp(game_trigger_message(&g, TEAM_ENEMY), "Seen"));
    assert(!game_trigger_message(&g, TEAM_PLAYER));
    run(TICK_RATE);
    assert(g.trig_count[0] == 1 && !strcmp(game_trigger_message(&g, TEAM_PLAYER), "Hello camp") && !game_trigger_message(&g, TEAM_ENEMY));
    run(TRIGGER_MESSAGE_TICKS + 1);
    assert(!game_trigger_message(&g, TEAM_PLAYER) && g.trig_count[0] == 1 && g.trig_count[1] == 1);   /* once each */

    /* build: waits while a tank is in the way; destroy; "destroyed" then wins it */
    open_ground(4, 4, &x, &y);
    snprintf(lines, sizeof lines, "trigger=time 1 -> build bunker fortress %d %d\n"
             "trigger=after 1 2 -> destroy %d %d\ntrigger=destroyed %d %d -> win camp", x, y, x + 1, y + 1, x, y);
    start(with_lines(lines), 1);
    park(0, x + 1, y + 1);
    run(TICK_RATE + 5);
    assert(g.trig_count[0] == 0 && g.map.sid[y][x] == 0);          /* the tank's in the way: not yet */
    park(0, x + 10, y);
    run(1);
    assert(g.trig_count[0] == 1 && g.map.sid[y][x]);
    built = g.map.sid[y][x] - 1;
    assert(g.map.st[built].type == ST_BUNKER && g.map.st[built].team == TEAM_ENEMY && g.map.st[built].hp);
    run(2 * TICK_RATE + 2);
    assert(g.trig_count[1] == 1 && g.map.st[built].hp == 0 && g.map.type[y][x] == TILE_RUINS);
    assert(g.winner < 0);                                            /* "destroyed": its target was looked up at the start, before it was built */
    /* "destroyed" on a building that stood there from the start */
    start(base_text, 1);
    for (i = 0; i < g.map.num_st; i++) {
        const Structure *st = &g.map.st[i];
        int outside = 1;
        for (int k = 0; k < 2; k++)
            if (st->x >= g.bases[k].x0 - 2 && st->x <= g.bases[k].x1 + 2 && st->y >= g.bases[k].y0 - 2 && st->y <= g.bases[k].y1 + 6) outside = 0;
        if (st->hp && !(struct_info[st->type].flags & SF_INDESTRUCTIBLE) && g.map.sid[st->y][st->x] == i + 1 && outside) break;
    }
    assert(i < g.map.num_st);
    snprintf(lines, sizeof lines, "trigger=time 1 -> destroy %d %d\ntrigger=destroyed %d %d -> win fortress",
             g.map.st[i].x, g.map.st[i].y, g.map.st[i].x, g.map.st[i].y);
    start(with_lines(lines), 1);
    run(TICK_RATE + 2);
    assert(g.winner == TEAM_ENEMY && g.trig_ended && g.map.st[i].hp == 0);
    run(TICK_RATE);                                                    /* the match is over: nothing more fires */
    assert(g.trig_count[0] == 1 && g.trig_count[1] == 1);

    /* destroy zone: every wall, tree and building in it, never the border; weather; a draw after a delay */
    start(base_text, 1);
    open_ground(6, 6, &x, &y);
    snprintf(lines, sizeof lines, "zone=2 %d %d 6 6\nzone=3 0 0 3 3\ntrigger=time 1 -> destroy zone 2\n"
             "trigger=time 1 -> destroy zone 3\ntrigger=time 1 -> weather sandstorm\ntrigger=after 3 2 -> draw", x, y);
    start(with_lines(lines), 1);
    for (int yy = y; yy < y + 6; yy++) for (int xx = x; xx < x + 6; xx++) map_set(&g.map, xx, yy, (xx + yy) & 1 ? TILE_WALL : TILE_TREE);
    map_place_structure(&g.map, ST_T_MG, x + 2, y + 2, TEAM_ENEMY);
    run(TICK_RATE + 1);
    for (int yy = y; yy < y + 6; yy++)
        for (int xx = x; xx < x + 6; xx++) assert(g.map.type[yy][xx] != TILE_WALL && g.map.type[yy][xx] != TILE_TREE && !g.map.st[g.map.num_st - 1].hp);
    assert(g.map.type[0][0] == TILE_ROCK && g.map.type[0][2] == TILE_ROCK && g.map.type[2][0] == TILE_ROCK);   /* the border stays */
    assert(g.weather == WEATHER_SANDSTORM && !g.time_up);
    run(2 * TICK_RATE + 1);
    assert(g.time_up && g.winner < 0 && g.trig_ended);

    /* repeat: each new entry fires again; rescued and kills count the side's tanks */
    start(base_text, 2);
    open_ground(3, 3, &x, &y);
    snprintf(lines, sizeof lines, "zone=5 %d %d 3 3\ntrigger=enter 5 any repeat -> message any In\n"
             "trigger=rescued camp 3 -> message any Three\ntrigger=kills fortress 2 -> win fortress", x, y);
    start(with_lines(lines), 2);
    for (int k = 0; k < 3; k++) {
        park(0, x + 1, y + 1); run(2);
        park(0, x + 8, y + 1); run(2);
    }
    assert(g.trig_count[0] == 3);
    g.tanks[0].saved = 2; run(2); assert(!g.trig_count[1]);
    g.tanks[0].saved = 3; run(2); assert(g.trig_count[1] == 1);
    g.tanks[0].tank_kills = 5; run(2); assert(g.winner < 0);         /* the camp's kills don't count for the fortress */
    g.tanks[1].tank_kills = 2; run(2); assert(g.winner == TEAM_ENEMY);
    {   /* the Classic world keeps clear weather */
        static char classic[MAPFILE_MAX + 128];
        static Game cg;
        const char *tiles;
        size_t head;
        MatchSetup ms;
        InputBits in[MAX_TANKS] = {0};
        game_init(&cg, 5, BIOME_CLASSIC);
        assert(mapfile_save(&cg.map, cg.bases, BIOME_CLASSIC, "Classic", classic, sizeof classic - 64));
        tiles = strstr(classic, "\ntiles\n");
        head = (size_t)(tiles - classic);
        memmove(classic + head + 33, classic + head, strlen(classic + head) + 1);
        memcpy(classic + head, "\ntrigger=time 1 -> weather storm", 33);
        memset(&ms, 0, sizeof ms);
        ms.seed = 5; ms.camp_garages = 4; ms.players = 1; ms.cls[0] = TANK_MEDIUM;
        assert(match_start(&cg, &ms, classic) == 0 && cg.map.num_triggers == 1);
        for (int k = 0; k < TICK_RATE + 2; k++) game_tick(&cg, in);
        assert(cg.trig_count[0] == 1 && cg.weather == WEATHER_CLEAR);
    }
    puts("triggers: messages by side, enter, build waiting for room, destroy, destroyed, zones, weather, delays, repeat, rescued, kills, win and draw ok");
}

static void lockstep_test(void)
{
    char lines[1024];
    MatchSetup ms;
    InputBits in[MAX_TANKS];
    int x, y;
    uint32_t a = 0, b = 0;
    start(base_text, 1);
    open_ground(4, 4, &x, &y);
    snprintf(lines, sizeof lines, "zone=1 %d %d 30 30\ntrigger=enter 1 any repeat -> message any Contact\n"
             "trigger=time 3 -> build heavy fortress %d %d\ntrigger=time 9 -> destroy zone 1\n"
             "trigger=time 12 -> weather storm\ntrigger=after 4 5 -> build mortar any %d %d", x - 10, y - 10, x, y, x, y);
    with_lines(lines);
    memset(&ms, 0, sizeof ms);
    ms.seed = 7; ms.biome = BIOME_DESERT; ms.camp_garages = 4; ms.players = 4; ms.versus = 1;
    for (int p = 0; p < 4; p++) { ms.cls[p] = (uint8_t)(p % 3); ms.team[p] = (uint8_t)(p & 1); ms.bot[p] = AI_HARD; }
    assert(match_start(&g, &ms, text) == 0 && match_start(&g2, &ms, text) == 0);
    for (int t = 0; t < 30 * TICK_RATE; t++) {
        memset(in, 0, sizeof in);
        game_tick(&g, in);
        game_tick(&g2, in);
        if (t % 50 == 0) { a = game_checksum(&g); b = game_checksum(&g2); assert(a == b); }
    }
    assert(g.trig_count[1] <= 1 && g.trig_count[2] == 1 && g.trig_count[3] == 1);
    puts("triggers: the same events and checksums on every run (lockstep)");
}

static void validation_test(void)
{
    static MapCheck check;
    char problem[40], lines[1024];
    int x, y, tx, ty, building = -1, i;
    start(base_text, 1);
    open_ground(4, 4, &x, &y);
    for (i = 0; i < g.map.num_st && building < 0; i++)
        if (g.map.st[i].hp && !(struct_info[g.map.st[i].type].flags & SF_INDESTRUCTIBLE) && g.map.sid[g.map.st[i].y][g.map.st[i].x] == i + 1) building = i;
    assert(building >= 0);
    snprintf(lines, sizeof lines,
             "zone=1 %d %d 4 4\n"
             "trigger=enter 1 any -> message any Fine\n"           /* 1: fine */
             "trigger=enter 2 any -> message any No zone\n"        /* 2: zone 2 not set */
             "trigger=after 3 -> draw\n"                           /* 3: waits for itself */
             "trigger=destroyed %d %d -> draw\n"                   /* 4: open ground: nothing to fall */
             "trigger=time 1 -> destroy %d %d\n"                   /* 5: open sand: nothing to destroy */
             "trigger=time 1 -> build heavy camp %d %d\n"          /* 6: on a building: blocked */
             "trigger=time 1 -> weather snow\n"                    /* 7: no snow in the desert */
             "trigger=destroyed %d %d -> destroy zone 1\n"         /* 8: fine */
             "trigger=time 1 -> build mortar any %d %d\n",         /* 9: fine */
             x, y, x, y, x, y, g.map.st[building].x, g.map.st[building].y, g.map.st[building].x, g.map.st[building].y, x, y);
    start(with_lines(lines), 1);
    static const char *const want[10] = {NULL, "ZONE ISN'T SET", "NO OTHER TRIGGER", "NO BUILDING THAT CAN FALL",
                                         "NOTHING THERE TO DESTROY", "BUILD SPOT IS BLOCKED", "WEATHER NOT IN THIS WORLD", NULL, NULL};
    for (i = 0; i < 9; i++) {
        int bad = map_trigger_problem(&g.map, g.biome, i, problem, &tx, &ty);
        assert(bad == (want[i] != NULL) && (!bad || (strstr(problem, want[i]) && !strncmp(problem, "TRIGGER ", 8))));
    }
    map_check_playability(&g, &check, MAP_MODE_CLASSIC);  /* validation lists them: warnings, never errors */
    {
        int found = 0;
        for (i = check.errors; i < check.count; i++) found += !strncmp(check.issues[i].text, "TRIGGER ", 8);
        for (i = 0; i < check.errors; i++) assert(strncmp(check.issues[i].text, "TRIGGER ", 8));
        assert(found == 6);
    }
    /* a smaller map cuts its zones; one wholly outside goes (and its triggers are flagged) */
    {
        char error[64];
        MapResizeInfo info;
        assert(!map_edit_template(&g, MAP_MODE_TDM, 4, SIZE_LARGE, error));
        g.map.zones[0] = (MapZone){1, 50, 50, 30, 30};
        g.map.zones[1] = (MapZone){1, 100, 100, 5, 5};
        g.map.num_triggers = 1;
        memset(&g.map.triggers[0], 0, sizeof g.map.triggers[0]);
        g.map.triggers[0].cond = TRIG_ENTER; g.map.triggers[0].cval = 2; g.map.triggers[0].act = TRIGA_DRAW;
        assert(!map_edit_resize(&g, SIZE_MEDIUM, 1, &info, error));
        assert(g.map.zones[0].used && g.map.zones[0].x + g.map.zones[0].w <= g.map.w - 1 && !g.map.zones[1].used);
        assert(map_trigger_problem(&g.map, g.biome, 0, problem, &tx, &ty));
    }
    puts("triggers: validation warnings (zones, after, nothing to fall or destroy, blocked builds, world weather), resize");
}

static void mission_orders(void)
{
    start(with_lines("zone=1 50 50 3 3\nzone=2 60 60 3 3\n"
                     "trigger=time 0 -> attack camp 1\n"
                     "trigger=time 1 -> defend camp 1\n"
                     "trigger=time 2 -> patrol camp 1 2"), 2);
    assert(g.map.num_triggers == 3);
    assert(mapfile_save(&g.map, g.bases, BIOME_DESERT, "Orders", again, sizeof again));
    assert(strstr(again, "attack camp 1") && strstr(again, "defend camp 1") && strstr(again, "patrol camp 1 2"));
    run(1);
    assert(g.mission_order[0] == 1 && g.mission_order[1] == 0);
    for (int y = 45; y <= 65; y++)
        for (int x = 45; x <= 65; x++) map_set(&g.map, x, y, TILE_SAND);
    park(0, 47, 50);
    park(1, 80, 80);
    g.tanks[0].ai = AI_NORMAL;
    ai_think(&g, 0);
    assert(g.ai[0].goal_tx == 51 && g.ai[0].goal_ty == 51);
    park(0, 51, 51);
    ai_think(&g, 0);
    assert(g.ai[0].mission_leg);
    g.tanks[0].ai = 0;
    run(TICK_RATE);
    assert(g.mission_order[0] == 2 && !g.ai[0].mission_leg);
    g.tanks[0].ai = AI_NORMAL;
    assert(!(ai_think(&g, 0) & (IN_UP | IN_DOWN)));
    g.tanks[0].ai = 0;
    run(TICK_RATE);
    assert(g.mission_order[0] == 3);
    g.tanks[0].ai = AI_NORMAL;
    ai_think(&g, 0);
    assert(g.ai[0].mission_leg == 1 && g.ai[0].goal_tx == 61 && g.ai[0].goal_ty == 61);
    park(0, 61, 61);
    ai_think(&g, 0);
    assert(!g.ai[0].mission_leg && g.ai[0].goal_tx == 51 && g.ai[0].goal_ty == 51);
}

int main(void)
{
    game_init(&g, 4243, BIOME_DESERT);
    assert(mapfile_save(&g.map, g.bases, BIOME_DESERT, "Triggers", base_text, sizeof base_text));
    file_test();
    events_test();
    lockstep_test();
    validation_test();
    mission_orders();
    puts("triggers: ok");
    return 0;
}
