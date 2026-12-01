/* SPDX-License-Identifier: MIT */
#ifndef OFP_MAP_PLAYTEST_H
#define OFP_MAP_PLAYTEST_H
#include "core/game.h"
#include "common/mapcheck.h"
#include <stdio.h>
typedef struct MapPlaytest MapPlaytest;
typedef struct {
    unsigned completed, total, wins[2], draws, deaths[2], early[2], stationary[2], captures[2];
    uint32_t objective_ticks[2];
    int cancelled, failed, mode, done;
    char error[96], sha256[65];
} MapPlaytestStats;
int map_playtest_mode(const Map *map, const char *snapshot);
MapPlaytest *map_playtest_begin(const char *snapshot, unsigned pairs, unsigned seconds);
/* Headless work on the caller's thread: no races with core AI/generator scratch state. */
int map_playtest_step(MapPlaytest *test, unsigned ticks);
void map_playtest_stats(const MapPlaytest *test, MapPlaytestStats *out);
void map_playtest_cancel(MapPlaytest *test);
void map_playtest_free(MapPlaytest *test);
int map_playtest_json(const MapPlaytest *test, FILE *out);
int map_playtest_html(const MapPlaytest *test, FILE *out);
enum { MAP_HEAT_OFF, MAP_HEAT_DEATHS, MAP_HEAT_EARLY, MAP_HEAT_STATIONARY, MAP_HEAT_COUNT };
unsigned map_playtest_heat(const MapPlaytest *test, int kind, int x, int y);
const Map *map_playtest_map(const MapPlaytest *test);
int map_playtest_matches(const MapPlaytest *test, const char *snapshot);
int map_playtest_comparable(const MapPlaytest *baseline, const MapPlaytest *candidate);
int map_playtest_compare_html(const MapPlaytest *baseline, const MapPlaytest *candidate, FILE *out);
/* The playtest's verdict in a line (a side favoured only when the wins are outside chance for this many
 * decided matches: a 95% margin), and the validation's route lengths compared (NULL check: none).
 * Each line at most 47 characters; routes may be empty. */
void map_balance_lines(const MapPlaytestStats *stats, const MapCheck *check, char verdict[48], char routes[48]);
/* What each side's routes (from validation) drive through: tiles where the other side's guns (and
 * independent ones) fire on a tank, the most guns on any one tile, fords, bridges (they can be shot
 * away) and tiles beside deep water. side 0: the camp's (team 1), 1: the fortress's. */
typedef struct { int tiles, fire, most, fords, bridges, brink; } MapRouteExposure;
int  map_route_exposure(const Map *map, const MapCheck *check, MapRouteExposure out[2]);   /* 0: no routes yet */
/* Two lines for the panels: guns on the routes, and with a verdict when one side has it much worse;
 * then the water on them. */
void map_exposure_lines(const MapRouteExposure ex[2], char fire[48], char water[48]);
#endif
