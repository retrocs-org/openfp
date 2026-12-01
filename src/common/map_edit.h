/* SPDX-License-Identifier: MIT */
#ifndef OFP_MAP_EDIT_H
#define OFP_MAP_EDIT_H
#include "core/game.h"
#include <stddef.h>
#define MAP_HISTORY_MAX 32
#define MAP_CLIP_MAX 64
#define MAP_CLIP_STRUCTS 256
typedef struct {
    Map map;
    Base bases[2];
    int biome, modes;
    char name[64];
} MapEditState;
typedef struct MapPatch MapPatch;
typedef struct {
    MapEditState *before, *scratch;
    MapPatch *undo[MAP_HISTORY_MAX], *redo[MAP_HISTORY_MAX];
    unsigned un, rn;
    size_t bytes, budget;
    unsigned current, saved, next;
    int active;
} MapHistory;
int map_history_init(MapHistory *h, size_t budget);
void map_history_free(MapHistory *h);
int map_history_begin(MapHistory *h, const Game *g, const char *name, int modes);
int map_history_commit(MapHistory *h, const Game *g, const char *name, int modes);
int map_history_move(MapHistory *h, Game *g, char name[64], int *modes, int redo);
void map_history_saved(MapHistory *h);
int map_history_dirty(const MapHistory *h);
typedef struct {
    uint8_t type, x, y, team;
} MapClipStructure;
typedef struct {
    int w, h, n, terrain_only, layers;
    uint8_t zone_ids[MAP_ZONES];
    uint8_t tiles[MAP_CLIP_MAX][MAP_CLIP_MAX];
    MapClipStructure st[MAP_CLIP_STRUCTS];
    /* Scripted events inside the copy: the zones wholly in it and the triggers that only act on places
     * in it (and those set off by them), the clip's own coordinates; zone ids and "after" numbers are the
     * clip's own (1..). Copied always; pasted only when with_scripts (a prefab from the library), so that
     * copying and moving within a map never duplicates a trigger. */
    int with_scripts, nzones, ntrig;
    MapZone zones[MAP_ZONES];
    MapTrigger trig[MAP_TRIGGERS];
} MapClip;
int map_clip_copy(MapClip *clip, const Map *m, int x0, int y0, int x1, int y1, char error[64]);
/* quarter turns clockwise, or horizontal/vertical flip. Buildings keep canonical facing. */
int map_clip_transform(MapClip *clip, int turns, int horizontal, int vertical, char error[64]);
int map_clip_scripts_valid(const MapClip *clip);   /* (zones and triggers in range: a prefab read from a file) */
/* Preview and commit use exactly the same transaction; commit=0 never changes m. */
int map_clip_paste(Map *m, const Base bases[2], const MapClip *clip, int x, int y, int commit, int biome,
                   char error[64]);
enum {
    MAP_SYMMETRY_OFF,
    MAP_SYMMETRY_HORIZONTAL,
    MAP_SYMMETRY_VERTICAL,
    MAP_SYMMETRY_ROTATE,
    MAP_SYMMETRY_COUNT
};
/* A terrain/structure stroke and its reflected partner commit together. */
int map_edit_stamp(Map *m, const Base bases[2], int x, int y, int size, int tile, int structure, int symmetry,
                   char error[64]);
int map_edit_template(Game *g, int mode, int players, int size, char error[64]);
typedef struct {
    int x0, y0, x1, y1;
} MapSelection;
enum { MAP_SELECTION_DELETE, MAP_SELECTION_REPLACE, MAP_SELECTION_MOVE, MAP_SELECTION_DUPLICATE };
/* Movement deletes the source and pastes the destination in the same transaction. */
int map_selection_edit(Map *map, const Base bases[2], MapSelection rect, int action, int x, int y, int from,
                       int to, int biome, int commit, char error[64]);
/* Terrain-only clips leave holes for buildings, starts and generated camps. */
int map_clip_copy_terrain(MapClip *clip, const Map *map, const Base bases[2], MapSelection rect,
                          char error[64]);
/* -1 when the source has a hole or the destination must stay as it is. */
int map_clip_terrain_tile(const Map *map, const Base bases[2], const MapClip *clip,
                          int dx, int dy, int x, int y);
