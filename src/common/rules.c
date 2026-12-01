/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "common/rules.h"
#include "core/match.h"
#include "core/game.h"

static Game g;                                       /* (static: big) */

static uint32_t play(const MatchSetup *ms, const char *map, int ticks)
{
    MatchSetup setup = *ms;
    InputBits in[MAX_TANKS] = {0};
    int t;
    setup.bot_commands = 1;           /* Fingerprint the shared simulation without running server AI. */
    if (match_start(&g, &setup, map) != 0) return 0xDEADu;
    for (t = 0; t < ticks; t++) {
        int k;
        for (k = 0; k < g.num_tanks; k++)             /* scripted commands for human and bot tanks */
            in[k] = (InputBits)(((uint32_t)t * 2654435761u >> (8 + k)) & (IN_UP | IN_LEFT | IN_FIRE));
        game_tick(&g, in);
    }
    return game_checksum(&g) ^ (uint32_t)g.tick << 20;
}

uint32_t net_rules(void)
{
    static uint32_t rules;
    static char map[MAPFILE_MAX + 64];
    MatchSetup ms;
    uint32_t h = 2166136261u;
    if (rules) return rules;
    /* together against the computer, a storm, pickups and the hill, a computer helper */
    memset(&ms, 0, sizeof ms);
    ms.seed = 1987; ms.biome = BIOME_WINTER; ms.camp_garages = 4; ms.players = 2; ms.ai_level = AI_HARD;
    ms.cls[0] = TANK_LIGHT; ms.cls[1] = TANK_HEAVY; ms.bot[1] = AI_NORMAL;
    ms.weather = WEATHER_STORM; ms.extras = EXTRA_PICKUPS | EXTRA_HILL; ms.time_limit = 600;
    h = (h ^ play(&ms, NULL, 600)) * 16777619u;
    /* versus: computer players on both sides, the adaptive enemy's numbers aside */
    memset(&ms, 0, sizeof ms);
    ms.seed = 2026; ms.biome = BIOME_DESERT; ms.camp_garages = 3; ms.players = 4; ms.versus = 1;
    for (int p = 0; p < 4; p++) { ms.cls[p] = (uint8_t)(p % 3); ms.team[p] = (uint8_t)(p & 1); ms.bot[p] = (uint8_t)(p < 2 ? AI_HARD : 0); }
    h = (h ^ play(&ms, NULL, 400)) * 16777619u;
    /* a map file, read and played (the map's own weather and extras) */
    game_init(&g, 4242, BIOME_SCIFI);
    {
        unsigned n = mapfile_save(&g.map, g.bases, BIOME_SCIFI, "Rules", map, sizeof map - 64);
        char *tiles = n ? strstr(map, "\ntiles\n") : NULL;
        if (tiles) {
            static const char add[] = "\nweather=storm\nextras=hill\ngates=facing";
            memmove(tiles + strlen(add), tiles, strlen(tiles) + 1);
            memcpy(tiles, add, strlen(add));
        }
    }
    memset(&ms, 0, sizeof ms);
    ms.seed = 99; ms.camp_garages = 4; ms.players = 1; ms.cls[0] = TANK_MEDIUM; ms.ai_level = AI_ADAPTIVE + 1;
    h = (h ^ play(&ms, map, 300)) * 16777619u;
    /* conquest, annihilation (every tank for itself) and team deathmatch: computer players two a side */
    {
        int mode;
        static const uint8_t modes[4] = { EXTRA_CONQUEST, EXTRA_ANNIHILATION, EXTRA_TDM, EXTRA_WARLORD };
        for (mode = 0; mode < 4; mode++) {
            int k;
            memset(&ms, 0, sizeof ms);
            ms.seed = 5150u + (uint32_t)mode; ms.biome = BIOME_JUNGLE; ms.camp_garages = 4; ms.players = 4; ms.versus = 1;
            ms.extras = modes[mode];
            for (k = 0; k < 4; k++) { ms.cls[k] = (uint8_t)(k % 3); ms.team[k] = (uint8_t)(k & 1); ms.bot[k] = AI_HARD; }
            h = (h ^ play(&ms, NULL, 500)) * 16777619u;
        }
    }
    /* A full arena with grouped teams also exercises the initial spawn assignment. */
    memset(&ms, 0, sizeof ms);
    ms.seed = 7919; ms.biome = BIOME_MOON; ms.camp_garages = 4;
    ms.players = MATCH_PLAYERS; ms.versus = 1; ms.extras = EXTRA_TDM;
    for (int p = 0; p < MATCH_PLAYERS; p++) {
        ms.cls[p] = TANK_MEDIUM;
        ms.team[p] = (uint8_t)(p >= MATCH_PLAYERS / 2);
    }
    h = (h ^ play(&ms, NULL, 100)) * 16777619u;
    /* the newer worlds' own rules: the swamp's mud, the moon's slide */
    {
        static const uint8_t worlds[3] = { BIOME_SWAMP, BIOME_MOON, BIOME_VOLCANIC };
        int w2, k;
        for (w2 = 0; w2 < 3; w2++) {
            memset(&ms, 0, sizeof ms);
            ms.seed = 777u + (uint32_t)w2; ms.biome = worlds[w2]; ms.camp_garages = 4; ms.players = 2; ms.versus = 1;
            ms.lives = w2 == 2 ? MATCH_UNLIMITED_LIVES : 3;
            for (k = 0; k < 2; k++) { ms.cls[k] = (uint8_t)k; ms.team[k] = (uint8_t)k; ms.bot[k] = AI_HARD; }
            h = (h ^ play(&ms, NULL, 600)) * 16777619u;
        }
    }
    {   /* a map's scripted events: zones, every condition, building, blasting, weather and the end */
        const Base *camp;
        const Structure *target = NULL;
        int i, bx = 0, by = 0;
        char add[640];
        char *tiles;
        unsigned n;
        game_init(&g, 4243, BIOME_DESERT);
        camp = &g.bases[TEAM_PLAYER];
        for (i = 0; i < g.map.num_st && !target; i++)   /* a building out in the country */
            if (g.map.st[i].hp && !(struct_info[g.map.st[i].type].flags & SF_INDESTRUCTIBLE) &&
                g.map.sid[g.map.st[i].y][g.map.st[i].x] == i + 1 && (g.map.st[i].x > camp->x1 + 4 || g.map.st[i].y < camp->y0 - 4))
                target = &g.map.st[i];
        for (i = 0; i < 400 && !bx; i++) {               /* open ground for a gun, below the camp's way out */
            int x = camp->spawn_tx + i % 20 - 10, y = camp->y0 - 6 - i / 20;
            if (x > 1 && y > 1 && x < g.map.w - 2 && y < g.map.h - 2 && g.map.type[y][x] == TILE_SAND && !g.map.sid[y][x]) { bx = x; by = y; }
        }
        n = mapfile_save(&g.map, g.bases, BIOME_DESERT, "Rules events", map, sizeof map - sizeof add);
        tiles = n ? strstr(map, "\ntiles\n") : NULL;
        if (tiles && target && bx) {                     /* (built by hand: no stdio, for the web's core) */
            const int v[11] = { camp->spawn_tx - 3, camp->spawn_ty - 3, target->x > 0 ? target->x - 1 : 0,
                                target->y > 0 ? target->y - 1 : 0, struct_info[target->type].w + 2,
                                struct_info[target->type].h + 2, bx, by, bx, by, 0 };
            static const char *const parts[] = {
                "\nzone=1 ", " ", " 8 8\nzone=2 ", " ", " ", " ",
                "\ntrigger=enter 1 camp -> message any Contact\ntrigger=time 2 -> build cannon fortress ", " ",
                "\ntrigger=after 2 1 -> destroy ", " ", "\ntrigger=time 4 -> destroy zone 2\ntrigger=destroyed ", " ",
                " -> weather storm\ntrigger=after 5 repeat -> message camp Storm\ntrigger=rescued any 1 -> message any Saved"
                "\ntrigger=kills fortress 1 -> win fortress\ntrigger=time 7 -> draw" };
            const int tv[2] = { target->x, target->y };
            int k = 0, p, value = 0;
            for (p = 0; p < (int)(sizeof parts / sizeof parts[0]); p++) {
                const char *q = parts[p];
                char digits[12];
                int nd = 0, num;
                while (*q && k < (int)sizeof add - 1) add[k++] = *q++;
                if (p == (int)(sizeof parts / sizeof parts[0]) - 1) break;
                num = value < 10 ? v[value] : 0;
                if (p == 10 || p == 11) num = tv[p - 10];   /* (the destroyed building's tile) */
                else value++;
                if (num < 0) num = 0;
                do digits[nd++] = (char)('0' + num % 10); while ((num /= 10) > 0 && nd < 11);
                while (nd && k < (int)sizeof add - 1) add[k++] = digits[--nd];
            }
            memmove(tiles + k, tiles, strlen(tiles) + 1);
            memcpy(tiles, add, (size_t)k);
        }
        memset(&ms, 0, sizeof ms);
        ms.seed = 4243; ms.biome = BIOME_DESERT; ms.camp_garages = 4; ms.players = 1; ms.cls[0] = TANK_MEDIUM; ms.ai_level = AI_HARD;
        h = (h ^ play(&ms, map, 400)) * 16777619u;
    }
    {   /* water: a lake outside the camp, a shallow shore round deep water that sinks tanks;
         * and on Volcanic the same shore is a hot crust round lava */
        static const uint8_t worlds[2] = { BIOME_JUNGLE, BIOME_VOLCANIC };
        int w2;
        for (w2 = 0; w2 < 2; w2++) {
            const Base *camp;
            char *tiles;
            unsigned n;
            int x, y;
            game_init(&g, 4244u + (uint32_t)w2, (Biome)worlds[w2]);
            camp = &g.bases[TEAM_PLAYER];
            for (y = camp->y0 - 16; y <= camp->y0 - 3; y++)
                for (x = camp->spawn_tx - 9; x <= camp->spawn_tx + 9; x++) {
                    int dx = x - camp->spawn_tx, dy = y - (camp->y0 - 10), d = dx * dx + dy * dy * 2;
                    if (x < 2 || y < 2 || x >= g.map.w - 2 || y >= g.map.h - 2 || g.map.sid[y][x] || d > 72) continue;
                    map_set(&g.map, x, y, d > 24 ? TILE_SHALLOW : dx == 0 || dx == 1 ? TILE_BRIDGE : TILE_WATER);   /* (a bridge across) */
                }
            n = mapfile_save(&g.map, g.bases, (Biome)worlds[w2], "Rules water", map, sizeof map - 64);
            tiles = n ? strstr(map, "\ntiles\n") : NULL;
            if (tiles) {
                static const char add[] = "\nwater=sinks";
                memmove(tiles + strlen(add), tiles, strlen(tiles) + 1);
                memcpy(tiles, add, strlen(add));
            }
            memset(&ms, 0, sizeof ms);
            ms.seed = 4244u + (uint32_t)w2; ms.biome = worlds[w2]; ms.camp_garages = 4; ms.players = 2;
            ms.cls[0] = TANK_LIGHT; ms.cls[1] = TANK_HEAVY; ms.bot[1] = AI_HARD; ms.ai_level = AI_NORMAL;
            h = (h ^ play(&ms, map, 500)) * 16777619u;
        }
    }
    /* Scripted bot orders and authored structure loading change lockstep rules. */
    h = (h ^ 0x4d495331u) * 16777619u;
    rules = h ? h : 1;
    return rules;
}
