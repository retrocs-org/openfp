/* SPDX-License-Identifier: MIT */
#ifndef OFP_MAPCHECK_H
#define OFP_MAPCHECK_H

#include "core/game.h"

enum { MAP_CHECK_MAX = 20, MAP_CHECK_ROWS = 6 };
typedef struct {
    char text[40];
    int16_t x, y;                      /* negative if this issue has no position */
} MapIssue;

typedef struct {
    char kind[16];
    int16_t x, y;
    int distance, breach, source;
    int16_t from_x, from_y;
} MapRouteMetric;
enum { MAP_ROUTE_METRICS = 96 };
typedef struct {
    MapRouteMetric metrics[2][MAP_ROUTE_METRICS];
    int metric_count[2];
    MapIssue issues[MAP_CHECK_MAX];    /* errors first */
    int count, errors;
    uint8_t route[MAP_H][MAP_W];       /* team bits 0–1, breach-required route bits 2–3 */
} MapCheck;

typedef struct MapCheckJob MapCheckJob;
MapCheckJob *map_check_begin(const Game *g, MapCheck *out, int legacy_mode);
int map_check_step(MapCheckJob *job, unsigned work_budget); /* 1 complete; bounds BFS/route work */
unsigned map_check_visited(const MapCheckJob *job);
void map_check_cancel(MapCheckJob *job);
void map_check_playability(const Game *g, MapCheck *check, int legacy_mode);
int map_issue_has_location(const Map *map, const MapIssue *issue);
/* A scripted event (Map.triggers[index]) that can't work as written: 1 and a line (at most 39 characters,
 * starting "TRIGGER N:"), and where (x, y; -1 when nowhere). Validation lists these as warnings. */
int map_trigger_problem(const Map *map, int biome, int index, char text[40], int *x, int *y);
/* Water that won't do what it seems to: shallow water or bridges this world turns to land, deep water
 * (it sinks tanks) close to a garage exit, a flag base or an arena spawn, broken bridges on a map where
 * they can't be rebuilt. Up to max. */
int map_water_problems(const Map *map, int biome, MapIssue *issues, int max);

typedef struct {
    MapRouteMetric route;
    uint8_t team, breach_only;
} BridgeRouteLoss;

typedef struct {
    uint8_t deck[MAP_H][MAP_W];
    int tiles, count, repairable;
    uint8_t repair_reached[2];
    BridgeRouteLoss losses[2 * MAP_ROUTE_METRICS];
} MapBridgeReport;

typedef struct MapBridgeJob MapBridgeJob;
/* Checks both route networks incrementally. The source battlefield is only read. */
MapBridgeJob *map_bridge_check_begin(const Game *g, int x, int y, int legacy_mode, MapBridgeReport *report);
int map_bridge_check_step(MapBridgeJob *job, unsigned budget);
void map_bridge_check_cancel(MapBridgeJob *job);

typedef struct {
    uint8_t tiles[MAP_H][MAP_W];    /* 1: open, 2: breach only */
    int x, y, team, open, breach;
} MapReachability;

typedef struct MapReachJob MapReachJob;
MapReachJob *map_reach_begin(const Map *map, int x, int y, MapReachability *out);
int map_reach_step(MapReachJob *job, unsigned budget);
void map_reach_cancel(MapReachJob *job);

typedef struct {
    int lost, unavailable;
    uint64_t responsible_gaps;
    MapRouteMetric first_lost;
    int first_team;
} MapCrossingWarning;
typedef struct MapCrossingJob MapCrossingJob;
MapCrossingJob *map_crossing_check_begin(const Game *game, int mode,
                      const uint8_t plan[MAP_H][MAP_W], const uint8_t group[MAP_H][MAP_W],
                      uint64_t gaps, TileType replacement, MapCrossingWarning *warning);
int map_crossing_check_step(MapCrossingJob *job, unsigned budget);
void map_crossing_check_cancel(MapCrossingJob *job);

#endif