int map_terrain_selection_edit(Map *map, const Base bases[2], MapSelection rect, int action,
                               int x, int y, int from, int to, int biome, int commit, char error[64]);
/* Restores only ground and whole non-base structures. Positive on changes, -1 if unsafe. */
int map_restore_area(Map *map, const Base bases[2], const Map *version, MapSelection rect,
                     int biome, int commit, char error[64]);
enum { MAP_LAYER_GROUND = 1, MAP_LAYER_BUILDINGS = 2, MAP_LAYER_ZONES = 4, MAP_LAYER_ALL = 7 };
int map_clip_copy_layers(MapClip *clip, const Map *map, const Base bases[2], MapSelection rect,
                        unsigned layers, char error[64]);
int map_selection_layers(Map *map, const Base bases[2], MapSelection rect, int action, int x, int y,
                         int biome, unsigned layers, int commit, char error[64]);
int map_restore_area_layers(Map *map, const Base bases[2], const Map *version, MapSelection rect,
                            int biome, unsigned layers, int commit, char error[64]);
uint32_t map_zone_references(const Map *map, MapSelection rect);
enum {
    MAP_SHAPE_LINE,
    MAP_SHAPE_RECTANGLE,
    MAP_SHAPE_CIRCLE,
    MAP_SHAPE_FILLED_RECTANGLE,
    MAP_SHAPE_FILLED_CIRCLE,
    MAP_SHAPE_PATH                  /* a line that only steps four ways (so a road joins up), the brush wide */
};
typedef struct {
    int kind, x0, y0, x1, y1, brush, symmetry;
} MapShape;
typedef struct {
    uint8_t bits[(MAP_W * MAP_H + 7) / 8];
    int count;
} MapShapeMask;
int map_shape_mask(const Map *map, const MapShape *shape, MapShapeMask *mask, char error[64]);
int map_shape_has(const MapShapeMask *mask, int x, int y);
int map_shape_paint(Map *map, const Base bases[2], const MapShapeMask *mask, int tile, int biome, int commit,
                    char error[64]);
/* Flood fill: the ground of one kind connected (four ways) to x, y, ending at other ground, buildings,
 * protected base ground, the border and (for blocking ground) spawn points. With symmetry the region
 * around the mirrored point is filled too. Paint the mask with map_shape_paint (one undo step). */
int map_fill_mask(const Map *map, const Base bases[2], int x, int y, int tile, int symmetry, MapShapeMask *mask,
                  char error[64]);
/* The Path brush's ground: road over open ground, rock, bushes and the like; a bridge over deep water
 * (where the world has them); shallow water and bridges left as they are (fords). Buildings, generated
 * bases and the border are skipped, not refused. Returns the tiles it changes (0: none). */
int map_path_paint(Map *map, const Base bases[2], const MapShapeMask *mask, int biome, int commit);
enum { MAP_WAYPOINTS = 32 };
typedef struct { int x, y; } MapWaypoint;
int map_waypoint_mask(const Map *map, const MapWaypoint *points, int count,
                      int width, int symmetry, MapShapeMask *mask, char error[64]);
/* A preview stores the exact changed tiles. Zero means unchanged, otherwise tile type + 1. */
typedef struct { uint8_t tiles[MAP_H][MAP_W]; } MapTerrainPlan;
enum { RIVER_BRIDGE, RIVER_FORD, RIVER_GAP, RIVER_CROSSING_LIMIT = 64 };
typedef struct { MapWaypoint at; uint8_t kind; } MapRiverCrossing;
typedef struct {
    int count, available;
    MapRiverCrossing sites[RIVER_CROSSING_LIMIT];
    uint8_t group[MAP_H][MAP_W];    /* crossing index + 1 */
} MapRiverCrossings;
int map_river_plan(const Map *map, const Base bases[2], const MapWaypoint *points, int count,
                   int width, int banks, int symmetry, int biome, int preset, const MapRiverCrossing *choices,
                   int choices_count, MapRiverCrossings *crossings, MapTerrainPlan *plan, char error[64]);

int map_path_plan(const Map *map, const Base bases[2], const MapShapeMask *mask, int biome,
                  MapTerrainPlan *plan);
int map_bridge_plan(const Map *map, const Base bases[2], MapWaypoint start, MapWaypoint end,
                    int width, int wreck, int approaches, int symmetry, int biome,
                    MapTerrainPlan *plan, char error[64]);
int map_scatter_plan(const Map *map, const Base bases[2], MapWaypoint center, int radius,
                     int density, int spacing, TileType tile, int symmetry, uint32_t seed,
                     MapTerrainPlan *plan);
void map_terrain_apply(Map *map, const MapTerrainPlan *plan);
/* Smoothing: one pass of tidying natural ground (sand, water, shallows, rock, bushes, trees, ice, craters)
 * in a square of `radius` round x, y (and its mirror): a lone tile among others of one kind becomes
 * theirs, ragged edges round off. Roads, walls, buildings and bases are left alone. Returns tiles changed. */
int map_smooth(Map *map, const Base bases[2], int x, int y, int radius, int biome, int symmetry);
/* The Shore brush: deep water on x0..x1, y0..y1, then shallow water `width` tiles round any deep water
 * there, over open ground only (sand, roads, bushes, rubble, ice, oil). Mirrored with symmetry. Tiles changed. */
int map_shore_paint(Map *map, const Base bases[2], int x0, int y0, int x1, int y1, int width, int symmetry);
/* An editor test run's match: you (player 0) on `team`, so many bots with you and against you at `level`,
 * fitted to the room the map has (its garages or spawn points). 0 = ready; -1 = the map can't start. */
struct MatchSetup;
int map_test_setup(const char *map_text, int arena, uint32_t seed, int team, int allies, int foes, int level,
                   struct MatchSetup *out);
typedef struct {
    int tiles, buildings, garages, objectives, spawns, areas, players;
} MapResizeInfo;
/* Anchored at the top left. Preview fills loss counts without modifying game. */
int map_edit_resize(Game *game, int size, int commit, MapResizeInfo *info, char error[64]);
/* Turret coverage for one side's tanks (TEAM_PLAYER: the camp's, TEAM_ENEMY: the fortress's): on each
 * tile, how many guns could hit a tank there (the other side's turrets and independent ones), and how
 * many of those have it on a firing lane. game_turret_threat's rules; read-only. */
typedef struct {
    uint8_t guns[MAP_H][MAP_W], lanes[MAP_H][MAP_W];
    int turrets, most;                   /* turrets counted, the highest count on any tile */
} MapCoverage;
int map_coverage(const Map *map, int team, MapCoverage *out);
/* What changed from map a (an earlier version) to map b: on each tile MAP_DIFF_* bits, and the counts.
 * Buildings by their footprint (a building moved shows as removed here and added there). */
enum { MAP_DIFF_GROUND = 1, MAP_DIFF_ADDED = 2, MAP_DIFF_REMOVED = 4, MAP_DIFF_CHANGED = 8 };
typedef struct {
    int tiles, added, removed, changed;  /* ground tiles; buildings added, removed, changed side or kind */
    int zones, triggers, settings, resized;   /* zones and triggers that differ; weather/time/etc.; size */
} MapDiffInfo;
int map_diff(const Map *a, const Map *b, uint8_t out[MAP_H][MAP_W], MapDiffInfo *info);   /* tiles marked */
/* Object inspection is read-only. The halo describes free placement space,
 * not a new placement restriction. Garage exit samples use the tank collision
 * box and the owner's gate permissions. Coordinates may be outside the map. */
#define MAP_OBJECT_CELLS 64
enum {
    MAP_OBJECT_FOOTPRINT = 1,
    MAP_OBJECT_SPACE = 2,
    MAP_OBJECT_EXIT = 4,
    MAP_OBJECT_BLOCKED = 8,
    MAP_OBJECT_EXIT_BLOCKED = 16
};
typedef struct {
    int16_t x, y;
    unsigned flags;
} MapObjectCell;
typedef struct {
    int index, type, team, x, y, w, h, hp, max_hp, score, indestructible;
    int free_space, space, exit_blocked, count;
    TurretSpecs weapon;
    MapObjectCell cells[MAP_OBJECT_CELLS];
} MapObjectInfo;
/* Select from any footprint tile, including a drivable garage/helipad floor. */
int map_object_at(const Map *map, int x, int y);
int map_object_inspect(const Map *map, int index, MapObjectInfo *out);
/* Compact, shared display rows, each at most nine ASCII characters. */
void map_object_line(const MapObjectInfo *info, int row, char out[16]);
#endif
