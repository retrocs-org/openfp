/* SPDX-License-Identifier: MIT
 * src/platform/amiga/local/editor.c: the map editor (MY MAP), and F8: sharing it with the web site.
 * A part of the Amiga client, its own translation unit: what the parts share is in internal.h. */
#include "common/editor_library.h"
#include "common/map_edit.h"
#include "common/map_playtest.h"
#include "common/mapcheck.h"
#include "common/recovery.h"
#include "platform/amiga/local/internal.h"
#ifndef OFP_ART_PREVIEW
#include <libraries/asl.h>
#include <proto/asl.h>
struct Library *AslBase;
#endif

static int ed_inspector, ed_inspect_index;
static int ed_x, ed_y, ed_brush, ed_category, ed_first_brush, ed_size, ed_world, ed_saved, ed_linked;
static int cam_x, cam_y, pan_x, pan_y, pan_distance, panning, painting;
static MapAreaEdit ed_area;
static int ed_area_team, ed_area_keyboard;
static int ed_show_time, ed_show_weather, ed_details, ed_detail_row, ed_detail_edit;
static char ed_name[64], ed_detail_draft[sizeof ((MapDetails *)0)->description];
static int ed_zoom, ed_zoom_x, ed_zoom_y, ed_zoom_new, ed_wait_fire;
static MapCheck ed_check;
static int ed_checking, ed_check_row, ed_check_scroll, ed_check_overlay;
enum { CHECK_TOP = 145, CHECK_ROW_H = 13, CHECK_BUTTON_TOP = 233 };
static int ed_menu, ed_page, ed_row, ed_select, ed_confirm = -1, ed_yes, ed_dirty;
static Map *ed_test_map;
static Base ed_test_bases[2];
static int ed_test_cam_x, ed_test_cam_y;
static uint8_t ed_pressed[128];
static InputBits ed_joy, ed_test_joy;
enum {
    ED_MAIN,
    ED_FILE,
    ED_OPTIONS,
    ED_NETWORK,
    ED_EDIT,
    ED_TRANSFORM,
    ED_TEMPLATES,
    ED_BOTS,
    ED_SELECTION,
    ED_SHAPES,
    ED_ANALYSIS,
    ED_VIEW,
    ED_RANDOMS,
    ED_TESTS
};
enum {
    ED_OPEN,
    ED_SAVE,
    ED_RANDOM,
    ED_RESET,
    ED_WORLD,
    ED_WEATHER,
    ED_TIME,
    ED_MUSIC,
    ED_MAP_SIZE,
    ED_GAME_MODE,
    ED_PLAYERS,
    ED_APPLY,
    ED_UPLOAD,
    ED_TEST,
    ED_VALIDATE,
    ED_RESUME,
    ED_EXIT,
    ED_BACK,
    ED_REPLACE_SAVE,
    ED_SHOW_FILE,
    ED_SHOW_OPTIONS,
    ED_SHOW_NETWORK,
    ED_PRIVATE_SAVE,
    ED_PRIVATE_LIST,
    ED_SHOW_EDIT,
    ED_SHOW_TRANSFORM,
    ED_SHOW_TEMPLATES,
    ED_UNDO,
    ED_REDO,
    ED_COPY,
    ED_PASTE,
    ED_ROTATE,
    ED_HALF,
    ED_FLIP_H,
    ED_FLIP_V,
    ED_SYMMETRY,
    ED_TEMPLATE_FLAG,
    ED_TEMPLATE_CONQUEST,
    ED_TEMPLATE_TDM,
    ED_SHOW_BOTS,
    ED_BOT_START,
    ED_BOT_LONG,
    ED_BOT_EXPORT,
    ED_BOT_CANCEL,
    ED_SHOW_SELECTION,
    ED_SHOW_SHAPES,
    ED_SELECT,
    ED_CUT,
    ED_MOVE,
    ED_DUPLICATE,
    ED_DELETE_SELECTION,
    ED_REPLACE_SELECTION,
    ED_LINE,
    ED_RECTANGLE,
    ED_CIRCLE,
    ED_FILLED_RECTANGLE,
    ED_FILLED_CIRCLE,
    ED_SHOW_ANALYSIS,
    ED_HEAT,
    ED_HEAT_SOURCE,
    ED_KEEP_BASELINE,
    ED_COMPARE,
    ED_PREFABS,
    ED_VERSIONS,
    ED_RECENTS,
    ED_SAVE_AS,
    ED_SHOW_VIEW,
    ED_ZOOM_OUT,
    ED_ZOOM_IN,
    ED_GRID,
    ED_PICK,
    ED_INSPECT,
    ED_SHOW_RANDOM,
    ED_GEN_SEED,
    ED_GEN_WATER,
    ED_GEN_FOREST,
    ED_GEN_ROCKS,
    ED_GEN_ROADS,
    ED_GEN_BUILDINGS,
    ED_GEN_SYMMETRY,
    ED_SHOW_TESTS,
    ED_TEST_TEAM,
    ED_TEST_ALLIES,
    ED_TEST_FOES,
    ED_TEST_LEVEL,
    ED_FILL,
    ED_COVERAGE,
    ED_DIFF,
    ED_BRIDGES,
    ED_SHOW_TRIGGERS, ED_LOCK_GROUND, ED_LOCK_BUILDINGS, ED_LOCK_ZONES,
    ED_RESTORE_AREA, ED_REACH, ED_BRIDGE_OUT, ED_CHECK_CAMPAIGN
};
enum { ED_MENU_VISIBLE = 9, ED_MENU_ROWS = 13 };
static const int ed_actions[][ED_MENU_ROWS] = {
    {ED_SHOW_FILE, ED_SHOW_OPTIONS, ED_SHOW_NETWORK, ED_SHOW_TESTS, ED_VALIDATE, ED_SHOW_TRIGGERS, ED_SHOW_EDIT,
     ED_SHOW_BOTS, ED_CHECK_CAMPAIGN, ED_RESUME, ED_EXIT},
    {ED_OPEN, ED_SAVE, ED_SAVE_AS, ED_RECENTS, ED_VERSIONS, ED_PREFABS, ED_SHOW_RANDOM, ED_RESET, ED_BACK},
    {ED_WORLD, ED_WEATHER, ED_TIME, ED_MUSIC, ED_MAP_SIZE, ED_GAME_MODE, ED_PLAYERS, ED_BRIDGES, ED_APPLY, ED_BACK},
    {ED_UPLOAD, ED_PRIVATE_SAVE, ED_PRIVATE_LIST, ED_BACK},
    {ED_UNDO, ED_REDO, ED_COPY, ED_PASTE, ED_SHOW_TRANSFORM, ED_SYMMETRY, ED_SHOW_TEMPLATES,
     ED_SHOW_SELECTION, ED_BACK},
    {ED_ROTATE, ED_HALF, ED_FLIP_H, ED_FLIP_V, ED_BACK},
    {ED_TEMPLATE_FLAG, ED_TEMPLATE_CONQUEST, ED_TEMPLATE_TDM, ED_BACK},
    {ED_BOT_START, ED_BOT_LONG, ED_BOT_EXPORT, ED_BOT_CANCEL, ED_SHOW_ANALYSIS, ED_BACK},
    {ED_SELECT, ED_CUT, ED_MOVE, ED_DUPLICATE, ED_DELETE_SELECTION, ED_REPLACE_SELECTION, ED_SHOW_SHAPES,
     ED_INSPECT, ED_LOCK_GROUND, ED_LOCK_BUILDINGS, ED_LOCK_ZONES, ED_RESTORE_AREA, ED_BACK},
    {ED_LINE, ED_RECTANGLE, ED_CIRCLE, ED_FILLED_RECTANGLE, ED_FILLED_CIRCLE, ED_FILL, ED_PICK, ED_SHOW_VIEW, ED_BACK},
    {ED_HEAT, ED_HEAT_SOURCE, ED_KEEP_BASELINE, ED_COMPARE, ED_BACK},
    {ED_ZOOM_OUT, ED_ZOOM_IN, ED_GRID, ED_COVERAGE, ED_DIFF, ED_REACH, ED_BRIDGE_OUT, ED_BACK},
    {ED_RANDOM, ED_GEN_SEED, ED_GEN_WATER, ED_GEN_FOREST, ED_GEN_ROCKS, ED_GEN_ROADS, ED_GEN_BUILDINGS,
     ED_GEN_SYMMETRY, ED_BACK},
    {ED_TEST, ED_TEST_TEAM, ED_TEST_ALLIES, ED_TEST_FOES, ED_TEST_LEVEL, ED_BACK}};
static const int ed_rows[] = {11, 9, 10, 4, 9, 5, 4, 6, 13, 9, 5, 8, 9, 6};
static int ed_first_row(void) { return ed_row >= ED_MENU_VISIBLE ? ed_row - ED_MENU_VISIBLE + 1 : 0; }
static int ed_option_bridges;                            /* Options: broken bridges stay broken */
static WorldgenStyle ed_gen = WORLDGEN_STYLE_DEFAULT;    /* Random Map's amounts */
static uint32_t ed_last_seed = 7;
static int ed_test_team, ed_test_allies, ed_test_foes = 1, ed_test_level = AI_NORMAL;   /* Test Run's choices */
static int ed_coverage, ed_coverage_stale, ed_diff;      /* Canvas View: turret coverage, changes since a version */
static MapCoverage ed_cover;
static Map ed_diff_base;
static uint8_t ed_diff_mask[MAP_H][MAP_W];
static MapDiffInfo ed_diff_info;
static int ed_library_compare;                           /* the versions list, choosing one to compare with */
/* Triggers page: the zones and triggers as their map file lines; one at a time edited as text */
static int ed_trig, ed_trig_row, ed_trig_edit;
static char ed_trig_draft[96];
static int ed_option_world, ed_option_weather, ed_option_time, ed_option_music, ed_option_size, ed_option_mode, ed_option_players;
static int ed_option_auto_mode;
static const char mode_auto_notice[] = "MODE SET TO CAPTURE THE FLAG";
static uint32_t ed_seed = 7, ed_next_move;
static char ed_note[40];
static char ed_text[MAPFILE_MAX];
static uint32_t ed_autosave_at;
static int ed_recover;
#define ED_DRAFT "PROGDIR:maps/recovery"
#define ED_LIBRARY "PROGDIR:maps/editor/"
static int ed_canvas_zoom, ed_grid, ed_library, ed_library_row, ed_library_count, ed_naming,
    ed_library_confirm, ed_library_yes;
static char ed_library_name[41], ed_path[1024];
static EditorLibraryEntry ed_entries[EDITOR_LIBRARY_MAX];
static char ed_recents[EDITOR_RECENT_MAX][1024];
static MapClip ed_library_clip;
static Map *ed_library_map;
static Base ed_library_bases[2];
static int ed_library_valid;
static void ed_library_open(int kind);
static void ed_name_begin(int action);
static void ed_library_input(InputBits pressed);
static void ed_library_draw(void);
static int ed_library_text(UWORD code, UWORD qualifier);
static int ed_ts(void) {
    static const int sizes[] = {16, 8, 32};
    return sizes[ed_canvas_zoom];
}
static void ed_library_dirs(void) {
    const char *dirs[] = {"PROGDIR:maps", "PROGDIR:maps/editor"};
    for (int i = 0; i < 2; i++) {
        BPTR lock = Lock((CONST_STRPTR)dirs[i], ACCESS_READ);
        if (!lock)
            lock = CreateDir((CONST_STRPTR)dirs[i]);
        if (lock)
            UnLock(lock);
    }
}

static void ed_recovery_draw(void) {
    editor_menu_begin();
    label(24, 65, GOLD, "RECOVER EDITOR DRAFT?");
    label(24, 94, WHITE, "SAVED MAP IS UNCHANGED");
    label(24, 139, GOLD, "FIRE: RESTORE DRAFT");
    label(24, 165, WHITE, "MINE: DISCARD DRAFT");
    present_frame();
}
static AmigaMapJob cloud_map_job;
static AmigaLibrary private_library;
static int private_open, private_selected, private_action, private_confirm;
static MapHistory ed_history;
static MapCheckJob *ed_check_job;
static MapClip ed_clip;
static int ed_mark, ed_mark_x, ed_mark_y, ed_paste, ed_paste_valid, ed_paste_x = -10000, ed_paste_y,
                                                                    ed_symmetry;
static MapPlaytest *ed_bot, *ed_baseline;
static MapSelection ed_selection;
static unsigned ed_layers = MAP_LAYER_ALL, ed_move_layers;
static MapReachJob *ed_reach_job;
static MapBridgeJob *ed_bridge_job;
static MapReachability ed_reach;
static MapBridgeReport ed_bridge;
static int ed_show_reach, ed_show_bridge;
static void ed_plan_reset_check(void);

static void ed_clear_route_overlays(void)
{
    map_reach_cancel(ed_reach_job);
    map_bridge_check_cancel(ed_bridge_job);
    ed_reach_job = NULL;
    ed_bridge_job = NULL;
    ed_show_reach = ed_show_bridge = 0;
}
static MapShape ed_shape;
static MapShapeMask ed_shape_mask;
static MapTerrainPlan ed_plan;
static int ed_plan_changes, ed_point_count, ed_point_move;
static MapWaypoint ed_points[MAP_WAYPOINTS];
static int ed_selected, ed_shape_stage, ed_shape_valid, ed_shape_tile, ed_paste_move, ed_heat, ed_heat_source,
    ed_heat_stale, ed_bot_saved, ed_heat_pending;
static int ed_paste_transaction(int commit, char error[64]);
static void ed_shape_apply(void);
static void ed_selection_action(int action);
static void ed_heat_refresh(void);
static void ed_compare_export(void);
static char *ed_bot_snapshot;
static int ed_bot_done;
static void ed_prepare_map(void);
static void ed_hflush(void) {
    int changed = map_history_commit(&ed_history, &game, ed_name, 0);
    if (changed) {
        ed_saved = !map_history_dirty(&ed_history);
        ed_check_overlay = 0;
        map_check_cancel(ed_check_job);
        ed_check_job =
            map_check_begin(&game, &ed_check, game.map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        ed_dirty = 1;
        ed_paste_x = -10000;
        if (changed < 0)
            strcpy(ed_note, "EDIT KEPT; UNDO MEMORY LIMIT REACHED");
    }
}
static void ed_hbegin(void) {
    ed_clear_route_overlays();
    if (map_history_begin(&ed_history, &game, ed_name, 0))
        strcpy(ed_note, "UNDO UNAVAILABLE - NOT ENOUGH MEMORY");
    map_check_cancel(ed_check_job);
    ed_check_job = NULL;
    ed_check_overlay = 0;
    ed_paste_x = -10000;
    ed_heat_stale = 1;
    ed_heat_pending = 1;
}
static void ed_history_move(int redo) {
    int modes = 0;
    ed_hflush();
    ed_clear_route_overlays();
    if (map_history_move(&ed_history, &game, ed_name, &modes, redo)) {
        ed_selected = ed_paste = ed_shape_stage = 0;
        ed_world = game.biome;
        ed_size = game.map.size;
        ed_saved = !map_history_dirty(&ed_history);
        ed_prepare_map();
        map_check_cancel(ed_check_job);
        ed_check_job =
            map_check_begin(&game, &ed_check, game.map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        ed_check_overlay = 0;
        ed_paste_x = -10000;
        strcpy(ed_note, redo ? "REDONE" : "UNDONE");
    } else
        strcpy(ed_note, redo ? "NOTHING TO REDO" : "NOTHING TO UNDO");
    ed_dirty = 1;
}
static void ed_copy_finish(void) {
    char error[64];
    MapSelection rect = {ed_mark_x, ed_mark_y, ed_x, ed_y};
    int copied = ed_layers == MAP_LAYER_ALL ?
        !map_clip_copy(&ed_clip, &game.map, rect.x0, rect.y0, rect.x1, rect.y1, error) :
        !map_clip_copy_layers(&ed_clip, &game.map, game.bases, rect, ed_layers, error);
    if (!copied)
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
    else
        snprintf(ed_note, sizeof ed_note, "%.39s", "COPIED - PREVIEW PASTE FROM EDITING TOOLS");
    ed_selection =
            (MapSelection){ed_mark_x < ed_x ? ed_mark_x : ed_x, ed_mark_y < ed_y ? ed_mark_y : ed_y,
                           ed_mark_x > ed_x ? ed_mark_x : ed_x, ed_mark_y > ed_y ? ed_mark_y : ed_y};
    ed_selected = 1;
    ed_mark = 0;
    ed_wait_fire = 1;
    ed_dirty = 1;
}
static void ed_clip_transform(int turns, int h, int v) {
    if (ed_clip.layers) {
        strcpy(ed_note, "COPY ALL LAYERS TO TRANSFORM A PREFAB");
        return;
    }
    if (ed_paste_move) {
        strcpy(ed_note, "DUPLICATE TO TRANSFORM A SELECTION");
        return;
    }
    char error[64];
    if (map_clip_transform(&ed_clip, turns, h, v, error))
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
    else
        snprintf(ed_note, sizeof ed_note, "%.39s", "TRANSFORMED; BUILDINGS KEEP THEIR FACING");
    ed_paste_x = -10000;
    ed_dirty = 1;
}
static void ed_paste_apply(void) {
    char error[64];
    ed_hbegin();
    if (ed_paste_transaction(1, error))
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
    else {
        ed_saved = ed_paste = 0;
        ed_selection = (MapSelection){ed_x, ed_y, ed_x + ed_clip.w - 1, ed_y + ed_clip.h - 1};
        ed_selected = 1;
        ed_prepare_map();
        strcpy(ed_note, "COMPLETE SELECTION PASTED");
    }
    ed_wait_fire = 1;
    ed_dirty = 1;
}
static void ed_bot_free(void) {
    map_playtest_free(ed_bot);
    ed_bot = NULL;
    free(ed_bot_snapshot);
    ed_bot_snapshot = NULL;
    ed_bot_done = 0;
    ed_bot_saved = 0;
}
static void ed_bot_start(unsigned pairs) {
    if (ed_bot && !ed_bot_done) {
        strcpy(ed_note, "CANCEL THE CURRENT RUN FIRST");
        return;
    }
    const char *error = map_custom_error(&game.map, game.bases);
    if (error) {
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
        return;
    }
    ed_bot_free();
    ed_bot_saved = ed_saved && ed_linked;
    ed_bot_snapshot = malloc(MAPFILE_MAX);
    if (!ed_bot_snapshot ||
        !mapfile_save(&game.map, game.bases, (Biome)ed_world, ed_name, ed_bot_snapshot, MAPFILE_MAX)) {
        ed_bot_free();
        strcpy(ed_note, "COULD NOT SNAPSHOT THE MAP");
        return;
    }
    ed_bot = map_playtest_begin(ed_bot_snapshot, pairs, 90);
    ed_heat_refresh();
    if (!ed_bot) {
        ed_bot_free();
        strcpy(ed_note, "NOT ENOUGH MEMORY OR INVALID MAP");
    } else
        strcpy(ed_note, "TESTING SNAPSHOT - KEEP EDITING");
}
static void ed_bot_export(void) {
    if (!ed_bot || !ed_bot_done) {
        strcpy(ed_note, "FINISH OR CANCEL THE RUN FIRST");
        return;
    }
    BPTR lock = CreateDir((CONST_STRPTR) "PROGDIR:maps/playtests");
    if (lock)
        UnLock(lock);
    char path[160];
    snprintf(path, sizeof path, "PROGDIR:maps/playtests/test-%lu.html", (unsigned long)net_ms());
    FILE *f = fopen(path, "wb");
    if (!f) {
        strcpy(ed_note, "COULD NOT WRITE THE REPORT");
        return;
    }
    int failed = map_playtest_html(ed_bot, f);
    if (fclose(f))
        failed = 1;
    if (failed)
        strcpy(ed_note, "COULD NOT WRITE THE REPORT");
    else
        strcpy(ed_note, "HTML REPORT SAVED IN MAPS/PLAYTESTS");
}

static AmigaPublicList share_job;                     /* F8: the map on its way to the web site's gallery */
enum { BRUSH_TOP = 47, BRUSH_ROW = 18, BRUSH_VISIBLE = 8, TERRAIN_BRUSHES = 19,
       OVERVIEW_X = 80, OVERVIEW_Y = 47, OVERVIEW_SIZE = 160 };
enum { TOOL_SAND, TOOL_ROAD, TOOL_WATER, TOOL_ROCK, TOOL_BUSH, TOOL_TREE, TOOL_WALL, TOOL_ICE, TOOL_OIL, TOOL_CRATER,
       TOOL_SHALLOW, TOOL_SHORE, TOOL_BRIDGE, TOOL_WRECK, TOOL_PATH, TOOL_SMOOTH, TOOL_RIVER, TOOL_SPAN, TOOL_SCATTER,
       TOOL_TOWER, TOOL_BUNKER, TOOL_DEPOT, TOOL_BARRACKS, TOOL_DOME, TOOL_HQ, TOOL_AID,
       TOOL_POW, TOOL_RADAR, TOOL_POWER, TOOL_WAREHOUSE, TOOL_FLAG, TOOL_HELIPAD,
       TOOL_GATE_H, TOOL_GATE_V, TOOL_MG, TOOL_CANNON, TOOL_ROCKET, TOOL_HEAVY, TOOL_TWIN, TOOL_MORTAR,
       TOOL_GARAGE };
static const struct { int kind; const char *name; } ed_brushes[] = {
    { TILE_SAND, "SAND" }, { TILE_ROAD, "ROAD" }, { TILE_WATER, "WATER" }, { TILE_ROCK, "ROCK" },
    { TILE_TREE, "BUSH" }, { TILE_CANOPY, "TREES" }, { TILE_WALL, "WALL" },
    { TILE_ICE, "ICE" }, { TILE_OIL, "OIL SPILL" }, { TILE_CRATER, "CRATER" },
    { TILE_SHALLOW, "SHALLOW" }, { TILE_WATER, "SHORE" }, { TILE_BRIDGE, "BRIDGE" }, { TILE_WRECK, "WRECKED BRIDGE" },
    { TILE_ROAD, "PATH" }, { TILE_SAND, "SMOOTH" },
    { TILE_WATER, "RIVER" }, { TILE_BRIDGE, "SPAN" }, { TILE_TREE, "SCATTER" },
    { ST_TOWER, "TOWER" }, { ST_BUNKER, "BUNKER" }, { ST_DEPOT, "DEPOT" },
    { ST_BARRACKS, "BARRACKS" }, { ST_DOME, "DOME" }, { ST_HQ, "HQ" }, { ST_FIRSTAID, "FIRST AID" },
    { ST_POWCAMP, "POW CAMP" }, { ST_RADAR, "RADAR" }, { ST_POWER, "POWER" }, { ST_WAREHOUSE, "WAREHOUSE" },
    { ST_FLAGHOUSE, "FLAG BASE" }, { ST_HELIPAD, "HELIPAD" }, { ST_GATE_H, "GATE H" }, { ST_GATE_V, "GATE V" },
    { ST_T_MG, "MG GUN" }, { ST_T_CANNON, "CANNON" }, { ST_T_ROCKET, "ROCKET" },
    { ST_T_HEAVY, "HEAVY GUN" }, { ST_T_TWIN, "TWIN GUN" }, { ST_T_MORTAR, "MORTAR" },
    { ST_GARAGE, "GARAGE" }
};
enum { CAT_GROUND, CAT_ROADS, CAT_NATURE, CAT_BASE, CAT_COUNT };
static const uint8_t ground_tools[] = { TOOL_SAND, TOOL_WATER, TOOL_SHALLOW, TOOL_SHORE, TOOL_RIVER, TOOL_ICE, TOOL_CRATER };
static const uint8_t road_tools[] = { TOOL_ROAD, TOOL_OIL, TOOL_BRIDGE, TOOL_PATH, TOOL_SPAN, TOOL_WRECK };
static const uint8_t nature_tools[] = { TOOL_ROCK, TOOL_BUSH, TOOL_TREE, TOOL_SMOOTH, TOOL_SCATTER };
static const uint8_t base_tools[] = { TOOL_WALL, TOOL_GATE_H, TOOL_GATE_V, TOOL_GARAGE, TOOL_FLAG, TOOL_HQ,
    TOOL_AID, TOOL_BARRACKS, TOOL_RADAR, TOOL_TOWER, TOOL_BUNKER, TOOL_DEPOT, TOOL_DOME, TOOL_POW, TOOL_POWER,
    TOOL_WAREHOUSE, TOOL_HELIPAD, TOOL_MG, TOOL_CANNON, TOOL_ROCKET, TOOL_HEAVY, TOOL_TWIN, TOOL_MORTAR };
static const struct { const char *name; const uint8_t *tools; int count; } categories[] = {
    { "GROUND", ground_tools, sizeof ground_tools },
    { "ROADS", road_tools, sizeof road_tools },
    { "NATURE", nature_tools, sizeof nature_tools },
    { "BASE", base_tools, sizeof base_tools }
};
enum { BAR_MAP, BAR_AREA, BAR_TIME, BAR_WEATHER, BAR_DETAILS, BAR_COUNT };
static const int bar_edge[] = { 0, 32, 104, 165, 256, WIDTH };

static int ed_tools(uint8_t *list)
{
    int i, n = 0;
    for (i = 0; i < categories[ed_category].count; i++) {
        int tool = categories[ed_category].tools[i];
        int classic = ed_world == BIOME_CLASSIC || (game.map.custom_bases && game.map.mode == MAP_MODE_CLASSIC);
        if (tool < TERRAIN_BRUSHES && !map_surface_allowed((Biome)ed_world, classic,
            tool == TOOL_SHORE ? TILE_SHALLOW : (TileType)ed_brushes[tool].kind)) continue;
        if (tool == TOOL_GARAGE && !game.map.custom_bases) continue;
        if (tool == TOOL_FLAG && game.map.custom_bases && !map_mode_has_flags(game.map.mode)) continue;
        list[n++] = (uint8_t)tool;
    }
    return n;
}

static int ed_tool(void)
{
    uint8_t list[sizeof base_tools];
    int n = ed_tools(list);
    return list[ed_brush < n ? ed_brush : 0];
}

#define ED_TERRAIN_DRAFT 4

static void ed_select_brush(int brush)
{
    if (ed_shape_stage == ED_TERRAIN_DRAFT && ed_brush != brush) ed_shape_stage = 0;
    ed_brush = brush;
    if (brush < ed_first_brush) ed_first_brush = brush;
    if (brush >= ed_first_brush + BRUSH_VISIBLE) ed_first_brush = brush - BRUSH_VISIBLE + 1;
}

static void ed_switch_category(int delta)
{
    if (ed_shape_stage == ED_TERRAIN_DRAFT) ed_shape_stage = 0;
    ed_category = (ed_category + CAT_COUNT + delta) % CAT_COUNT;
    ed_brush = ed_first_brush = 0;
}

static void ed_scroll_brushes(int delta)
{
    uint8_t list[sizeof base_tools];
    int max = ed_tools(list) - BRUSH_VISIBLE;
    ed_first_brush += delta;
    if (ed_first_brush > max) ed_first_brush = max;
    if (ed_first_brush < 0) ed_first_brush = 0;
}

static int in_a_base(int x, int y)
{
    int k;
    for (k = 0; k < 2; k++)
        if (x >= game.bases[k].x0 && x <= game.bases[k].x1 && y >= game.bases[k].y0 && y <= game.bases[k].y1) return 1;
    return 0;
}

static void ed_clamp_camera(void)
{
    int max_x = game.map.w * TILE_SIZE - EDITOR_WIDTH * TILE_SIZE / ed_ts(),
        max_y = game.map.h * TILE_SIZE - EDITOR_FIELD_H * TILE_SIZE / ed_ts();
    if (cam_x > max_x) cam_x = max_x;
    if (cam_y > max_y) cam_y = max_y;
    if (cam_x < 0) cam_x = 0;
    if (cam_y < 0) cam_y = 0;
}

static void ed_center(void)
{
    cam_x = ed_x * TILE_SIZE + TILE_SIZE / 2 - EDITOR_WIDTH * TILE_SIZE / ed_ts() / 2;
    cam_y = ed_y * TILE_SIZE + TILE_SIZE / 2 - EDITOR_FIELD_H * TILE_SIZE / ed_ts() / 2;
    ed_clamp_camera();
}

void editor_camera(int *x, int *y)
{
    *x = cam_x;
    *y = cam_y;
}

static void ed_prepare_map(void)
{
    ed_clear_route_overlays();
    const Map *m = &game.map;
    game.num_tanks = 0;                                  /* (nothing moving: just the map) */
    game.num_props = 0;
    memset(game.men, 0, sizeof game.men);
    memset(game.helis, 0, sizeof game.helis);
    memset(game.mines, 0, sizeof game.mines);
    memset(game.effects, 0, sizeof game.effects);
    game.drop.active = 0;
    game.biome = (uint8_t)ed_world;
    memset(game.pickups, 0, sizeof game.pickups);
    map_normalize_surfaces(&game.map, (Biome)ed_world, ed_world == BIOME_CLASSIC || (game.map.custom_bases && game.map.mode == MAP_MODE_CLASSIC));
    original_look = ed_world == BIOME_CLASSIC;
    game.weather = WEATHER_CLEAR;
    if (ed_x < 1 || ed_x >= m->w - 1) ed_x = m->w / 2;
    if (ed_y < 1 || ed_y >= m->h - 1) ed_y = m->h / 2;
    ed_center();
    reset_match_view();
}
static int ed_weather_allowed(void)
{
    return map_editor_allows_weather(game.map.custom_bases ? game.map.mode : -1, (Biome)ed_world);
}

static int ed_option_weather_allowed(void)
{
    int mode = game.map.custom_bases || ed_option_size != ed_size ? ed_option_mode : -1;
    return map_editor_allows_weather(mode, (Biome)ed_option_world);
}

static int ed_menu_row_enabled(int row)
{
    return ed_page != ED_OPTIONS || ed_actions[ED_OPTIONS][row] != ED_WEATHER || ed_option_weather_allowed();
}

/* An empty map carries spawn positions in the file so it can be test-run. */
static void ed_new(int empty)
{
    Map *m = &game.map;
    int i, time = m->time, music = m->music, weather = m->weather;
    int players = m->custom_bases ? m->players : 2, mode = m->custom_bases ? m->mode : MAP_MODE_CLASSIC;
    MapDetails details = m->details;
    map_set_next_size(ed_size);
    if (empty) {
        memset(&game, 0, sizeof game);
        game.winner = -1;
        map_fill(m, TILE_SAND);
        map_custom_begin(m, game.bases, players, mode);
        for (i = 0; i < m->w; i++) {
            map_set(m, i, 0, TILE_ROCK);
            map_set(m, i, m->h - 1, TILE_ROCK);
        }
        for (i = 1; i < m->h - 1; i++) {
            map_set(m, 0, i, TILE_ROCK);
            map_set(m, m->w - 1, i, TILE_ROCK);
        }
    } else {
        worldgen_set_camp_garages(4);
        ed_last_seed = ed_seed;
        worldgen_set_next_style(&ed_gen);                /* (Random Map's amounts, symmetry, shores) */
        game_init(&game, ed_seed++, (Biome)ed_world);
        worldgen_set_next_style(NULL);
        map_custom_clear_generated_bases(m, game.bases, players, mode);
        game.enhanced_rules = ed_world != BIOME_CLASSIC && mode != MAP_MODE_CLASSIC;
        game_prepare_surfaces(&game, ed_seed - 1, 1);
    }
    map_set_next_size(SIZE_LARGE);
    m->details = details;
    m->time = (uint8_t)time;
    m->music = (uint8_t)music;
    m->has_weather = ed_weather_allowed();
    m->weather = m->has_weather && weather_allowed((Biome)ed_world, weather) ? (uint8_t)weather : WEATHER_CLEAR;
    ed_x = m->w / 2;
    ed_y = m->h / 2;
    ed_saved = ed_linked = 0;
    ed_path[0] = 0;
    ed_brush = ed_first_brush = 0;
    ed_prepare_map();
}

static int ed_write_map(const char *path, const char *text) {
    char temp[1100], backup[1100];
    FILE *f;
    snprintf(temp, sizeof temp, "%s.tmp", path);
    snprintf(backup, sizeof backup, "%s.bak", path);
    if (!(f = fopen(temp, "wb")))
        return -1;
    int ok = fputs(text, f) != EOF;
    if (fclose(f))
        ok = 0;
    if (!ok) {
        remove(temp);
        return -1;
    }
    int existed = 0;
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
        existed = 1;
        remove(backup);
        if (rename(path, backup)) {
            remove(temp);
            return -1;
        }
    }
    if (rename(temp, path)) {
        if (existed)
            rename(backup, path);
        remove(temp);
        return -1;
    }
    return 0;
}
static int ed_save(void) {
    const char *error = map_custom_error(&game.map, game.bases);
    if (error) {
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
        return -1;
    }
    ed_library_dirs();
    if (!ed_linked || !ed_path[0])
        snprintf(ed_path, sizeof ed_path, "%s", MY_MAP_PATH);
    if (!mapfile_save(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text) ||
        ed_write_map(ed_path, ed_text)) {
        strcpy(ed_note, "CAN'T SAVE THIS MAP");
        return -1;
    }
    if (!ed_linked) {
        char sidecar[1100], backup[1120];
        const char *suffix[] = {".origin", ".private"};
        for (int i = 0; i < 2; i++) {
            snprintf(sidecar, sizeof sidecar, "%s%s", ed_path, suffix[i]);
            snprintf(backup, sizeof backup, "%s.bak%s", ed_path, suffix[i]);
            remove(backup);
            rename(sidecar, backup);
        }
    }
    if (!strcmp(ed_path, MY_MAP_PATH)) {
        my_map_size = ed_size;
        my_map_biome = ed_world;
        my_map_arena = game.map.arena;
        my_map_mode = game.map.custom_bases ? game.map.mode : -1;
    }
    ed_hflush();
    map_history_saved(&ed_history);
    ed_saved = ed_linked = 1;
    recovery_clear(ED_DRAFT);
    editor_recent_add(ED_LIBRARY, ed_path);
    strcpy(ed_note, "MAP SAVED");
    return 0;
}

void editor_cancel_mouse(void)
{
    panning = painting = ed_area.active = ed_area_keyboard = 0;
}

static void ed_activate(void)
{
    ULONG events = RAW_EVENTS | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE;
    editor_on = 1;
    ed_library = ed_naming = 0;
    solo = 1;
    memset(keys, 0, sizeof keys);
    memset(ed_pressed, 0, sizeof ed_pressed);
    editor_cancel_mouse();
    ed_check_overlay = 0;
    ed_checking = ed_menu = ed_zoom = ed_select = ed_row = ed_wait_fire = ed_details = 0;
    ed_trig = ed_trig_edit = ed_diff = ed_coverage = ed_library_compare = 0;
    ed_detail_edit = -1;
    ed_page = ED_MAIN;
    ed_confirm = -1;
    ed_joy = player_joystick(0);
    ed_test_joy = 0;
    ed_next_move = 0;
    ClearPointer(window);
    window->Flags |= WFLG_RMBTRAP;
    ReportMouse(TRUE, window);
#ifndef OFP_ART_PREVIEW
    if (((struct Library *)IntuitionBase)->lib_Version >= 47) events |= IDCMP_EXTENDEDMOUSE;
#endif
    ModifyIDCMP(window, events);
    local_draw = net_ms();
}

void editor_start(void)
{
    ed_inspector = 0;
    ed_inspect_index = -1;
    ed_library = ed_naming = ed_canvas_zoom = ed_grid = 0;
    ed_path[0] = 0;
    game.map.custom_bases = 0;
    ed_world = BIOME_CLASSIC;
    ed_size = SIZE_LARGE;
    ed_brush = ed_first_brush = ed_category = ed_linked = 0;
    ed_area_team = 0;
    ed_show_time = ed_show_weather = 1;
    strcpy(ed_name, "My map");
    memset(&game.map.details, 0, sizeof game.map.details);
    game.map.time = TIME_DAY;
    game.map.weather = WEATHER_CLEAR;
    game.map.music = 0;
    ed_note[0] = 0;
    ed_new(1);
    ed_saved = 1;
    map_history_free(&ed_history);
    map_history_init(&ed_history, 1024 * 1024);
    map_check_cancel(ed_check_job);
    ed_check_job = NULL;
    ed_bot_free();
    map_playtest_free(ed_baseline);
    ed_baseline = NULL;
    ed_selected = ed_shape_stage = ed_paste_move = ed_heat = 0;
    ed_symmetry = ed_mark = ed_paste = 0;
    ed_layers = MAP_LAYER_ALL;
    ed_activate();
    ed_autosave_at = net_ms();
    ed_recover = recovery_read(ED_DRAFT, ed_text, sizeof ed_text);
    if (ed_recover) ed_recovery_draw();
}

static void ed_leave(void)
{
    ed_clear_route_overlays();
    ed_plan_reset_check();
    free(ed_library_map);
    ed_library_map = NULL;
    if(cloud_map_job.job.job.pending)amiga_account_cancel(&cloud_map_job.job);
    if (private_library.job.job.pending)
        amiga_account_cancel(&private_library.job);
    private_open = 0;
    if (!ed_test_map)
        map_history_free(&ed_history);
    map_check_cancel(ed_check_job);
    ed_check_job = NULL;
    ed_bot_free();
    if (!ed_test_map) {
        map_playtest_free(ed_baseline);
        ed_baseline = NULL;
    }
    editor_on = 0;
    ReportMouse(FALSE, window);
    window->Flags &= ~WFLG_RMBTRAP;
    if (blank_pointer) SetPointer(window, blank_pointer, 1, 16, 0, 0);
    online_set_playing(0);
    menu_change(MENU_MAIN);
}

int editor_test_running(void) { return ed_test_map != NULL; }

int editor_return_from_test(void)
{
    if (!ed_test_map) return 0;
    game.map = *ed_test_map;
    memcpy(game.bases, ed_test_bases, sizeof ed_test_bases);
    free(ed_test_map);
    ed_test_map = NULL;
    ed_prepare_map();
    cam_x = ed_test_cam_x;
    cam_y = ed_test_cam_y;
    ed_activate();
    ed_test_joy = ed_joy;
    ed_wait_fire = 1;
    strcpy(ed_note, "BACK FROM TEST RUN");
    return 1;
}

/* Editor chrome occupies the bands outside the map viewport. */
static void ed_mini_map(const Map *m, int left, int top, int w, int h) {
    WaitBlit();
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int tx = x * m->w / w, ty = y * m->h / h, tile = m->type[ty][tx];
            int pen = m->sid[ty][tx]                             ? WHITE
                      : tile == TILE_WATER                       ? 7
                      : tile == TILE_ROCK                        ? 5
                      : tile == TILE_TREE || tile == TILE_CANOPY ? 14
                      : tile == TILE_WALL                        ? WHITE
                                                                 : GOLD;
            int dx = left + x, dy = top + y, offset = dy * frame->BytesPerRow + dx / 8;
            UBYTE bit = (UBYTE)(0x80 >> (dx & 7));
            for (int p = 0; p < DEPTH; p++) {
                UBYTE *out = frame->Planes[p] + offset;
                if (pen & (1 << p))
                    *out |= bit;
                else
                    *out &= (UBYTE)~bit;
            }
        }
}
static void ed_inspector_panel(void) {
    MapObjectInfo info;
    int valid = map_object_inspect(&game.map, ed_inspect_index, &info);
    fill(PANEL, EDITOR_WIDTH, TOP, WIDTH - 1, EDITOR_BOTTOM - 1);
    fill(GOLD, EDITOR_WIDTH, TOP, EDITOR_WIDTH, EDITOR_BOTTOM - 1);
    label(245, 29, GOLD, "INSPECTOR");
    if (valid)
        for (int row = 0; row < 12; row++) {
            char text[16];
            map_object_line(&info, row, text);
            int pen = row == 1                         ? (info.team == 0   ? TEAM_ONE
                                                          : info.team == 1 ? TEAM_TWO
                                                                           : WHITE)
                      : row == 11 && info.exit_blocked ? BLOOD_PEN
                                                       : WHITE;
            label(245, 45 + row * 12, pen, text);
        }
    else {
        label(245, 55, WHITE, "SELECT A");
        label(245, 68, WHITE, "BUILDING");
    }
    inset(245, 185, 70, 17, GOLD);
    label(264, 197, GOLD, "DONE");
}
void draw_editor_panels(void)
{
    char text[40];
    fill(PANEL, 0, 0, WIDTH - 1, TOP - 1);
    label(4, 11, GOLD, "MAP EDITOR");
    snprintf(text, sizeof text, "%s / %s", ed_world == BIOME_CLASSIC ? "CLASSIC" : world_names[ed_world], map_size_name[ed_size]);
    label(120, 11, WHITE, text);
    if (ed_inspector)
        ed_inspector_panel();
    else {
        {
            uint8_t list[sizeof base_tools];
            int i, n = ed_tools(list);
            fill(PANEL, EDITOR_WIDTH, TOP, WIDTH - 1, EDITOR_BOTTOM - 1);
            fill(GOLD, EDITOR_WIDTH, TOP, EDITOR_WIDTH, EDITOR_BOTTOM - 1);
            label(245, 29, GOLD, "<");
            local_center(280, 29, WHITE, categories[ed_category].name);
            label(309, 29, GOLD, ">");
            if (ed_first_brush)
                local_center(280, 43, GOLD, "^");
            for (i = 0; i < BRUSH_VISIBLE && ed_first_brush + i < n; i++) {
                int brush = ed_first_brush + i;
                int y = BRUSH_TOP + i * BRUSH_ROW;
                if (brush == ed_brush)
                    fill(INK, 242, y, WIDTH - 2, y + BRUSH_ROW - 2);
                int tool = list[brush];
                editor_art_preview(NULL, tool < TERRAIN_BRUSHES ? ed_brushes[tool].kind : TILE_SAND,
                                   tool >= TERRAIN_BRUSHES ? ed_brushes[tool].kind : 0, 245, y + 1, 12, 12,
                                   0);
                char name[9];
                snprintf(name, sizeof name, "%.7s", ed_brushes[tool].name);
                label(260, y + 12, brush == ed_brush ? GOLD : WHITE, name);
            }
            if (ed_first_brush + BRUSH_VISIBLE < n)
                local_center(280, 201, GOLD, "MORE v");
        }
    }

    {
        ed_mini_map(&game.map, 247, 205, 67, 16);
        int l = 247 + cam_x * 67 / (game.map.w * 16), t = 205 + cam_y * 16 / (game.map.h * 16);
        int r = l + EDITOR_WIDTH * 67 / (game.map.w * ed_ts()),
            b = t + EDITOR_FIELD_H * 16 / (game.map.h * ed_ts());
        if (r > 313)
            r = 313;
        if (b > 220)
            b = 220;
        fill(GOLD, l, t, r, t);
        fill(GOLD, l, b, r, b);
        fill(GOLD, l, t, l, b);
        fill(GOLD, r, t, r, b);
    }
    fill(INK, 0, EDITOR_BOTTOM, WIDTH - 1, HEIGHT - 1);
    if (ed_inspector) {
        label(4, 233, WHITE, "GREEN FREE RED BLOCK BLUE EXIT");
        label(4, 248, GOLD, "FIRE SELECT   MINE DONE");
        return;
    }
    if (ed_heat) {
        static const char *names[] = {"OFF", "DEATHS", "EARLY DEATHS", "STATIONARY EPISODES"};
        snprintf(text, sizeof text, "HEAT %c: %s", ed_heat_source ? 'A' : 'B', names[ed_heat]);
        label(4, EDITOR_BOTTOM + 9, GOLD, ed_heat_stale ? "HEAT HIDDEN - MAP SNAPSHOT CHANGED" : text);
    } else if (ed_check_job)
        label(4, EDITOR_BOTTOM + 9, GOLD, "CHECKING ALL SPAWN ROUTES...");
    else if (ed_bot) {
        MapPlaytestStats stats;
        map_playtest_stats(ed_bot, &stats);
        snprintf(text, sizeof text, "BOT TEST %u/%u W %u/%u D %u", stats.completed, stats.total,
                 stats.wins[0], stats.wins[1], stats.draws);
        label(4, EDITOR_BOTTOM + 9, WHITE, ed_note[0] ? ed_note : text);
    } else if (ed_note[0])
        label(4, EDITOR_BOTTOM + 9, GOLD, ed_note);
    else if (game.map.custom_bases && ed_category == CAT_BASE) {
        snprintf(text, sizeof text, "TEAM 1 %d/%d     TEAM 2 %d/%d",
                 map_custom_count(&game.map, 0, ST_GARAGE), game.map.players / 2,
                 map_custom_count(&game.map, 1, ST_GARAGE), game.map.players / 2);
        label(4, EDITOR_BOTTOM + 9, WHITE, text);
    }
    {
        const char *const labels[] = { "MAP", "SET AREA", "TIME", "WEATHER", "DETAILS" };
        int i;
        for (i = 0; i < BAR_COUNT; i++) {
            int center = (bar_edge[i] + bar_edge[i + 1]) / 2;
            int enabled = i == BAR_TIME ? ed_show_time : i == BAR_WEATHER ? ed_show_weather && ed_weather_allowed() :
                          i != BAR_AREA || game.map.custom_bases;
            inset(bar_edge[i] + 1, 236, bar_edge[i + 1] - bar_edge[i] - 2, 17, enabled ? GOLD : TRACK);
            local_center(center, 247, enabled ? GOLD : WHITE, labels[i]);
        }
    }

}

static void ed_box(const View *view, int x0, int y0, int x1, int y1, int pen) {
    if (ed_canvas_zoom) {
        int ts = ed_ts();
        x0 = x0 * ts / 16;
        y0 = y0 * ts / 16;
        x1 = (x1 + 1) * ts / 16 - 1;
        y1 = (y1 + 1) * ts / 16 - 1;
        if (x1 < x0)
            x1 = x0;
        if (y1 < y0)
            y1 = y0;
    }
    box(view, x0, y0, x1, y1, pen);
}
static void ed_ghost(const View *view, int tile, int structure, int x, int y, int w, int h, int ghost) {
    int ts = ed_ts();
    editor_art_preview(view, tile, structure, x * ts / 16, y * ts / 16, w * ts / 16, h * ts / 16, ghost);
}
static void ed_inspector_overlay(const View *view) {
    MapObjectInfo info;
    if (map_object_inspect(&game.map, ed_inspect_index, &info)) {
        for (int i = 0; i < info.count; i++) {
            const MapObjectCell *c = &info.cells[i];
            if (!(c->flags & (MAP_OBJECT_SPACE | MAP_OBJECT_EXIT)))
                continue;
            int l = c->x * 16 + 2, t = c->y * 16 + 2, r = l + 11, b = t + 11;
            int exit = !!(c->flags & MAP_OBJECT_EXIT),
                blocked = !!(c->flags & (exit ? MAP_OBJECT_EXIT_BLOCKED : MAP_OBJECT_BLOCKED));
            int pen = blocked ? BLOOD_PEN : exit ? 7 : REPAIR;
            ed_box(view, l, t, r, t, pen);
            ed_box(view, l, b, r, b, pen);
            ed_box(view, l, t, l, b, pen);
            ed_box(view, r, t, r, b, pen);
            if (blocked) {
                ed_box(view, l + 2, t + 5, r - 2, t + 6, pen);
                ed_box(view, l + 5, t + 2, l + 6, b - 2, pen);
            } else if (exit) {
                ed_box(view, l + 5, t, l + 6, b, pen);
                ed_box(view, l + 3, b - 3, l + 8, b - 2, pen);
            }
        }
        int l = info.x * 16, t = info.y * 16, r = (info.x + info.w) * 16 - 1, b = (info.y + info.h) * 16 - 1;
        ed_box(view, l, t, r, t, GOLD);
        ed_box(view, l, b, r, b, GOLD);
        ed_box(view, l, t, l, b, GOLD);
        ed_box(view, r, t, r, b, GOLD);
    }
    int l = ed_x * 16, t = ed_y * 16;
    ed_box(view, l, t, l + 15, t, WHITE);
    ed_box(view, l, t + 15, l + 15, t + 15, WHITE);
    ed_box(view, l, t, l, t + 15, WHITE);
    ed_box(view, l + 15, t, l + 15, t + 15, WHITE);
}
void editor_cursor(const View *view)          /* the tile under the cursor: a gold square */
{
    if (ed_grid) {
        for (int xx = cam_x / 16; xx * 16 < cam_x + EDITOR_WIDTH * 16 / ed_ts(); xx++)
            ed_box(view, xx * 16, cam_y, xx * 16, cam_y + EDITOR_FIELD_H * 16 / ed_ts(), TRACK);
        for (int yy = cam_y / 16; yy * 16 < cam_y + EDITOR_FIELD_H * 16 / ed_ts(); yy++)
            ed_box(view, cam_x, yy * 16, cam_x + EDITOR_WIDTH * 16 / ed_ts(), yy * 16, TRACK);
    }
    if (ed_inspector) {
        ed_inspector_overlay(view);
        return;
    }
    int x = ed_x * TILE_SIZE, y = ed_y * TILE_SIZE;
    const StructInfo *object = ed_tool() < TERRAIN_BRUSHES ? NULL : &struct_info[ed_brushes[ed_tool()].kind];
    int right = x + TILE_SIZE * (object ? object->w : 1) - 1;
    int bottom = y + TILE_SIZE * (object ? object->h : 1) - 1;
    if (ed_heat && !ed_heat_stale) {
        MapPlaytest *test = ed_heat_source ? ed_baseline : ed_bot;
        for (int yy = cam_y / TILE_SIZE;
             yy < game.map.h && yy * TILE_SIZE < cam_y + EDITOR_FIELD_H * 16 / ed_ts(); yy++)
            for (int xx = cam_x / TILE_SIZE;
                 xx < game.map.w && xx * TILE_SIZE < cam_x + EDITOR_WIDTH * 16 / ed_ts(); xx++) {
                unsigned n = map_playtest_heat(test, ed_heat, xx, yy);
                if (n) {
                    int px = xx * TILE_SIZE, py = yy * TILE_SIZE,
                        pen = ed_heat == MAP_HEAT_STATIONARY ? WHITE
                              : ed_heat == MAP_HEAT_EARLY    ? GOLD
                                                             : TEAM_TWO;
                    ed_box(view, px + 2, py + 2, px + (n > 1 ? 13 : 8), py + (n > 1 ? 13 : 8), pen);
                }
            }
    }
    if (ed_selected && !ed_mark) {
        MapSelection a = ed_selection;
        int l = a.x0 * TILE_SIZE, t = a.y0 * TILE_SIZE, r = (a.x1 + 1) * TILE_SIZE - 1,
            b = (a.y1 + 1) * TILE_SIZE - 1;
        ed_box(view, l, t, r, t, WHITE);
        ed_box(view, l, b, r, b, WHITE);
        ed_box(view, l, t, l, b, WHITE);
        ed_box(view, r, t, r, b, WHITE);
    }
    if (ed_shape_stage == 2 || ed_shape_stage == ED_TERRAIN_DRAFT) {
        for (int yy = cam_y / TILE_SIZE;
             yy < game.map.h && yy * TILE_SIZE < cam_y + EDITOR_FIELD_H * 16 / ed_ts(); yy++)
            for (int xx = cam_x / TILE_SIZE;
                 xx < game.map.w && xx * TILE_SIZE < cam_x + EDITOR_WIDTH * 16 / ed_ts(); xx++)
                if (ed_shape_stage == ED_TERRAIN_DRAFT) {
                    int tile = ed_plan_changes > 0 ? ed_plan.tiles[yy][xx] : 0;
                    if (tile) ed_ghost(view, tile - 1, 0, xx * TILE_SIZE, yy * TILE_SIZE, TILE_SIZE, TILE_SIZE, 1);
                } else if (map_shape_has(&ed_shape_mask, xx, yy)) {
                    ed_ghost(view, ed_shape_tile, 0, xx * TILE_SIZE, yy * TILE_SIZE, TILE_SIZE, TILE_SIZE, 1);
                    ed_box(view, xx * TILE_SIZE + 5, yy * TILE_SIZE + 5, xx * TILE_SIZE + 10,
                           yy * TILE_SIZE + 10, ed_shape_valid ? TEAM_ONE : TEAM_TWO);
                }
    }
    if (ed_shape_stage == ED_TERRAIN_DRAFT)
        for (int i = 0; i < ed_point_count; i++) {
            int x = (i == ed_point_move ? ed_x : ed_points[i].x) * TILE_SIZE;
            int y = (i == ed_point_move ? ed_y : ed_points[i].y) * TILE_SIZE;
            ed_box(view, x + 5, y + 5, x + 10, y + 10, GOLD);
        }
    if (ed_coverage || ed_diff || ed_show_reach || ed_show_bridge) {                       /* Canvas View's overlays: visible tiles only */
        for (int yy = cam_y / TILE_SIZE; yy < game.map.h && yy * TILE_SIZE < cam_y + EDITOR_FIELD_H * 16 / ed_ts(); yy++)
            for (int xx = cam_x / TILE_SIZE; xx < game.map.w && xx * TILE_SIZE < cam_x + EDITOR_WIDTH * 16 / ed_ts(); xx++) {
                int px = xx * TILE_SIZE, py = yy * TILE_SIZE;
                if (ed_show_reach && !ed_reach_job && ed_reach.tiles[yy][xx])
                    ed_box(view, px + 6, py + 6, px + 9, py + 9,
                           ed_reach.tiles[yy][xx] == 1 ? TEAM_ONE : GOLD);
                if (ed_show_bridge && !ed_bridge_job && ed_bridge.deck[yy][xx])
                    ed_box(view, px + 3, py + 3, px + 12, py + 12, TEAM_TWO);
                if (ed_coverage && ed_cover.guns[yy][xx])  /* red: a gun's firing lane; gold: seen, off its lanes */
                    ed_box(view, px + 5, py + 5, px + 10, py + 10, ed_cover.lanes[yy][xx] ? TEAM_TWO : GOLD);
                if (ed_diff && ed_diff_mask[yy][xx]) {   /* gold ground, blue added, red removed, white changed */
                    int f = ed_diff_mask[yy][xx], pen = f & MAP_DIFF_ADDED ? TEAM_ONE : f & MAP_DIFF_REMOVED ? TEAM_TWO
                                                       : f & MAP_DIFF_CHANGED ? WHITE : GOLD;
                    ed_box(view, px + 1, py + 1, px + 14, py + 1, pen);
                    ed_box(view, px + 1, py + 14, px + 14, py + 14, pen);
                    ed_box(view, px + 1, py + 1, px + 1, py + 14, pen);
                    ed_box(view, px + 14, py + 1, px + 14, py + 14, pen);
                }
            }
    }
    if (ed_check_overlay) {
        for (int i = 0; i < ed_check.count; i++)
            if (map_issue_has_location(&game.map, &ed_check.issues[i])) {
                int px = ed_check.issues[i].x * TILE_SIZE + 8, py = ed_check.issues[i].y * TILE_SIZE + 8,
                    pen = i < ed_check.errors ? TEAM_TWO : GOLD;
                ed_box(view, px - 3, py, px + 3, py, pen);
                ed_box(view, px, py - 3, px, py + 3, pen);
            }
        int tx, ty;
        /* Visible tiles only; no extra bitmap or full-map redraw pass. */
        for (ty = 0; ty < game.map.h; ty++) {
            int py = ty * TILE_SIZE;
            if (py + TILE_SIZE < cam_y || py > cam_y + EDITOR_FIELD_H * 16 / ed_ts())
                continue;
            for (tx = 0; tx < game.map.w; tx++) {
                unsigned mask = ed_check.route[ty][tx];
                int px = tx * TILE_SIZE, pen = (mask & 5) && (mask & 10) ? WHITE : (mask & 10) ? TEAM_TWO : TEAM_ONE;
                if (!mask || px + TILE_SIZE < cam_x || px > cam_x + EDITOR_WIDTH * 16 / ed_ts())
                    continue;
                ed_box(view, px + 7, py + 7, px + 9, py + 9, pen);
                if (mask & 3)
                    ed_box(view, px + 7, py + 1, px + 9, py + 2, pen);
            }
        }
        if (ed_check.count && map_issue_has_location(&game.map, &ed_check.issues[ed_check_row])) {
            const MapIssue *issue = &ed_check.issues[ed_check_row];
            int px=issue->x*TILE_SIZE, py=issue->y*TILE_SIZE;
            ed_box(view, px - 2, py - 2, px + TILE_SIZE + 1, py - 1, WHITE);
            ed_box(view, px - 2, py + TILE_SIZE, px + TILE_SIZE + 1, py + TILE_SIZE + 1, WHITE);
            ed_box(view, px - 2, py, px - 1, py + TILE_SIZE, WHITE);
            ed_box(view, px + TILE_SIZE, py, px + TILE_SIZE + 1, py + TILE_SIZE, WHITE);
        }
    }
    if (game.map.custom_bases && ed_category == CAT_BASE) {
        int team;
        for (team = 0; team < 2; team++) {
            const Base *base = &game.bases[team];
            int l = base->x0 * TILE_SIZE, t = base->y0 * TILE_SIZE;
            int r = (base->x1 + 1) * TILE_SIZE - 1, b = (base->y1 + 1) * TILE_SIZE - 1;
            int pen = team == TEAM_PLAYER ? TEAM_ONE : TEAM_TWO;
            ed_box(view, l, t, r, t, pen);
            ed_box(view, l, b, r, b, pen);
            ed_box(view, l, t, l, b, pen);
            ed_box(view, r, t, r, b, pen);
        }

    }
    if (ed_paste && ed_clip.w) {
        int l = ed_x * TILE_SIZE, t = ed_y * TILE_SIZE, r = l + ed_clip.w * TILE_SIZE - 1,
            b = t + ed_clip.h * TILE_SIZE - 1, pen = ed_paste_valid ? TEAM_ONE : TEAM_TWO;
        for (int yy = 0; yy < ed_clip.h; yy++)
            for (int xx = 0; xx < ed_clip.w; xx++)
                if (ed_clip.tiles[yy][xx] < TILE_COUNT) ed_ghost(view, ed_clip.tiles[yy][xx], 0, l + xx * TILE_SIZE, t + yy * TILE_SIZE, TILE_SIZE,
                         TILE_SIZE, 1);
        for (int i = 0; i < ed_clip.n; i++) {
            MapClipStructure *st = &ed_clip.st[i];
            ed_ghost(view, TILE_SAND, st->type, l + st->x * TILE_SIZE, t + st->y * TILE_SIZE,
                     struct_info[st->type].w * TILE_SIZE, struct_info[st->type].h * TILE_SIZE, 1);
        }
        ed_box(view, l, t, r, t + 1, pen);
        ed_box(view, l, b - 1, r, b, pen);
        ed_box(view, l, t, l + 1, b, pen);
        ed_box(view, r - 1, t, r, b, pen);
        for (int i = 0; i < ed_clip.n; i++) {
            MapClipStructure *st = &ed_clip.st[i];
            int sx = l + st->x * TILE_SIZE, sy = t + st->y * TILE_SIZE,
                sr = sx + struct_info[st->type].w * TILE_SIZE - 1,
                sb = sy + struct_info[st->type].h * TILE_SIZE - 1;
            ed_box(view, sx, sy, sr, sy, pen);
            ed_box(view, sx, sb, sr, sb, pen);
            ed_box(view, sx, sy, sx, sb, pen);
            ed_box(view, sr, sy, sr, sb, pen);
        }
        return;
    }
    if (ed_mark) {
        int l = (ed_x < ed_mark_x ? ed_x : ed_mark_x) * TILE_SIZE,
            t = (ed_y < ed_mark_y ? ed_y : ed_mark_y) * TILE_SIZE,
            r = l + (abs(ed_x - ed_mark_x) + 1) * TILE_SIZE - 1,
            b = t + (abs(ed_y - ed_mark_y) + 1) * TILE_SIZE - 1;
        ed_box(view, l, t, r, t, WHITE);
        ed_box(view, l, b, r, b, WHITE);
        ed_box(view, l, t, l, b, WHITE);
        ed_box(view, r, t, r, b, WHITE);
    }
    ed_box(view, x, y, right, y + 1, GOLD);
    ed_box(view, x, bottom - 1, right, bottom, GOLD);
    ed_box(view, x, y, x + 1, bottom, GOLD);
    ed_box(view, right - 1, y, right, bottom, GOLD);
}

static int ed_spawn_tile(int x, int y)
{
    const Map *m = &game.map;
    int i;
    for (i = 0; i < m->num_spawns; i++)
        if (m->spawn_tx[i] == x && m->spawn_ty[i] == y) return 1;
    return 0;
}

static void ed_paint_tile(TileType tile)
{
    Map *m = &game.map;
    unsigned sid;
    if (ed_x <= 0 || ed_y <= 0 || ed_x >= m->w - 1 || ed_y >= m->h - 1 ||
        (!m->custom_bases && in_a_base(ed_x, ed_y)) || (ed_spawn_tile(ed_x, ed_y) && (tile_info[tile].flags & TF_SOLID))) return;
    ed_hbegin();
    if (ed_symmetry) {
        char error[64];
        if (map_edit_stamp(m, game.bases, ed_x, ed_y, 1, tile, 0, ed_symmetry, error))
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
        else {
            ed_saved = 0;
            ed_prepare_map();
        }
        return;
    }
    sid = m->sid[ed_y][ed_x];
    if (sid) {
        Structure *st = &m->st[sid - 1];
        const StructInfo *info = &struct_info[st->type];
        int x, y;
        if (tile != TILE_SAND) return;
        for (y = st->y; y < st->y + info->h; y++)
            for (x = st->x; x < st->x + info->w; x++)
                if (m->sid[y][x] == sid) {
                    map_set(m, x, y, TILE_SAND);
                    refresh_art(x, y);
                }
        st->type = ST_NONE;
    } else {
        if (m->type[ed_y][ed_x] == tile) return;
        map_set(m, ed_x, ed_y, tile);
        refresh_art(ed_x, ed_y);
    }
    ed_saved = 0; ed_check_overlay = 0;
}

/* a patch of the ground redrawn (and its mirror, with symmetry) after a brush changed it */
static void ed_refresh_area(int cx, int cy, int r)
{
    int k, x, y;
    for (k = 0; k < (ed_symmetry ? 2 : 1); k++) {
        int mx = k && ed_symmetry != MAP_SYMMETRY_HORIZONTAL ? game.map.w - 1 - cx : cx;
        int my = k && ed_symmetry != MAP_SYMMETRY_VERTICAL ? game.map.h - 1 - cy : cy;
        for (y = my - r; y <= my + r; y++)
            for (x = mx - r; x <= mx + r; x++)
                if (x >= 0 && y >= 0 && x < game.map.w && y < game.map.h) refresh_art(x, y);
    }
}

/* Drafts and previews use the same terrain planners as the SDL editor. */
static MapRiverCrossings ed_crossings;
static MapRiverCrossing ed_crossing_choices[RIVER_CROSSING_LIMIT];
static MapCrossingJob *ed_crossing_job;
static MapCrossingWarning ed_crossing_warning;
static int ed_crossing_count, ed_crossing_cursor;
static int ed_plan_mode, ed_plan_x, ed_plan_y, ed_plan_dirty;
static int ed_width = 1, ed_banks = 1, ed_crossing_preset, ed_span_style;
static int ed_scatter_style, ed_scatter_density = 45, ed_scatter_spacing = 2;
static int ed_check_pending, ed_confirm_loss;
static unsigned ed_scatter_seed = 1;
static char ed_plan_error[64];
static const char *const ed_crossing_names[] = {"BRIDGE", "FORD", "GAP"};
static const TileType ed_scatter_tiles[] = {TILE_TREE, TILE_ROCK, TILE_RUBBLE};

static int ed_draft_tool(int tool)
{
    return tool == TOOL_PATH || tool == TOOL_RIVER || tool == TOOL_SPAN;
}

static void ed_plan_reset_check(void)
{
    map_crossing_check_cancel(ed_crossing_job);
    ed_crossing_job = NULL;
    ed_check_pending = ed_confirm_loss = 0;
    memset(&ed_crossing_warning, 0, sizeof ed_crossing_warning);
}

static void ed_update_plan(void)
{
    MapWaypoint points[MAP_WAYPOINTS];
    MapWaypoint cursor = {ed_x, ed_y};
    int count = ed_point_count;
    if (!ed_plan_dirty && ed_plan_x == ed_x && ed_plan_y == ed_y) return;
    ed_plan_dirty = 0;
    ed_plan_x = ed_x;
    ed_plan_y = ed_y;
    ed_plan_error[0] = 0;
    ed_plan_reset_check();
    memset(&ed_plan, 0, sizeof ed_plan);
    memcpy(points, ed_points, (size_t)count * sizeof *points);
    if (ed_point_move >= 0) points[ed_point_move] = cursor;
    else if (count < MAP_WAYPOINTS && (points[count - 1].x != ed_x || points[count - 1].y != ed_y))
        points[count++] = cursor;
    if (ed_plan_mode == TOOL_SPAN) {
        ed_plan_changes = map_bridge_plan(&game.map, game.bases, points[0], cursor, ed_width > 1 ? 2 : 1,
                                          ed_span_style & 1, !(ed_span_style & 2), ed_symmetry, ed_world,
                                          &ed_plan, ed_plan_error);
    } else if (ed_plan_mode == TOOL_PATH) {
        ed_plan_changes = map_waypoint_mask(&game.map, points, count, ed_width, ed_symmetry,
                                             &ed_shape_mask, ed_plan_error) ? -1 :
            map_path_plan(&game.map, game.bases, &ed_shape_mask, ed_world, &ed_plan);
    } else {
        ed_plan_changes = map_river_plan(&game.map, game.bases, points, count, ed_width, ed_banks,
                                         ed_symmetry, ed_world, ed_crossing_preset, ed_crossing_choices,
                                         ed_crossing_count, &ed_crossings, &ed_plan, ed_plan_error);
        if (ed_crossing_cursor >= ed_crossings.count) ed_crossing_cursor = 0;
        if (ed_plan_changes > 0) ed_check_pending = 1;
    }
}

static void ed_check_crossings(void)
{
    if (ed_check_pending) {
        uint64_t gaps = 0;
        ed_check_pending = 0;
        for (int i = 0; i < ed_crossings.count; i++)
            if (ed_crossings.sites[i].kind == RIVER_GAP) gaps |= UINT64_C(1) << i;
        if (gaps) {
            ed_crossing_job = map_crossing_check_begin(&game,
                game.map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC,
                ed_plan.tiles, ed_crossings.group, gaps, ed_crossings.available ? TILE_SHALLOW : TILE_ROAD,
                &ed_crossing_warning);
            if (!ed_crossing_job) ed_crossing_warning.unavailable = 1;
        }
    }
    if (ed_crossing_job && map_crossing_check_step(ed_crossing_job, 512)) {
        map_crossing_check_cancel(ed_crossing_job);
        ed_crossing_job = NULL;
        if (ed_crossing_warning.lost || ed_crossing_warning.unavailable) {
            strcpy(ed_note, ed_crossing_warning.lost ? "GAP BLOCKS AN EXISTING ROUTE" : "CROSSING ROUTES COULD NOT BE CHECKED");
            ed_dirty = 1;
        }
    }
}

static void ed_commit_plan(void)
{
    ed_update_plan();
    if (ed_plan_changes <= 0) {
        snprintf(ed_note, sizeof ed_note, "%.39s", ed_plan_error[0] ? ed_plan_error : "NO TERRAIN TO CHANGE");
        return;
    }
    if (ed_check_pending || ed_crossing_job) {
        strcpy(ed_note, "WAIT FOR THE CROSSING ROUTE CHECK");
        return;
    }
    if (!ed_confirm_loss && (ed_crossing_warning.lost || ed_crossing_warning.unavailable)) {
        ed_confirm_loss = 1;
        strcpy(ed_note, ed_crossing_warning.lost ? "ROUTE LOST; APPLY AGAIN TO CONFIRM" :
                                                  "ROUTES UNVERIFIED; APPLY AGAIN");
        return;
    }
    ed_hbegin();
    map_terrain_apply(&game.map, &ed_plan);
    ed_shape_stage = 0;
    ed_saved = 0;
    ed_wait_fire = 1;
    ed_prepare_map();
    strcpy(ed_note, "TERRAIN UPDATED - ONE UNDO STEP");
}

static void ed_draft_point(int tool)
{
    MapWaypoint cursor = {ed_x, ed_y};
    if (ed_shape_stage != ED_TERRAIN_DRAFT) {
        ed_plan_mode = tool;
        ed_shape_stage = ED_TERRAIN_DRAFT;
        ed_point_count = ed_crossing_count = ed_crossing_cursor = 0;
        ed_point_move = -1;
        strcpy(ed_note, tool == TOOL_SPAN ? "FIRE ON OTHER BANK; F5 STYLE" : "FIRE: POINT  F1: APPLY  F2: MOVE");
    } else if (tool == TOOL_SPAN ||
               (ed_point_move < 0 && ed_point_count > 1 &&
                ed_points[ed_point_count - 1].x == ed_x && ed_points[ed_point_count - 1].y == ed_y)) {
        ed_commit_plan();
        ed_wait_fire = 1;
        return;
    }
    if (ed_point_move >= 0) {
        ed_points[ed_point_move] = cursor;
        ed_point_move = -1;
    } else if (ed_point_count == MAP_WAYPOINTS) {
        strcpy(ed_note, "WAYPOINT LIMIT; F1 TO APPLY");
    } else if (!ed_point_count || ed_points[ed_point_count-1].x != ed_x || ed_points[ed_point_count-1].y != ed_y) {
        ed_points[ed_point_count++] = cursor;
    }
    ed_plan_dirty = ed_wait_fire = ed_dirty = 1;
}

static void ed_draft_option(int key)
{
    int tool = ed_tool();
    if (tool == TOOL_SCATTER) {
        if (key == 0x50) ed_scatter_style = (ed_scatter_style + 1) % 3;
        if (key == 0x51) ed_scatter_density = ed_scatter_density == 75 ? 15 : ed_scatter_density + 15;
        if (key == 0x52) ed_scatter_spacing = ed_scatter_spacing % 4 + 1;
        if (key == 0x53) ed_width = ed_width % 4 + 1;
        static const char *const names[] = {"BUSH", "ROCK", "RUBBLE"};
        snprintf(ed_note, sizeof ed_note, "%s %d%%  SPACE %d  RADIUS %d", names[ed_scatter_style],
                 ed_scatter_density, ed_scatter_spacing, ed_width + 1);
        return;
    }
    if (key == 0x50) {
        ed_commit_plan();
        return;
    }
    if (key == 0x51 || key == 0x52) {
        if (ed_plan_mode == TOOL_SPAN) return;
        int at = ed_point_count - 1;
        while (at >= 0 && (ed_points[at].x != ed_x || ed_points[at].y != ed_y)) at--;
        if (at < 0) {
            strcpy(ed_note, "POINT AT A WAYPOINT FIRST");
            return;
        }
        if (key == 0x51) {
            ed_point_move = at;
            strcpy(ed_note, "MOVE CURSOR THEN FIRE TO PLACE");
        } else if (ed_point_count > 1) {
            memmove(&ed_points[at], &ed_points[at+1], (size_t)(ed_point_count-at-1) * sizeof *ed_points);
            ed_point_count--;
            ed_point_move = -1;
            strcpy(ed_note, "WAYPOINT REMOVED");
        }
    } else if (key == 0x53) {
        ed_width = ed_width % 4 + 1;
        snprintf(ed_note, sizeof ed_note, "BRUSH WIDTH %d", ed_width);
    } else if (ed_plan_mode == TOOL_SPAN && key == 0x54) {
        ed_span_style = (ed_span_style + 1) % 4;
        snprintf(ed_note, sizeof ed_note, "%s / %s", ed_span_style & 1 ? "WRECKED" : "INTACT",
                 ed_span_style & 2 ? "NO APPROACHES" : "ROAD APPROACHES");
    } else if (ed_plan_mode == TOOL_RIVER) {
        ed_update_plan();
        if (key == 0x54) {
            ed_crossing_preset = (ed_crossing_preset + 1) % 3;
            snprintf(ed_note, sizeof ed_note, "CROSSING PRESET: %s", ed_crossing_names[ed_crossing_preset]);
        } else if (key == 0x55) {
            ed_banks = !ed_banks;
            strcpy(ed_note, ed_banks ? "SHALLOW BANKS ON" : "SHALLOW BANKS OFF");
        } else if (ed_crossings.available && ed_crossings.count) {
            if (key == 0x56) ed_crossing_cursor = (ed_crossing_cursor + 1) % ed_crossings.count;
            MapRiverCrossing choice = ed_crossings.sites[ed_crossing_cursor];
            if (key == 0x57) {
                int i;
                for (i = 0; i < ed_crossing_count; i++)
                    if (ed_crossing_choices[i].at.x == choice.at.x && ed_crossing_choices[i].at.y == choice.at.y) break;
                if (i == RIVER_CROSSING_LIMIT) return;
                if (i == ed_crossing_count) ed_crossing_count++;
                choice.kind = (choice.kind + 1) % 3;
                ed_crossing_choices[i] = choice;
            }
            snprintf(ed_note, sizeof ed_note, "CROSSING %d/%d (%d,%d) %s", ed_crossing_cursor + 1,
                     ed_crossings.count, choice.at.x, choice.at.y, ed_crossing_names[choice.kind]);
            if (key == 0x56) return;
        }
    }
    ed_plan_dirty = 1;
}


static void ed_paint_tool(int pressed)
{
    Map *m = &game.map;
    int tool = ed_tool();
    if (ed_draft_tool(tool)) {
        if (pressed) ed_draft_point(tool);
        return;
    }
    if (tool == TOOL_SCATTER) {
        if (!pressed) return;
        int changes = map_scatter_plan(m, game.bases, (MapWaypoint){ed_x, ed_y}, ed_width + 1,
                                       ed_scatter_density, ed_scatter_spacing, ed_scatter_tiles[ed_scatter_style],
                                       ed_symmetry, ed_scatter_seed, &ed_plan);
        ed_wait_fire = 1;
        if (changes <= 0) {
            strcpy(ed_note, "NO SCATTER TERRAIN TO CHANGE");
            return;
        }
        ed_hbegin();
        map_terrain_apply(m, &ed_plan);
        ed_scatter_seed++;
        ed_saved = 0;
        ed_prepare_map();
        strcpy(ed_note, "TERRAIN SCATTERED - ONE UNDO STEP");
        return;
    }
    if (tool == TOOL_SHORE) {
        ed_hbegin();
        if (map_shore_paint(m, game.bases, ed_x - 1, ed_y - 1, ed_x + 1, ed_y + 1, 2, ed_symmetry)) {
            ed_saved = 0; ed_check_overlay = 0;
            ed_refresh_area(ed_x, ed_y, 5);
        }
        return;
    }
    if (tool == TOOL_SMOOTH) {
        ed_hbegin();
        if (map_smooth(m, game.bases, ed_x, ed_y, 2, ed_world, ed_symmetry)) {
            ed_saved = 0; ed_check_overlay = 0;
            ed_refresh_area(ed_x, ed_y, 4);
        }
        return;
    }
    if ((tool == TOOL_BRIDGE || tool == TOOL_WRECK) && ed_x >= 0 && ed_y >= 0 && ed_x < m->w && ed_y < m->h &&
        !map_water_depth(m->type[ed_y][ed_x]) && m->type[ed_y][ed_x] != TILE_BRIDGE) {
        strcpy(ed_note, "BRIDGES GO OVER WATER");
        return;
    }
    ed_paint_tile((TileType)ed_brushes[tool].kind);
    if (tool == TOOL_BRIDGE || tool == TOOL_WRECK) ed_refresh_area(ed_x, ed_y, 1);   /* (its run and posts) */
}

static void ed_place(void)
{
    if (ed_inspector) {
        ed_inspect_index = map_object_at(&game.map, ed_x, ed_y);
        ed_wait_fire = 1;
        return;
    }
    Map *m = &game.map;
    int tool = ed_tool(), kind = ed_brushes[tool].kind;
    const StructInfo *info;
    int owner;
    int x, y, k, old_count = m->num_st, result;
    if (ed_shape_stage == ED_TERRAIN_DRAFT) {
        ed_draft_point(ed_plan_mode);
        return;
    }
    if (ed_shape_stage) {
        ed_shape_apply();
        return;
    }
    if (ed_mark) {
        ed_copy_finish();
        return;
    }
    if (ed_paste) {
        ed_paste_apply();
        return;
    }
    if (tool < TERRAIN_BRUSHES) {
        ed_paint_tool(1);
        return;
    }
    if (ed_symmetry) {
        char error[64];
        ed_hbegin();
        if (map_edit_stamp(m, game.bases, ed_x, ed_y, 1, 0, kind, ed_symmetry, error))
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
        else {
            ed_saved = 0;
            ed_prepare_map();
        }
        return;
    }
    owner = map_editor_owner(m, game.bases, kind, ed_x, ed_y);
    if (owner < 0) { strcpy(ed_note, "PLACE INSIDE A TEAM AREA"); return; }
    if (m->custom_bases && (kind == ST_GARAGE || kind == ST_FLAGHOUSE)) {
        if (kind == ST_GARAGE && map_custom_count(m, owner, kind) >= m->players / 2) {
            strcpy(ed_note, "THIS TEAM HAS ALL ITS GARAGES");
            return;
        }
        if (kind == ST_FLAGHOUSE && (!map_mode_has_flags(m->mode) || map_custom_count(m, owner, kind))) {
            strcpy(ed_note, "FLAG BASE UNAVAILABLE");
            return;
        }
    }
    info = &struct_info[kind];
    if (ed_x <= 0 || ed_y <= 0 || ed_x + info->w >= m->w || ed_y + info->h >= m->h) {
        strcpy(ed_note, "THE OBJECT NEEDS MORE ROOM");
        return;
    }
    for (k = 0; k < 2 && !m->arena && !m->custom_bases; k++) {
        const Base *base = &game.bases[k];
        int overlaps = game.bases[0].num_garages == 1 && game.bases[1].num_garages == 1 ?
            ed_x <= base->spawn_tx && ed_x + info->w > base->spawn_tx &&
            ed_y <= base->spawn_ty + 2 && ed_y + info->h > base->spawn_ty + 2 :
            ed_x + info->w > base->x0 - 2 && ed_x < base->x1 + 3 &&
            ed_y + info->h > base->y0 - 2 && ed_y < base->y1 + 7;
        if (overlaps) { strcpy(ed_note, "KEEP THE BASE EXIT CLEAR"); return; }
    }
    for (y = ed_y; y < ed_y + info->h; y++)
        for (x = ed_x; x < ed_x + info->w; x++)
            if (m->sid[y][x] || m->type[y][x] == TILE_WATER || m->type[y][x] == TILE_CRATER || m->type[y][x] == TILE_ROCK ||
                m->type[y][x] == TILE_WALL || (!m->custom_bases && in_a_base(x, y)) || ed_spawn_tile(x, y)) {
                strcpy(ed_note, "SOMETHING IS IN THE WAY");
                return;
            }
    ed_hbegin();
    /* Reuse a deleted slot without moving the map's other structure IDs. */
    for (k = 0; k < old_count && m->st[k].type != ST_NONE; k++) {}
    m->num_st = k;
    result = map_place_structure(m, (StructType)kind, ed_x, ed_y, owner);
    if (m->num_st < old_count) m->num_st = old_count;
    if (result < 0) { strcpy(ed_note, "THE MAP IS FULL"); return; }
    for (y = ed_y; y < ed_y + info->h; y++)
        for (x = ed_x; x < ed_x + info->w; x++) refresh_art(x, y);
    ed_note[0] = 0;
    ed_saved = 0; ed_check_overlay = 0;
}

static int on_map(int x, int y)
{
    return x >= 0 && x < EDITOR_WIDTH && y >= TOP && y < EDITOR_BOTTOM;
}

static void ed_hover(int x, int y)
{
    ed_x = (cam_x + x * TILE_SIZE / ed_ts()) / TILE_SIZE;
    ed_y = (cam_y + (y - TOP) * TILE_SIZE / ed_ts()) / TILE_SIZE;
}

static void ed_toggle_zoom(void)
{
    ed_zoom = !ed_zoom;
    ed_zoom_x = ed_x;
    ed_zoom_y = ed_y;
    ed_zoom_new = ed_dirty = 1;
    ed_next_move = 0;
    editor_cancel_mouse();
    local_draw = net_ms();
}

static void ed_zoom_jump(void)
{
    ed_x = ed_zoom_x;
    ed_y = ed_zoom_y;
    ed_center();
    ed_wait_fire = 1;
    ed_toggle_zoom();
}

static void ed_render_zoom(void)
{
    static UBYTE pixels[DEPTH][OVERVIEW_SIZE][OVERVIEW_SIZE / 8];
    const Map *m = &game.map;
    static const UBYTE pens[] = {
        [TILE_SAND] = GOLD, [TILE_ROAD] = 4, [TILE_WATER] = 7, [TILE_SHALLOW] = 7, [TILE_ICE] = WHITE, [TILE_OIL] = INK, [TILE_CRATER] = INK, [TILE_ROCK] = 5,
        [TILE_TREE] = 14, [TILE_CANOPY] = 14, [TILE_BUILDING] = 3, [TILE_WALL] = WHITE,
        [TILE_RUBBLE] = 5
    };
    int x, y, plane;
    if (ed_zoom_new) {
        memset(pixels, 0, sizeof pixels);
        for (y = 0; y < OVERVIEW_SIZE; y++)
            for (x = 0; x < OVERVIEW_SIZE; x++) {
                unsigned tile = m->type[y * m->h / OVERVIEW_SIZE][x * m->w / OVERVIEW_SIZE];
                unsigned pen = tile < sizeof pens && pens[tile] ? pens[tile] : TRACK;
                for (plane = 0; plane < DEPTH; plane++)
                    if (pen & (1 << plane)) pixels[plane][y][x / 8] |= 0x80 >> (x & 7);
            }
        ed_zoom_new = 0;
    }
    editor_menu_begin();
    local_center(WIDTH / 2, 32, GOLD, ed_zoom == 2 ? "SET TEAM AREAS" : "MAP OVERVIEW");
    if (ed_zoom == 2) {
        inset(8, 54, 65, 18, ed_area_team == 0 ? GOLD : TRACK);
        inset(8, 76, 65, 18, ed_area_team == 1 ? GOLD : TRACK);
        label(15, 66, TEAM_ONE, "TEAM 1");
        label(15, 88, TEAM_TWO, "TEAM 2");
    }
    WaitBlit();
    for (plane = 0; plane < DEPTH; plane++)
        for (y = 0; y < OVERVIEW_SIZE; y++)
            memcpy(frame->Planes[plane] + (OVERVIEW_Y + y) * frame->BytesPerRow + OVERVIEW_X / 8,
                   pixels[plane][y], sizeof pixels[plane][y]);
    for (plane = 0; plane < 2 && m->custom_bases; plane++) {
        const Base *b = ed_area.active && ed_area.team == plane ? &ed_area.bounds : &game.bases[plane];
        int l = OVERVIEW_X + b->x0 * OVERVIEW_SIZE / m->w;
        int r = OVERVIEW_X + b->x1 * OVERVIEW_SIZE / m->w;
        int t = OVERVIEW_Y + b->y0 * OVERVIEW_SIZE / m->h;
        int y2 = OVERVIEW_Y + b->y1 * OVERVIEW_SIZE / m->h;
        int pen = plane == TEAM_PLAYER ? TEAM_ONE : TEAM_TWO;
        fill(pen, l, t, r, t); fill(pen, l, y2, r, y2);
        fill(pen, l, t, l, y2); fill(pen, r, t, r, y2);
        if (ed_zoom == 2) {
            fill(pen, l - 1, t - 1, l + 2, t + 2); fill(pen, r - 1, t - 1, r + 2, t + 2);
            fill(pen, l - 1, y2 - 1, l + 2, y2 + 2); fill(pen, r - 1, y2 - 1, r + 2, y2 + 2);
        }
    }
    x = OVERVIEW_X + ed_zoom_x * OVERVIEW_SIZE / m->w;
    y = OVERVIEW_Y + ed_zoom_y * OVERVIEW_SIZE / m->h;
    if (!ed_area.active || ed_area_keyboard) {
        fill(INK, x - 4, y - 1, x + 4, y + 1);
        fill(INK, x - 1, y - 4, x + 1, y + 4);
        fill(WHITE, x - 3, y, x + 3, y);
        fill(WHITE, x, y - 3, x, y + 3);
    }
    local_center(WIDTH / 2, 224, WHITE, ed_zoom == 1 ? "CLICK OR FIRE TO JUMP" : "DRAG AREA OR EDGE TO RESIZE");
    local_center(WIDTH / 2, 241, GOLD, ed_zoom == 1 ? "F7 / MINE / ESC BACK" :
                 ed_note[0] ? ed_note : "TAB TEAM  FIRE APPLY  ESC BACK");
    editor_menu_present();
}

static int ed_can_jump(void)
{
    return ed_check.count && map_issue_has_location(&game.map, &ed_check.issues[ed_check_row]);
}

static void ed_select_issue(int row)
{
    if (!ed_check.count) return;
    ed_check_row = row < 0 ? 0 : row >= ed_check.count ? ed_check.count - 1 : row;
    if (ed_check_row < ed_check_scroll) ed_check_scroll = ed_check_row;
    if (ed_check_row >= ed_check_scroll + MAP_CHECK_ROWS) ed_check_scroll = ed_check_row - MAP_CHECK_ROWS + 1;
    ed_dirty = 1;
}

static void ed_jump_issue(void)
{
    const MapIssue *issue = &ed_check.issues[ed_check_row];
    if (!ed_can_jump()) return;
    ed_x = issue->x;
    ed_y = issue->y;
    ed_center();
    editor_toggle_menu();
    ed_menu = 0;
    strcpy(ed_note, issue->text);
}

static void ed_render_check(void)
{
    enum { X = 112, Y = 41, S = 96 };
    static UBYTE preview[DEPTH][S][S / 8];
    const Map *m = &game.map;
    int x, y, i;
    memset(preview, 0, sizeof preview);
    for (y = 0; y < S; y++)
        for (x = 0; x < S; x++) {
            unsigned mask = 0;
            int tx = x * m->w / S, ty = y * m->h / S, sx, sy, plane, pen;
            int tx2 = ((x + 1) * m->w + S - 1) / S, ty2 = ((y + 1) * m->h + S - 1) / S;
            for (sy = ty; sy < ty2; sy++)
                for (sx = tx; sx < tx2; sx++) mask |= ed_check.route[sy][sx];
            if (!(mask & 3) && ((x + y) & 1)) mask = 0;
            pen = (mask & 5) && (mask & 10) ? WHITE : mask & 5 ? TEAM_ONE : mask & 10 ? TEAM_TWO :
                  m->type[ty][tx] == TILE_WATER ? 7 :
                  m->type[ty][tx] == TILE_ROAD ? 4 : (tile_info[m->type[ty][tx]].flags & TF_SOLID) ? 5 : TRACK;
            for (plane = 0; plane < DEPTH; plane++)
                if (pen & (1 << plane)) preview[plane][y][x / 8] |= 0x80 >> (x & 7);
        }
    editor_menu_begin();
    label(19, 28, GOLD, "VALIDATE MAP");
    label(16, 63, TEAM_ONE, "TEAM 1");
    label(16, 78, TEAM_TWO, "TEAM 2");
    label(16, 100, WHITE, "DOTTED");
    label(16, 114, WHITE, "BREACH");
    label(220, 64, GOLD, ed_check.errors ? "BLOCKED" : ed_check.count ? "WARNINGS" : "CLEAR");
    for (int side = 0; side < 2; side++) if (ed_check.metric_count[side]) {
        char distance[16]; const MapRouteMetric *metric = &ed_check.metrics[side][0];
        if (metric->distance < 0) snprintf(distance,sizeof distance,"NO ROUTE");
        else snprintf(distance,sizeof distance,"%u T%s",(unsigned)metric->distance,metric->breach?" B":"");
        label(220, 94 + side * 14, side ? TEAM_TWO : TEAM_ONE, distance);
    }
    WaitBlit();
    for (i = 0; i < DEPTH; i++)
        for (y = 0; y < S; y++)
            memcpy(frame->Planes[i] + (Y + y) * frame->BytesPerRow + X / 8, preview[i][y], S / 8);
    for (i = 0; i < ed_check.count; i++) {
        const MapIssue *p = &ed_check.issues[i];
        if (map_issue_has_location(m, p)) {
            x = X + p->x * S / m->w; y = Y + p->y * S / m->h;
            fill(INK, x - 2, y - 2, x + 2, y + 2);
            fill(i == ed_check_row ? GOLD : WHITE, x - 1, y - 1, x + 1, y + 1);
        }
    }
    for (i = ed_check_scroll; i < ed_check.count && i < ed_check_scroll + MAP_CHECK_ROWS; i++) {
        int top = CHECK_TOP + CHECK_ROW_H * (i - ed_check_scroll);
        if (i == ed_check_row) fill(INK, 13, top, 305, top + CHECK_ROW_H - 1);
        label(16, top + 9, i < ed_check.errors ? GOLD : WHITE, ed_check.issues[i].text);
    }
    menu_option_row(0, 16, 127, 242, "", NULL);
    label(23, 242, ed_can_jump() ? GOLD : 5, "JUMP TO ISSUE");
    menu_option_row(0, 245, 303, 242, "BACK", NULL);
    inset(131, CHECK_BUTTON_TOP, 108, 14, TRACK);
    label(135, 242, GOLD, ed_check_overlay ? "< ROUTES ON >" : "< ROUTES OFF>");
    editor_menu_present();
}

static void ed_start_area(int x, int y)
{
    int team, radius = (3 * game.map.w + OVERVIEW_SIZE - 1) / OVERVIEW_SIZE;
    for (team = 0; team < 2; team++) {
        const Base *b = &game.bases[team];
        if (x >= b->x0 - radius && y >= b->y0 - radius && x <= b->x1 + radius && y <= b->y1 + radius) {
            ed_area_team = team;
            break;
        }
    }
    map_area_start(&ed_area, game.bases, ed_area_team, x, y, radius);
    ed_note[0] = 0;
}

static void ed_finish_area(void)
{
    ed_hflush();
    ed_hbegin();
    int changed = map_area_finish(&ed_area, &game.map, game.bases);
    if (changed > 0) {
        map_editor_update_turrets(&game.map, game.bases);
        ed_saved = 0; ed_check_overlay = 0;
        strcpy(ed_note, "TEAM AREA UPDATED");
    }
    if (changed < 0) strcpy(ed_note, "AREA CONFLICT OR GARAGE / FLAG OUTSIDE");
    ed_area_keyboard = 0;
}

enum { ED_DETAILS_DONE = 7, ED_DETAILS_ROWS = 8 };
static const int details_y[] = {28, 51, 91, 114, 137, 160, 183, 206};
static char *ed_detail_field(int row, size_t *cap)
{
    MapDetails *d = &game.map.details;
    switch (row) {
    case 0: *cap = 41; return ed_name;
    case 1: *cap = sizeof d->description; return d->description;
    case 2: *cap = sizeof d->author; return d->author;
    case 3: *cap = sizeof d->contact; return d->contact;
    case 4: *cap = sizeof d->next_map; return d->next_map;
    case 5: *cap = sizeof d->next_loss; return d->next_loss;
    default: *cap = sizeof d->next_objective; return d->next_objective;
    }
}

static void ed_detail_choose(int row)
{
    size_t cap;
    if (ed_detail_edit >= 0) {
        char *field = ed_detail_field(ed_detail_edit, &cap);
        if (strcmp(field, ed_detail_draft)) {
            ed_hflush();
            ed_hbegin();
            snprintf(field, cap, "%s", ed_detail_draft);
            ed_saved = 0;
            ed_check_overlay = 0;
        }
        ed_detail_edit = -1;
    } else if (row == ED_DETAILS_DONE) {
        ed_details = 0;
        ed_wait_fire = 1;
    } else {
        ed_detail_edit = row;
        snprintf(ed_detail_draft, sizeof ed_detail_draft, "%s", ed_detail_field(row, &cap));
    }
    ed_dirty = 1;
}

static void ed_render_details(void)
{
    static const char *const names[] = { "NAME", "BRIEFING", "AUTHOR", "CONTACT", "WIN: MAP FILENAME", "LOSS: MAP FILENAME", "OBJECTIVE: TRIGGER # THEN MAP" };
    int i;
    editor_menu_begin();
    label(18, 20, GOLD, "MAP DETAILS");
    for (i = 0; i < ED_DETAILS_DONE; i++) {
        size_t cap, len;
        int y = details_y[i], lines = i == 1 ? 2 : 1, line;
        const char *value = i == ed_detail_edit ? ed_detail_draft : ed_detail_field(i, &cap);
        len = strlen(value);
        if (i == ed_detail_edit && len > (size_t)(lines * 35)) value += len - lines * 35;
        inset(14, y, 292, details_y[i + 1] - y - 3, i == ed_detail_row ? GOLD : TRACK);
        label(20, y + 10, i == ed_detail_row ? GOLD : WHITE, names[i]);
        for (line = 0; line < lines && *value; line++) {
            char chunk[36];
            size_t n = strlen(value);
            if (n > sizeof chunk - 1) n = sizeof chunk - 1;
            memcpy(chunk, value, n); chunk[n] = 0;
            label(20, y + 18 + 10 * line, WHITE, chunk);
            value += n;
        }
    }
    inset(14, details_y[ED_DETAILS_DONE], 292, 17, ed_detail_row == ED_DETAILS_DONE ? GOLD : TRACK);
    label(20, 218, WHITE, ed_detail_edit >= 0 ? "APPLY FIELD" : "DONE");
    label(16, 237, WHITE, ed_detail_edit >= 0 ? "ENTER APPLY   ESC CANCEL" : "CONTACT IS PUBLIC WHEN UPLOADED");
    editor_menu_present();
}


/* ---- Triggers page: zones and triggers, each as its map file line, edited as text ---- */
enum { TRIG_ROW_ZONE, TRIG_ROW_TRIGGER, TRIG_ROW_ADD, TRIG_ROW_ADD_ZONE, TRIG_ROW_DONE };
static int ed_trig_row_kind(int row, int *index)
{
    int i, n = 0;
    for (i = 0; i < MAP_ZONES; i++)
        if (game.map.zones[i].used && n++ == row) { *index = i; return TRIG_ROW_ZONE; }
    if (row - n < game.map.num_triggers) { *index = row - n; return TRIG_ROW_TRIGGER; }
    row -= n + game.map.num_triggers;
    *index = -1;
    return row == 0 ? TRIG_ROW_ADD : row == 1 ? TRIG_ROW_ADD_ZONE : TRIG_ROW_DONE;
}
static int ed_trig_rows(void)
{
    int i, n = 3 + game.map.num_triggers;
    for (i = 0; i < MAP_ZONES; i++) n += game.map.zones[i].used;
    return n;
}
static void ed_trig_text(int row, char *out, size_t cap)
{
    int index, kind = ed_trig_row_kind(row, &index);
    char line[96];
    if (kind == TRIG_ROW_ZONE) {
        const MapZone *z = &game.map.zones[index];
        snprintf(out, cap, "ZONE %d: %d %d %d %d", index + 1, z->x, z->y, z->w, z->h);
    } else if (kind == TRIG_ROW_TRIGGER) {
        mapfile_trigger_line(&game.map.triggers[index], line, sizeof line);
        snprintf(out, cap, "%d: %s", index + 1, line);
    } else snprintf(out, cap, "%s", kind == TRIG_ROW_ADD ? "ADD TRIGGER" : kind == TRIG_ROW_ADD_ZONE ? "ADD ZONE AT THE CURSOR" : "DONE");
}
static void ed_render_triggers(void)
{
    int rows = ed_trig_rows(), first = ed_trig_row >= 10 ? ed_trig_row - 9 : 0, i;
    editor_menu_begin();
    label(18, 23, GOLD, "TRIGGERS AND ZONES");
    for (i = first; i < rows && i < first + 10; i++) {
        char text[96], shown[38];
        int y = 40 + (i - first) * 16;
        ed_trig_text(i, text, sizeof text);
        snprintf(shown, sizeof shown, "%.37s", text);
        inset(14, y, 292, 14, i == ed_trig_row ? GOLD : TRACK);
        label(20, y + 10, i == ed_trig_row ? GOLD : WHITE, shown);
    }
    if (ed_trig_edit) {
        size_t n = strlen(ed_trig_draft);
        inset(14, 205, 292, 14, GOLD);
        label(20, 215, WHITE, n > 36 ? ed_trig_draft + n - 36 : ed_trig_draft);
    }
    label(16, 237, ed_note[0] ? GOLD : WHITE, ed_note[0] ? ed_note
          : ed_trig_edit ? "ENTER READ IT   ESC CANCEL" : "FIRE EDIT   DEL REMOVE   ESC BACK");
    editor_menu_present();
}
static void ed_trig_choose(void)
{
    int index, kind = ed_trig_row_kind(ed_trig_row, &index), i;
    char text[96];
    ed_note[0] = 0;
    if (kind == TRIG_ROW_DONE) { ed_trig = 0; ed_wait_fire = 1; return; }
    if (kind == TRIG_ROW_ADD_ZONE) {
        for (i = 0; i < MAP_ZONES && game.map.zones[i].used; i++) {}
        if (i == MAP_ZONES) { strcpy(ed_note, "ALL 16 ZONES ARE USED"); return; }
        ed_hbegin();
        game.map.zones[i] = (MapZone){1, (uint8_t)(ed_x > 2 ? ed_x - 2 : 1), (uint8_t)(ed_y > 2 ? ed_y - 2 : 1), 5, 5};
        ed_saved = 0;
        snprintf(ed_note, sizeof ed_note, "ZONE %d: 5 X 5 AT THE CURSOR", i + 1);
        return;
    }
    if (kind == TRIG_ROW_ADD) {
        if (game.map.num_triggers >= MAP_TRIGGERS) { strcpy(ed_note, "ALL 32 TRIGGERS ARE USED"); return; }
        ed_hbegin();
        mapfile_trigger_read(&game.map.triggers[game.map.num_triggers], "time 10 -> message any New trigger");
        game.map.num_triggers++;
        ed_saved = 0;
        ed_trig_row = ed_trig_rows() - 4;
        kind = ed_trig_row_kind(ed_trig_row, &index);
    }
    ed_trig_text(ed_trig_row, text, sizeof text);
    {   /* the line without its number: what's edited */
        const char *body = strchr(text, ':');
        snprintf(ed_trig_draft, sizeof ed_trig_draft, "%s", body ? body + 2 : text);
    }
    ed_trig_edit = 1;
}
static void ed_trig_commit(void)
{
    int index, kind = ed_trig_row_kind(ed_trig_row, &index);
    if (kind == TRIG_ROW_TRIGGER) {
        MapTrigger t;
        if (mapfile_trigger_read(&t, ed_trig_draft)) { strcpy(ed_note, "CAN'T READ THAT TRIGGER"); return; }
        ed_hbegin();
        game.map.triggers[index] = t;
        strcpy(ed_note, "TRIGGER SET");
    } else if (kind == TRIG_ROW_ZONE) {
        int x, y, w, h;
        if (sscanf(ed_trig_draft, "%d %d %d %d", &x, &y, &w, &h) != 4 || x < 1 || y < 1 || w < 1 || h < 1 ||
            x + w >= game.map.w || y + h >= game.map.h) { strcpy(ed_note, "ZONE: X Y WIDTH HEIGHT, ON THE MAP"); return; }
        ed_hbegin();
        game.map.zones[index] = (MapZone){1, (uint8_t)x, (uint8_t)y, (uint8_t)w, (uint8_t)h};
        strcpy(ed_note, "ZONE SET");
    }
    ed_saved = 0;
    ed_trig_edit = 0;
}
static void ed_trig_delete(void)
{
    int index, kind = ed_trig_row_kind(ed_trig_row, &index), i;
    if (kind == TRIG_ROW_ZONE) {
        ed_hbegin();
        game.map.zones[index].used = 0;
    } else if (kind == TRIG_ROW_TRIGGER) {
        ed_hbegin();
        for (i = index; i + 1 < game.map.num_triggers; i++) game.map.triggers[i] = game.map.triggers[i + 1];
        game.map.num_triggers--;
        map_campaign_trigger_removed(&game.map.details, index + 1);
        for (i = 0; i < game.map.num_triggers; i++)   /* ("after" numbers: those past it move down one) */
            if (game.map.triggers[i].cond == TRIG_AFTER && game.map.triggers[i].cval > index + 1) game.map.triggers[i].cval--;
    } else return;
    ed_saved = 0;
    if (ed_trig_row >= ed_trig_rows()) ed_trig_row = ed_trig_rows() - 1;
    strcpy(ed_note, "REMOVED");
}
static int ed_trig_key(UWORD code, UWORD qualifier)    /* raw keys on the Triggers page */
{
    if (!ed_trig_edit) {
        if (code == 0x46) { ed_trig_delete(); ed_dirty = 1; return 1; }   /* DEL */
        return 0;
    }
    if (code == 0x44 || code == 0x43) ed_trig_commit();
    else if (code == 0x45) ed_trig_edit = 0;
    else {
        size_t n = strlen(ed_trig_draft);
        if (code == 0x41 && n) ed_trig_draft[n - 1] = 0;
        else if (KeymapBase && n + 1 < sizeof ed_trig_draft) {
            struct InputEvent event = {0};
            char raw[8];
            event.ie_Class = IECLASS_RAWKEY;
            event.ie_Code = code;
            event.ie_Qualifier = qualifier;
            if (MapRawKey(&event, (STRPTR)raw, sizeof raw, NULL) == 1 && raw[0] >= ' ' && raw[0] <= '~') {
                ed_trig_draft[n] = raw[0];
                ed_trig_draft[n + 1] = 0;
            }
        }
    }
    ed_dirty = 1;
    return 1;
}

int editor_text_input(UWORD code, UWORD qualifier)
{
    if (ed_naming)
        return ed_library_text(code, qualifier);
    if (ed_trig)
        return ed_trig_key(code, qualifier);
    if (!ed_details || ed_detail_edit < 0) return 0;
    if (code == 0x44 || code == 0x43) ed_detail_choose(ed_detail_edit);
    else if (code == 0x45) ed_detail_edit = -1;
    else {
        size_t n = strlen(ed_detail_draft), cap;
        ed_detail_field(ed_detail_edit, &cap);
        if (code == 0x41 && n) ed_detail_draft[n - 1] = 0;
        else if (KeymapBase && n + 1 < cap) {
            struct InputEvent event = {0};
            char raw[8];
            event.ie_Class = IECLASS_RAWKEY;
            event.ie_Code = code;
            event.ie_Qualifier = qualifier;
            if (MapRawKey(&event, raw, sizeof raw, NULL) == 1 && raw[0] >= ' ' && raw[0] <= '~') {
                ed_detail_draft[n] = raw[0];
                ed_detail_draft[n + 1] = 0;
            }
        }
    }
    ed_dirty = 1;
    return 1;
}

static void ed_inspector_mouse(ULONG type, UWORD code, int x, int y) {
    if (type == IDCMP_MOUSEBUTTONS) {
        if (code == SELECTDOWN && x >= 245 && x < 315 && y >= 185 && y < 202) {
            editor_toggle_menu();
            return;
        }
        if (code == SELECTDOWN && x >= 247 && x < 314 && y >= 205 && y < 221) {
            ed_x = (x - 247) * game.map.w / 67;
            ed_y = (y - 205) * game.map.h / 16;
            ed_center();
            return;
        }
        if (code == MENUDOWN && on_map(x, y)) {
            panning = 1;
            pan_x = x;
            pan_y = y;
        } else if (code == MENUUP)
            panning = 0;
        else if (code == SELECTDOWN && on_map(x, y) && !panning) {
            ed_hover(x, y);
            ed_inspect_index = map_object_at(&game.map, ed_x, ed_y);
        }
    } else if (type == IDCMP_MOUSEMOVE) {
        if (panning) {
            cam_x -= (x - pan_x) * 16 / ed_ts();
            cam_y -= (y - pan_y) * 16 / ed_ts();
            pan_x = x;
            pan_y = y;
            ed_clamp_camera();
        } else if (on_map(x, y))
            ed_hover(x, y);
    }
    ed_dirty = 1;
}
void editor_mouse(ULONG type, UWORD code, int x, int y)
{
    if (ed_recover) return;
    if (ed_inspector) {
        ed_inspector_mouse(type, code, x, y);
        return;
    }
    if (ed_library || ed_naming) {
        if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            if (ed_naming) {
                if (y >= 156 && y < 183)
                    ed_library_input(x < 160 ? IN_FIRE : IN_MINE);
            } else if (ed_library_confirm) {
                if (y >= 135 && y < 160) {
                    ed_library_yes = x < 160;
                    ed_library_input(IN_FIRE);
                }
            } else if (y >= 213) {
                ed_library_input(x < 112 ? IN_LEFT : x < 218 ? IN_RIGHT : IN_MINE);
            } else if (x >= 16 && x < 186 && y >= 54 && y < 174) {
                int row = ed_library_row / 6 * 6 + (y - 54) / 20;
                if (row < ed_library_count) {
                    ed_library_row = row;
                    ed_library_input(IN_FIRE);
                }
            }
        }
        ed_dirty = 1;
        return;
    }
    if (private_open) {
        amiga_account_cancel(&private_library.job);
        private_open = 0;
        ed_dirty = 1;
        return;
    }
    if (ed_checking) {
        if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            if (y >= CHECK_BUTTON_TOP && y <= 246) {
                if (x >= 16 && x <= 127) ed_jump_issue();
                else if (x >= 245 && x <= 303) editor_toggle_menu();
                else if (x >= 131 && x <= 239) { ed_check_overlay = !ed_check_overlay; ed_dirty = 1; }
            } else if (x >= 13 && x <= 305 && y >= CHECK_TOP && y < CHECK_TOP + CHECK_ROW_H * MAP_CHECK_ROWS) {
                int hit = ed_check_scroll + (y - CHECK_TOP) / CHECK_ROW_H;
                if (hit < ed_check.count) ed_select_issue(hit);
            }
        }
        return;
    }
    if (ed_trig) {                                       /* a click on a row: that one, chosen */
        if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN && !ed_trig_edit && x >= 14 && x < 306 && y >= 40 && y < 200) {
            int first = ed_trig_row >= 10 ? ed_trig_row - 9 : 0, row = first + (y - 40) / 16;
            if (row < ed_trig_rows()) { ed_trig_row = row; ed_trig_choose(); ed_dirty = 1; }
        }
        return;
    }
    if (ed_details) {
        if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN && x >= 14 && x < 306 && y >= details_y[0] && y < 221) {
            int row = ED_DETAILS_DONE;
            while (y < details_y[row]) row--;
            if (ed_detail_edit < 0 || row == ED_DETAILS_DONE) { ed_detail_row = row; ed_detail_choose(row); }
        }
        return;
    }
    if (ed_zoom) {
        int hit = x >= OVERVIEW_X && x < OVERVIEW_X + OVERVIEW_SIZE && y >= OVERVIEW_Y && y < OVERVIEW_Y + OVERVIEW_SIZE;
        int tx = (x - OVERVIEW_X) * game.map.w / OVERVIEW_SIZE, ty = (y - OVERVIEW_Y) * game.map.h / OVERVIEW_SIZE;
        if (ed_zoom == 2 && ed_area.active && !ed_area_keyboard) {
            map_area_move(&ed_area, &game.map, tx, ty);
            if (type == IDCMP_MOUSEBUTTONS && code == SELECTUP) ed_finish_area();
            ed_dirty = 1;
        } else if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            if (ed_zoom == 2 && !ed_area.active && x >= 8 && x < 73 && y >= 54 && y < 94) {
                ed_area_team = y >= 76;
                ed_dirty = 1;
            } else if (ed_zoom == 2 && hit && !ed_area.active) {
                ed_start_area(tx, ty);
                ed_dirty = 1;
            } else if (ed_zoom == 1 && hit) {
                ed_zoom_x = tx; ed_zoom_y = ty;
                ed_zoom_jump();
            }
        }
        return;
    }
    if (ed_menu) {
        int spacing = (ed_page == ED_BOTS || ed_page == ED_ANALYSIS) ? 20 : ed_rows[ed_page] >= 9 ? 19 : 24;
        int row = (y - ((ed_page == ED_BOTS || ed_page == ED_ANALYSIS) ? 96 : 44)) / spacing + ed_first_row();
        if (type != IDCMP_MOUSEBUTTONS || code != SELECTDOWN || x < 20 || x >= 300) return;
        if (ed_confirm >= 0) {
            if (y >= 123 && y < 141) { ed_yes = x >= 160; ed_select = 1; }
        } else if (y >= ((ed_page == ED_BOTS || ed_page == ED_ANALYSIS) ? 96 : 44) &&
                   row < ed_rows[ed_page] && ed_menu_row_enabled(row)) {
            ed_row = row;
            ed_select = 1;
        }
        return;
    }
    if (type == IDCMP_MOUSEBUTTONS && code == SELECTDOWN && x >= 247 && x < 314 && y >= 205 && y < 221) {
        ed_x = (x - 247) * game.map.w / 67;
        ed_y = (y - 205) * game.map.h / 16;
        ed_center();
        ed_dirty = 1;
        return;
    }
    if (type == IDCMP_MOUSEMOVE) {
        if (panning) {
            int dx = x - pan_x, dy = y - pan_y;
            pan_distance += abs(dx) + abs(dy);
            if (pan_distance >= 3) {
                cam_x -= dx * TILE_SIZE / ed_ts();
                cam_y -= dy * TILE_SIZE / ed_ts();
                ed_clamp_camera();
                pan_x = x;
                pan_y = y;
            }
        }
        if (on_map(x, y)) {
            int old_x = ed_x, old_y = ed_y, target_x, target_y;
            ed_hover(x, y);
            target_x = ed_x;
            target_y = ed_y;
            if (painting && !panning) {
                ed_x = old_x; ed_y = old_y;
                while (ed_x != target_x || ed_y != target_y) {
                    ed_x += (target_x > ed_x) - (target_x < ed_x);
                    ed_y += (target_y > ed_y) - (target_y < ed_y);
                    ed_paint_tool(0);
                }
            }
        }
    } else if (code == MENUDOWN && on_map(x, y)) {
        panning = 1; pan_x = x; pan_y = y; pan_distance = 0;
    } else if (code == MENUUP) {
        if (panning && pan_distance < 3 && abs(x - pan_x) + abs(y - pan_y) < 3 && on_map(x, y)) {
            ed_hover(x, y);
            ed_paint_tile(TILE_SAND);
        }
        panning = 0;
    } else if (code == SELECTDOWN) {
        if (x >= 0 && x < WIDTH && y >= 236 && y < 253) {
            int button = 0;
            while (x >= bar_edge[button + 1]) button++;
            if (button == BAR_MAP) ed_toggle_zoom();
            else if (button == BAR_AREA) {
                if (game.map.custom_bases) { ed_toggle_zoom(); ed_zoom = 2; ed_note[0] = 0; }
                else strcpy(ed_note, "IMPORTED MAP AREAS ARE FIXED");
            } else if (button == BAR_TIME) ed_show_time ^= 1;
            else if (button == BAR_WEATHER) {
                if (ed_weather_allowed()) ed_show_weather ^= 1;
            }
            else { ed_details = ed_dirty = 1; ed_detail_row = 0; }
        }
        else if (on_map(x, y) && !panning) {
            ed_hover(x, y);
            painting = ed_tool() < TERRAIN_BRUSHES && !ed_draft_tool(ed_tool()) && ed_tool() != TOOL_SCATTER && !ed_mark && !ed_paste && !ed_shape_stage;
            ed_place();
        } else if (x >= EDITOR_WIDTH && y >= TOP && y < EDITOR_BOTTOM) {
            if (y < 34) {
                if (x < 260 || x >= 300) ed_switch_category(x < 260 ? -1 : 1);
            } else if (y < BRUSH_TOP) ed_scroll_brushes(-BRUSH_VISIBLE);
            else if (y >= BRUSH_TOP + BRUSH_VISIBLE * BRUSH_ROW) ed_scroll_brushes(BRUSH_VISIBLE);
            else {
                uint8_t list[sizeof base_tools];
                int row = ed_first_brush + (y - BRUSH_TOP) / BRUSH_ROW;
                if (row < ed_tools(list)) ed_select_brush(row);
            }
        }
    } else if (code == SELECTUP) {
        painting = 0;
        ed_hflush();
    }
}

int editor_time_preview(void) { return ed_show_time ? game.map.time : TIME_DAY; }

void editor_raw_key(UWORD code) { ed_pressed[code & 0x7f] = 1; }

void editor_wheel(int x, int y, int delta)
{
    if (ed_inspector) {
        static const int order[] = {1, 0, 2};
        int i = 0;
        while (order[i] != ed_canvas_zoom)
            i++;
        i += delta > 0 ? 1 : -1;
        if (i < 0)
            i = 0;
        if (i > 2)
            i = 2;
        ed_canvas_zoom = order[i];
        ed_center();
        ed_dirty = 1;
        return;
    }
    if (ed_checking) ed_select_issue(ed_check_row + delta);
    else if (!ed_details && !ed_menu && !ed_zoom && x >= EDITOR_WIDTH && y >= TOP && y < EDITOR_BOTTOM) ed_scroll_brushes(delta);
}

static void ed_show_page(int page)
{
    ed_page = page;
    ed_row = 0;
    ed_dirty = 1;
}

void editor_toggle_menu(void)
{
    if (ed_inspector) {
        ed_inspector = 0;
        ed_wait_fire = 1;
        editor_cancel_mouse();
        ed_dirty = 1;
        return;
    }
    if (ed_recover) return;
    if (ed_trig) {                                       /* the Triggers page: out of the line, then out */
        if (ed_trig_edit) ed_trig_edit = 0; else { ed_trig = 0; ed_wait_fire = 1; }
        ed_dirty = 1;
        editor_cancel_mouse();
        return;
    }
    if (private_open) {
        amiga_account_cancel(&private_library.job);
        private_open = 0;
        ed_dirty = 1;
        return;
    }
    if (ed_checking) { ed_checking = 0; ed_wait_fire = 1;
    } else if (ed_details) {
        ed_details = 0;
        ed_wait_fire = 1;
    } else if (ed_naming || ed_library) {
        ed_naming = ed_library = 0;
        ed_dirty = 1;
    } else if (ed_zoom)
        ed_toggle_zoom();
    else if (ed_confirm >= 0) ed_confirm = -1;
    else if (ed_menu && ed_page != ED_MAIN) ed_show_page(ED_MAIN);
    else {
        ed_menu = !ed_menu;
        if (ed_menu) ed_show_page(ED_MAIN);
    }
    ed_dirty = 1;
    editor_cancel_mouse();
    ed_next_move = 0;
    local_draw = net_ms();
}

static void ed_render_menu(void)
{
    static const char *const headings[] = {"MAP EDITOR",
                                           "FILE",
                                           "OPTIONS",
                                           "NETWORK",
                                           "EDITING TOOLS",
                                           "TRANSFORM CLIPBOARD",
                                           "STARTER LAYOUTS",
                                           "BOT PLAYTEST",
                                           "SELECTION TOOLS",
                                           "DRAW SHAPES",
                                           "HEATMAPS AND A / B",
                                           "CANVAS VIEW",
                                           "RANDOM MAP",
                                           "TEST RUN"};
    static const char *const names[][ED_MENU_ROWS] = {
        {"FILE  >", "OPTIONS  >", "NETWORK  >", "TEST RUN  >", "VALIDATE MAP", "TRIGGERS  >", "EDITING TOOLS  >",
         "BOT PLAYTEST  >", "VALIDATE CAMPAIGN CHAIN", "BACK TO EDITOR", "BACK TO MAIN MENU"},
        {"OPEN", "SAVE", "SAVE AS / SEPARATE COPY", "RECENT MAPS", "NAMED VERSIONS", "PREFAB LIBRARY",
         "RANDOM MAP  >", "ERASE MAP", "BACK"},
        {"SET WORLD", "SET WEATHER", "SET TIME OF DAY", "SOUNDTRACK", "SET SIZE", "GAME MODE", "PLAYERS",
         "BRIDGES", "APPLY", "BACK"},
        {"UPLOAD MAP TO GALLERY", "BACK UP PRIVATELY", "PRIVATE CLOUD MAPS", "BACK"},
        {"UNDO", "REDO", "COPY SELECTION", "PASTE PREVIEW", "TRANSFORM CLIPBOARD  >", "SYMMETRY",
         "STARTER LAYOUTS  >", "MORE TOOLS  >", "BACK"},
        {"ROTATE 90", "ROTATE 180", "MIRROR LEFT / RIGHT", "MIRROR TOP / BOTTOM", "BACK"},
        {"CAPTURE THE FLAG", "CONQUEST", "TEAM DEATHMATCH", "BACK"},
        {"START 20 SHORT MATCHES", "START 40 SHORT MATCHES", "EXPORT FAIRNESS HTML", "CANCEL RUN",
         "HEATMAPS / COMPARE  >", "BACK"},
        {"SELECT AREA", "CUT", "MOVE PREVIEW", "DUPLICATE PREVIEW", "DELETE SELECTION",
         "REPLACE TERRAIN WITH TOOL", "DRAW SHAPES  >", "OBJECT INSPECTOR", "GROUND LAYER", "BUILDINGS LAYER",
         "ZONES LAYER", "RESTORE AREA FROM VERSION", "BACK"},
        {"LINE", "RECTANGLE", "CIRCLE", "FILLED RECTANGLE", "FILLED CIRCLE", "FILL AREA", "EYEDROPPER",
         "CANVAS VIEW  >", "BACK"},
        {"HEATMAP", "HEAT SOURCE", "KEEP COMPLETED RUN AS BASELINE A", "EXPORT A / B COMPARISON", "BACK"},
        {"ZOOM OUT", "ZOOM IN", "TOGGLE TILE GRID", "TURRET COVERAGE", "CHANGES SINCE A VERSION", "SPAWN REACHABILITY", "BRIDGE-OUT PREVIEW", "BACK"},
        {"GENERATE NEW MAP", "SEED (FIRE: BUILD IT)", "WATER", "FOREST", "ROCKS", "ROADS", "BUILDINGS", "SYMMETRY",
         "BACK"},
        {"TEST RUN MAP", "PLAY AS", "BOTS WITH YOU", "BOTS AGAINST YOU", "BOT LEVEL", "BACK"}};
    int i;
    editor_menu_begin();
    if (ed_confirm >= 0) {
        const char *warning = ed_confirm == ED_REPLACE_SAVE ? "REPLACE THE SAVED MY MAP?"
                              : ed_confirm == ED_APPLY      ? "RESIZE AND KEEP THE CURRENT MAP?"
                              : ed_confirm == ED_EXIT       ? "EXIT AND DISCARD UNSAVED CHANGES?"
                                                            : "REPLACE THE CURRENT MAP?";
        label(22, 32, GOLD, "CONFIRM");
        if (ed_confirm == ED_APPLY) {
            MapResizeInfo loss;
            char error[64], line[40];
            int blocked = map_edit_resize(&game, ed_option_size, 0, &loss, error);
            label(22, 55, WHITE, "KEEP MAP AT TOP LEFT");
            snprintf(line, sizeof line, "REMOVE %d TILES, %d BUILDINGS", loss.tiles, loss.buildings);
            label(22, 72, WHITE, line);
            snprintf(line, sizeof line, "%d GARAGES / %d OBJECTIVES", loss.garages, loss.objectives);
            label(22, 89, WHITE, line);
            snprintf(line, sizeof line, "%d SPAWNS / %d TEAM AREAS", loss.spawns, loss.areas);
            label(22, 106, WHITE, line);
            snprintf(line, sizeof line, "%.39s",
                     blocked        ? error
                     : loss.players ? "PLAYER COUNT CHANGES; CHECK GARAGES"
                                    : "UNDO RESTORES THE PREVIOUS SIZE");
            label(12, 180, GOLD, line);
            int n = map_size_tiles[ed_option_size], span = 68;
            for (int yy = 0; yy < span; yy++)
                for (int xx = 0; xx < span; xx++) {
                    int tx = xx * game.map.w / span, ty = yy * game.map.h / span,
                        pen = game.map.sid[ty][tx]                                  ? WHITE
                              : (tile_info[game.map.type[ty][tx]].flags & TF_SOLID) ? TRACK
                                                                                    : INK;
                    if ((tx >= n - 1 || ty >= n - 1) && ((xx + yy) & 1))
                        pen = TEAM_TWO;
                    fill(pen, 220 + xx, 186 + yy, 220 + xx, 186 + yy);
                }
        } else {
            label(22, 83, WHITE, warning);
            if (ed_confirm != ED_REPLACE_SAVE && !ed_saved)
                label(22, 101, WHITE, "UNSAVED CHANGES WILL BE LOST.");
        }
        menu_option_row(!ed_yes, 20, 153, 135, "CANCEL", NULL);
        menu_option_row(ed_yes, 163, 299, 135, "CONTINUE", NULL);
    } else {
        char players[8], seed[12], amounts[6][20];
        const char *values[ED_MENU_ROWS] = { NULL };
        int first = ed_first_row();
        if (ed_page == ED_OPTIONS) {
            values[0] = world_names[ed_option_world];
            if (ed_option_weather_allowed()) values[1] = weather_label(ed_option_weather);
            values[2] = time_name(ed_option_time);
            values[3] = soundtrack_title(soundtrack_for_map(ed_option_world, ed_option_music));
            values[4] = map_size_name[ed_option_size];
            values[5] = (game.map.custom_bases || ed_option_size != ed_size) ? map_mode_names[ed_option_mode] : "IMPORTED";
            snprintf(players, sizeof players, "%d", ed_option_players);
            values[6] = (game.map.custom_bases || ed_option_size != ed_size) ? players : "IMPORTED";
            values[7] = ed_option_world == BIOME_CLASSIC || ed_option_world == BIOME_MOON ? "NONE HERE"
                        : ed_option_bridges ? "STAY BROKEN" : "CAN BE REBUILT";
        }
        if (ed_page == ED_RANDOMS) {
            const uint8_t *pct[5] = { &ed_gen.water, &ed_gen.forest, &ed_gen.rocks, &ed_gen.roads, &ed_gen.buildings };
            snprintf(seed, sizeof seed, "%u", (unsigned)(ed_last_seed % 100000u));
            values[1] = seed;
            for (int k = 0; k < 5; k++) {
                snprintf(amounts[k], sizeof amounts[k], k == 0 && ed_gen.shores ? "%d%% + SHORES" : "%d%%", *pct[k]);
                values[2 + k] = amounts[k];
            }
            values[7] = ed_gen.symmetric ? "180 DEGREES" : "OFF";
        }
        if (ed_page == ED_TESTS) {
            static const char *levels[] = {"", "EASY", "NORMAL", "HARD"};
            values[1] = ed_test_team ? "FORTRESS" : "CAMP";
            snprintf(amounts[0], sizeof amounts[0], "%d", ed_test_allies);
            snprintf(amounts[1], sizeof amounts[1], "%d", ed_test_foes);
            values[2] = amounts[0];
            values[3] = amounts[1];
            values[4] = levels[ed_test_level >= AI_EASY && ed_test_level <= AI_HARD ? ed_test_level : AI_NORMAL];
        }
        if (ed_page == ED_VIEW) {
            values[3] = ed_coverage == 1 ? "CAMP TANKS" : ed_coverage == 2 ? "FORTRESS TANKS" : "OFF";
            values[4] = ed_diff ? "SHOWN" : "OFF";
        }
        if (ed_page == ED_EDIT) {
            static const char *modes[] = {"OFF", "LEFT/RIGHT", "TOP/BOTTOM", "180"};
            values[5] = modes[ed_symmetry];
        }
        if (ed_page == ED_ANALYSIS) {
            static const char *heat[] = {"OFF", "DEATHS", "EARLY DEATHS", "STATIONARY"};
            values[0] = heat[ed_heat];
            values[1] = ed_heat_source ? "BASELINE A" : "CURRENT B";
        }
        label(22, 32, GOLD, headings[ed_page]);
        if (ed_page == ED_BOTS) {
            MapPlaytestStats stats;
            map_playtest_stats(ed_bot, &stats);
            char line[40];
            snprintf(line, sizeof line, "MATCHES %u/%u  W %u/%u D %u", stats.completed, stats.total,
                     stats.wins[0], stats.wins[1], stats.draws);
            label(22, 49, WHITE, line);
            snprintf(line, sizeof line, "EARLY %u/%u CAPTURES %u/%u", stats.early[0], stats.early[1],
                     stats.captures[0], stats.captures[1]);
            label(22, 65, WHITE, line);
            snprintf(line, sizeof line, "STATIONARY %u/%u", stats.stationary[0], stats.stationary[1]);
            label(22, 81, WHITE, line);
            if (!ed_check_job && ed_check.metric_count[0] && ed_check.metric_count[1]) {   /* guns on each side's way */
                MapRouteExposure ex[2];
                char fire[48], water[48];
                if (map_route_exposure(&game.map, &ed_check, ex)) {
                    map_exposure_lines(ex, fire, water);
                    snprintf(line, sizeof line, "%.39s", fire);
                    label(22, 97, TRACK, line);
                }
            }
        }

        if (ed_page == ED_ANALYSIS) {
            MapPlaytestStats a, b;
            char line[40];
            map_playtest_stats(ed_baseline, &a);
            map_playtest_stats(ed_bot, &b);
            snprintf(line, sizeof line, "A WINS %u/%u D%u  B %u/%u D%u", a.wins[0], a.wins[1], a.draws,
                     b.wins[0], b.wins[1], b.draws);
            label(22, 49, WHITE, line);
            label(22, 68, WHITE,
                  map_playtest_comparable(ed_baseline, ed_bot) ? "SAME SEEDS / ROSTERS / DURATION"
                                                               : "KEEP A; SAVE EDITS; RUN MATCHING B");
        }
        if (first) label(270, 32, GOLD, "^");
        if (first + ED_MENU_VISIBLE < ed_rows[ed_page]) label(270, 222, GOLD, "v MORE");
        for (i = first; i < ed_rows[ed_page] && i < first + ED_MENU_VISIBLE; i++) {
            int y = (ed_page == ED_BOTS || ed_page == ED_ANALYSIS)
                        ? 105 + (i - first) * 20
                        : 53 + (i - first) * (ed_rows[ed_page] >= 9 ? 19 : 24);
            if (ed_menu_row_enabled(i)) menu_option_row(i == ed_row, 20, 299, y, names[ed_page][i], values[i]);
            else {
                menu_option_row(0, 20, 299, y, "", NULL);
                label(28, y, TRACK, names[ed_page][i]);
            }
        }
        label(22, 237, GOLD, ed_note[0] ? ed_note :
              ed_page == ED_OPTIONS && ed_option_auto_mode && (game.map.custom_bases || ed_option_size != ed_size) ?
                  mode_auto_notice : "FIRE SELECT   MINE BACK");
    }
    editor_menu_present();
}

static int ed_load_file(const char *path)
{
    Map *map;
    Base bases[2];
    Biome biome;
    char name[sizeof ed_name];
    size_t size;
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    size = fread(ed_text, 1, sizeof ed_text - 1, file);
    if (ferror(file) || fgetc(file) != EOF) size = 0;
    fclose(file);
    if (!size || !(map = malloc(sizeof *map))) return 0;
    ed_text[size] = 0;
    memset(map, 0, sizeof *map);
    map_set_next_size(SIZE_LARGE);
    if (mapfile_load_draft(map, bases, &biome, name, sizeof name, ed_text, ed_seed) != 0) {
        free(map);
        return 0;
    }
    game.map = *map;
    snprintf(ed_name, sizeof ed_name, "%s", name);
    memcpy(game.bases, bases, sizeof bases);
    free(map);
    ed_world = biome == BIOME_SCIFI ? BIOME_MOON : biome;
    game.map.weather = (uint8_t)weather_visual((Biome)ed_world, game.map.weather);
    ed_size = game.map.size;
    ed_brush = ed_first_brush = 0;
    ed_saved = 1;
    ed_linked = !strcmp(path, MY_MAP_PATH) || !strncmp(path, "PROGDIR:maps/edit-", 18);
    snprintf(ed_path, sizeof ed_path, "%s", path);
    ed_library_dirs();
    editor_recent_add(ED_LIBRARY, path);
    ed_x = game.map.w / 2;
    ed_y = game.map.h / 2;
    ed_prepare_map();
    map_history_free(&ed_history);
    map_history_init(&ed_history, 1024 * 1024);
    map_check_cancel(ed_check_job);
    ed_check_job = NULL;
    ed_check_overlay = 0;
    ed_bot_free();
    ed_paste = ed_mark = ed_selected = ed_shape_stage = 0;
    ed_heat_refresh();
    return 1;
}

static void ed_open(void)
{
#ifndef OFP_ART_PREVIEW
    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 38);
    if (AslBase) {
        struct FileRequester *request = AllocAslRequestTags(ASL_FileRequest,
            ASLFR_Window, (ULONG)window, ASLFR_SleepWindow, TRUE, ASLFR_TitleText, (ULONG)"Open map",
            ASLFR_InitialDrawer, (ULONG)"PROGDIR:maps", ASLFR_AcceptPattern, (ULONG)"#?.ofpmap", TAG_DONE);
        if (request && AslRequestTags(request, TAG_DONE)) {
            char path[512];
            snprintf(path, sizeof path, "%s", request->fr_Drawer);
            strcpy(ed_note, AddPart((STRPTR)path, request->fr_File, sizeof path) &&
                   ed_load_file(path) ? "MAP OPENED" : "CAN'T OPEN THIS MAP");
        }
        if (request) FreeAslRequest(request);
        else strcpy(ed_note, "CAN'T OPEN FILE REQUESTER");
        CloseLibrary(AslBase);
        AslBase = NULL;
        memset(keys, 0, sizeof keys);
        editor_cancel_mouse();
        return;
    }
#endif
    strcpy(ed_note, ed_load_file(MY_MAP_PATH) ? "MY MAP OPENED" : "CAN'T OPEN MY MAP");
}

static void ed_test(void)
{
    MatchSetup setup = {0};
    const char *error = map_custom_error(&game.map, game.bases);
    if (error) { snprintf(ed_note, sizeof ed_note, "%s", error); return; }
    if (!mapfile_save(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text) ||
        !(ed_test_map = malloc(sizeof *ed_test_map))) {
        strcpy(ed_note, "CAN'T PREPARE TEST MAP");
        return;
    }
    *ed_test_map = game.map;
    memcpy(ed_test_bases, game.bases, sizeof ed_test_bases);
    ed_test_cam_x = cam_x;
    ed_test_cam_y = cam_y;
    {   /* Test Run's choices: your side, bots with you and against you (a slow machine: one idle foe) */
        int light = light_local_ai();
        if (map_test_setup(ed_text, game.map.arena, ed_seed, ed_test_team, light ? 0 : ed_test_allies,
                           light ? 1 : ed_test_foes, light ? 0 : ed_test_level, &setup)) {
            free(ed_test_map);
            ed_test_map = NULL;
            strcpy(ed_note, "THE MAP HAS NO ROOM FOR THAT");
            return;
        }
    }
    setup.relaxed_pace = 1;
    setup.steer[0] = menu_steer;
    setup.bot_commands = 1;
    if (match_start(&game, &setup, ed_text) != 0) {
        editor_return_from_test();
        strcpy(ed_note, "CAN'T START TEST MAP");
        return;
    }
    ed_leave();
    solo = 1;
    original_look = game.biome == BIOME_CLASSIC;
    recorded = 1;
    local_playing = 1;
    local_tick = local_draw = net_ms();
    reset_field_bots();
    reset_match_view();
}

static int ed_paste_transaction(int commit, char error[64]) {
    if (ed_paste_move && ed_move_layers == MAP_LAYER_ALL)
        return map_selection_edit(&game.map, game.bases, ed_selection, MAP_SELECTION_MOVE, ed_x, ed_y, 0, 0,
                                  ed_world, commit, error);
    if (ed_paste_move)
        return map_selection_layers(&game.map, game.bases, ed_selection, MAP_SELECTION_MOVE, ed_x, ed_y,
                                    ed_world, ed_move_layers, commit, error);
    return map_clip_paste(&game.map, game.bases, &ed_clip, ed_x, ed_y, commit, ed_world, error);
}
static void ed_selection_action(int action) {
    char error[64];
    if (!ed_selected) {
        strcpy(ed_note, "SELECT AN AREA FIRST");
        return;
    }
    MapSelection r = ed_selection;
    if (action == ED_MOVE || action == ED_DUPLICATE || action == ED_CUT) {
        int failed = ed_layers == MAP_LAYER_ALL ?
            map_clip_copy(&ed_clip, &game.map, r.x0, r.y0, r.x1, r.y1, error) :
            map_clip_copy_layers(&ed_clip, &game.map, game.bases, r, ed_layers, error);
        if (failed) {
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
            return;
        }
        if (action == ED_CUT) {
            ed_hbegin();
            if (map_selection_layers(&game.map, game.bases, r, MAP_SELECTION_DELETE, 0, 0,
                                     ed_world, ed_layers, 1, error)) {
                snprintf(ed_note, sizeof ed_note, "%.39s", error);
                return;
            }
            ed_saved = 0;
            ed_prepare_map();
        }
        ed_paste = 1;
        ed_paste_move = action == ED_MOVE;
        ed_move_layers = ed_layers;
        ed_paste_x = -10000;
        strcpy(ed_note, "PREVIEW: FIRE APPLY / MINE CANCEL");
        return;
    }
    if (action == ED_REPLACE_SELECTION && (!(ed_layers & MAP_LAYER_GROUND) || ed_tool() >= TERRAIN_BRUSHES)) {
        strcpy(ed_note, "UNLOCK GROUND AND CHOOSE A TILE");
        return;
    }
    ed_hbegin();
    int failed = action == ED_DELETE_SELECTION ?
        map_selection_layers(&game.map, game.bases, r, MAP_SELECTION_DELETE, 0, 0, ed_world, ed_layers, 1, error) :
        map_selection_edit(&game.map, game.bases, r, MAP_SELECTION_REPLACE, 0, 0,
                           game.map.type[r.y0][r.x0], ed_brushes[ed_tool()].kind, ed_world, 1, error);
    if (failed)
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
    else {
        ed_saved = 0;
        ed_prepare_map();
        strcpy(ed_note, "SELECTION UPDATED - UNDO TO RESTORE");
    }
}
static void ed_shape_apply(void) {
    if (ed_wait_fire)
        return;
    if (ed_shape_stage == 1) {
        ed_shape.x0 = ed_x;
        ed_shape.y0 = ed_y;
        ed_shape_stage = 2;
        ed_wait_fire = 1;
        strcpy(ed_note, "MOVE TO END / RIM; FIRE TO DRAW");
        return;
    }
    char error[64];
    if (ed_shape_stage == 3) {                           /* Fill Area: the ground of one kind joined to here */
        if (map_fill_mask(&game.map, game.bases, ed_x, ed_y, ed_shape_tile, ed_symmetry, &ed_shape_mask, error) ||
            map_shape_paint(&game.map, game.bases, &ed_shape_mask, ed_shape_tile, ed_world, 0, error)) {
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
            ed_wait_fire = 1;
            return;
        }
        ed_hbegin();
        map_shape_paint(&game.map, game.bases, &ed_shape_mask, ed_shape_tile, ed_world, 1, error);
        ed_shape_stage = 0; ed_saved = 0; ed_wait_fire = 1;
        ed_prepare_map();
        strcpy(ed_note, "AREA FILLED - ONE UNDO STEP");
        return;
    }
    ed_shape.x1 = ed_x;
    ed_shape.y1 = ed_y;
    if (map_shape_mask(&game.map, &ed_shape, &ed_shape_mask, error) ||
        map_shape_paint(&game.map, game.bases, &ed_shape_mask, ed_shape_tile, ed_world, 0, error)) {
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
        ed_wait_fire = 1;
        return;
    }
    ed_hbegin();
    map_shape_paint(&game.map, game.bases, &ed_shape_mask, ed_shape_tile, ed_world, 1, error);
    ed_shape_stage = 0;
    ed_saved = 0;
    ed_wait_fire = 1;
    ed_prepare_map();
    strcpy(ed_note, "SHAPE DRAWN - ONE UNDO STEP");
}
static void ed_heat_refresh(void) {
    ed_heat_stale = 1;
    if (mapfile_save_draft(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text))
        ed_heat_stale = !map_playtest_matches(ed_heat_source ? ed_baseline : ed_bot, ed_text);
}
static void ed_compare_export(void) {
    if (!ed_bot_saved || !map_playtest_comparable(ed_baseline, ed_bot)) {
        strcpy(ed_note, "TEST TWO SAVED MAPS WITH SAME SETTINGS");
        return;
    }
    BPTR lock = CreateDir((CONST_STRPTR) "PROGDIR:maps/playtests");
    if (lock)
        UnLock(lock);
    char path[160];
    snprintf(path, sizeof path, "PROGDIR:maps/playtests/compare-%lu.html", (unsigned long)net_ms());
    FILE *f = fopen(path, "wb");
    if (!f) {
        strcpy(ed_note, "COULD NOT SAVE COMPARISON");
        return;
    }
    int failed = map_playtest_compare_html(ed_baseline, ed_bot, f);
    if (fclose(f))
        failed = 1;
    if (failed) {
        remove(path);
        strcpy(ed_note, "COULD NOT SAVE COMPARISON");
    } else
        strcpy(ed_note, "A / B REPORT SAVED IN MAPS/PLAYTESTS");
}
static void ed_action(int action)
{
    ed_hflush();
    if (action == ED_RANDOM || action == ED_RESET || action == ED_APPLY || action == ED_TEMPLATE_FLAG ||
        action == ED_TEMPLATE_CONQUEST || action == ED_TEMPLATE_TDM)
        ed_hbegin();
    switch (action) {
    case ED_INSPECT:
        ed_inspector = 1;
        ed_inspect_index = map_object_at(&game.map, ed_x, ed_y);
        ed_paste = ed_mark = ed_shape_stage = ed_selected = ed_menu = 0;
        editor_cancel_mouse();
        ed_wait_fire = 1;
        break;
    case ED_PREFABS:
        ed_library_open(EDITOR_PREFAB);
        break;
    case ED_VERSIONS:
        ed_library_compare = 0;
        ed_library_open(EDITOR_VERSION);
        break;
    case ED_RECENTS:
        ed_library_open(3);
        break;
    case ED_SAVE_AS:
        ed_name_begin(3);
        break;
    case ED_SHOW_VIEW:
        ed_show_page(ED_VIEW);
        break;
    case ED_ZOOM_OUT:
    case ED_ZOOM_IN: {
        static const int order[] = {1, 0, 2};
        int i = 0;
        while (order[i] != ed_canvas_zoom)
            i++;
        i += action == ED_ZOOM_IN ? 1 : -1;
        if (i < 0)
            i = 0;
        if (i > 2)
            i = 2;
        ed_canvas_zoom = order[i];
        ed_center();
        break;
    }
    case ED_GRID:
        ed_grid ^= 1;
        break;
    case ED_PICK: {
        int sid = game.map.sid[ed_y][ed_x],
            value = sid ? game.map.st[sid - 1].type : game.map.type[ed_y][ed_x];
        for (int c = 0; c < CAT_COUNT; c++)
            for (int i = 0; i < categories[c].count; i++) {
                int tool = categories[c].tools[i];
                if ((tool >= TERRAIN_BRUSHES) == !!sid && ed_brushes[tool].kind == value) {
                    ed_category = c;
                    ed_first_brush = 0;
                    uint8_t list[sizeof base_tools];
                    int n = ed_tools(list);
                    for (int j = 0; j < n; j++)
                        if (list[j] == tool) {
                            ed_select_brush(j);
                            ed_menu = 0;
                            goto picked;
                        }
                }
            }
    picked:
        break;
    }
    case ED_LOCK_GROUND:
    case ED_LOCK_BUILDINGS:
    case ED_LOCK_ZONES: {
        unsigned layer = 1u << (action - ED_LOCK_GROUND);
        if (ed_layers == layer) strcpy(ed_note, "KEEP AT LEAST ONE LAYER UNLOCKED");
        else {
            ed_layers ^= layer;
            snprintf(ed_note, sizeof ed_note, "%s %s", layer == MAP_LAYER_GROUND ? "GROUND" :
                     layer == MAP_LAYER_BUILDINGS ? "BUILDINGS" : "ZONES",
                     ed_layers & layer ? "UNLOCKED" : "LOCKED");
        }
        break;
    }
    case ED_RESTORE_AREA:
        if (!ed_selected) strcpy(ed_note, "SELECT AN AREA FIRST");
        else {
            ed_library_compare = 2;
            ed_library_open(EDITOR_VERSION);
            strcpy(ed_note, "CHOOSE A VERSION FOR THIS AREA");
        }
        break;
    case ED_SHOW_SELECTION:
        ed_show_page(ED_SELECTION);
        break;
    case ED_SHOW_SHAPES:
        ed_show_page(ED_SHAPES);
        break;
    case ED_SELECT:
        ed_mark = 1;
        ed_mark_x = ed_x;
        ed_mark_y = ed_y;
        ed_paste = ed_shape_stage = ed_menu = 0;
        ed_wait_fire = 1;
        strcpy(ed_note, "SECOND CORNER: FIRE TO SELECT");
        break;
    case ED_CUT:
    case ED_MOVE:
    case ED_DUPLICATE:
    case ED_DELETE_SELECTION:
    case ED_REPLACE_SELECTION:
        ed_selection_action(action);
        ed_menu = 0;
        ed_wait_fire = 1;
        break;
    case ED_LINE:
    case ED_RECTANGLE:
    case ED_CIRCLE:
    case ED_FILLED_RECTANGLE:
    case ED_FILLED_CIRCLE:
        if (ed_tool() >= TERRAIN_BRUSHES) {
            strcpy(ed_note, "CHOOSE A TERRAIN TOOL FIRST");
            break;
        }
        ed_shape_tile = ed_brushes[ed_tool()].kind;
        ed_shape = (MapShape){action - ED_LINE, ed_x, ed_y, ed_x, ed_y, 1, ed_symmetry};
        ed_shape_stage = 1;
        ed_shape_valid = -1;
        ed_paste = ed_mark = ed_menu = 0;
        ed_wait_fire = 1;
        strcpy(ed_note, "FIRE START; MOVE; FIRE TO DRAW");
        break;
    case ED_SHOW_ANALYSIS:
        ed_show_page(ED_ANALYSIS);
        break;
    case ED_HEAT:
        ed_heat = (ed_heat + 1) % MAP_HEAT_COUNT;
        ed_heat_refresh();
        break;
    case ED_HEAT_SOURCE:
        ed_heat_source ^= 1;
        ed_heat_refresh();
        break;
    case ED_KEEP_BASELINE: {
        MapPlaytestStats stats;
        map_playtest_stats(ed_bot, &stats);
        if (!ed_bot_saved || !stats.done || stats.failed || stats.cancelled) {
            strcpy(ed_note, "KEEP A FINISHED TEST OF A SAVED MAP");
            break;
        }
        map_playtest_free(ed_baseline);
        ed_baseline = ed_bot;
        ed_bot = NULL;
        free(ed_bot_snapshot);
        ed_bot_snapshot = NULL;
        ed_bot_done = 0;
        ed_heat_source = 1;
        ed_heat_refresh();
        strcpy(ed_note, "BASELINE A KEPT - SAVE AND TEST B");
        break;
    }
    case ED_COMPARE:
        ed_compare_export();
        break;
    case ED_SHOW_EDIT:
        ed_show_page(ED_EDIT);
        break;
    case ED_SHOW_TRANSFORM:
        ed_show_page(ED_TRANSFORM);
        break;
    case ED_SHOW_TEMPLATES:
        ed_show_page(ED_TEMPLATES);
        break;
    case ED_UNDO:
        ed_history_move(0);
        break;
    case ED_REDO:
        ed_history_move(1);
        break;
    case ED_COPY:
        ed_mark = 1;
        ed_mark_x = ed_x;
        ed_mark_y = ed_y;
        ed_paste = ed_menu = 0;
        ed_wait_fire = 1;
        strcpy(ed_note, "SECOND CORNER: FIRE TO COPY");
        break;
    case ED_PASTE:
        if (!ed_clip.w)
            strcpy(ed_note, "COPY A SELECTION FIRST");
        else {
            ed_paste = 1;
            ed_paste_move = 0;
            ed_mark = ed_shape_stage = ed_menu = 0;
            ed_paste_x = -10000;
            ed_wait_fire = 1;
            strcpy(ed_note, "FIRE APPLY; MINE CANCEL; ESC TOOLS");
        }
        break;
    case ED_ROTATE:
        ed_clip_transform(1, 0, 0);
        break;
    case ED_HALF:
        ed_clip_transform(2, 0, 0);
        break;
    case ED_FLIP_H:
        ed_clip_transform(0, 1, 0);
        break;
    case ED_FLIP_V:
        ed_clip_transform(0, 0, 1);
        break;
    case ED_SYMMETRY:
        ed_symmetry = (ed_symmetry + 1) % MAP_SYMMETRY_COUNT;
        break;
    case ED_TEMPLATE_FLAG:
    case ED_TEMPLATE_CONQUEST:
    case ED_TEMPLATE_TDM: {
        char error[64];
        int mode = action == ED_TEMPLATE_FLAG       ? MAP_MODE_FLAG
                   : action == ED_TEMPLATE_CONQUEST ? MAP_MODE_CONQUEST
                                                    : MAP_MODE_TDM;
        if (map_edit_template(&game, mode, game.map.players, ed_size, error))
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
        else {
            ed_prepare_map();
            ed_saved = ed_paste = ed_mark = 0;
            ed_menu = 0;
            strcpy(ed_note, "STARTER LAYOUT READY - UNDO TO RESTORE");
        }
        break;
    }
    case ED_SHOW_BOTS:
        ed_show_page(ED_BOTS);
        break;
    case ED_BOT_START:
        ed_bot_start(10);
        break;
    case ED_BOT_LONG:
        ed_bot_start(20);
        break;
    case ED_BOT_EXPORT:
        ed_bot_export();
        break;
    case ED_BOT_CANCEL:
        map_playtest_cancel(ed_bot);
        ed_bot_done = 1;
        strcpy(ed_note, "CANCELLED - PARTIAL REPORT AVAILABLE");
        break;
    case ED_SHOW_FILE: ed_show_page(ED_FILE); break;
    case ED_SHOW_OPTIONS:
        ed_note[0] = 0;
        ed_option_auto_mode = 0;
        ed_option_world = ed_world;
        ed_option_weather = ed_weather_allowed() && weather_allowed((Biome)ed_world, game.map.weather) ?
                            game.map.weather : WEATHER_CLEAR;
        ed_option_time = game.map.time;
        ed_option_music = game.map.music;
        ed_option_size = ed_size;
        ed_option_mode = game.map.custom_bases ? game.map.mode : MAP_MODE_CLASSIC;
        ed_option_players = game.map.custom_bases ? game.map.players : map_custom_players(ed_size, 2, 0);
        ed_option_bridges = game.map.bridges_fixed;
        ed_show_page(ED_OPTIONS);
        break;
    case ED_SHOW_NETWORK: ed_show_page(ED_NETWORK); break;
    case ED_BACK:
        ed_show_page(ed_page == ED_VIEW       ? ED_SHAPES
                     : ed_page == ED_SHAPES   ? ED_SELECTION
                     : ed_page == ED_ANALYSIS ? ED_BOTS
                     : ed_page == ED_RANDOMS  ? ED_FILE
                     : ed_page == ED_TRANSFORM || ed_page == ED_TEMPLATES || ed_page == ED_SELECTION
                         ? ED_EDIT
                         : ED_MAIN);
        break;
    case ED_OPEN: ed_open(); break;
    case ED_RANDOM: ed_new(0); strcpy(ed_note, "NEW RANDOM MAP"); ed_menu = 0; break;
    case ED_GEN_SEED:                                    /* the shown seed, built again */
        ed_seed = ed_last_seed;
        ed_new(0);
        snprintf(ed_note, sizeof ed_note, "RANDOM MAP, SEED %u", (unsigned)(ed_last_seed % 100000u));
        ed_menu = 0;
        break;
    case ED_SHOW_RANDOM: ed_show_page(ED_RANDOMS); break;
    case ED_SHOW_TESTS: ed_show_page(ED_TESTS); break;
    case ED_FILL:
        if (ed_tool() >= TERRAIN_BRUSHES || ed_tool() == TOOL_SHORE || ed_tool() == TOOL_PATH || ed_tool() == TOOL_SMOOTH) {
            strcpy(ed_note, "CHOOSE A GROUND TOOL FIRST");
            break;
        }
        ed_shape_tile = ed_brushes[ed_tool()].kind;
        ed_shape_stage = 3;
        ed_paste = ed_mark = ed_menu = 0;
        ed_wait_fire = 1;
        strcpy(ed_note, "FIRE ON THE AREA TO FILL");
        break;
    case ED_REACH: {
        int showing = ed_show_reach;
        ed_clear_route_overlays();
        if (!showing) {
            ed_reach_job = map_reach_begin(&game.map, ed_x, ed_y, &ed_reach);
            ed_show_reach = !!ed_reach_job;
        }
        strcpy(ed_note, showing ? "SPAWN REACHABILITY OFF" :
               ed_reach_job ? "CHECKING SPAWN REACHABILITY" : "POINT AT A SPAWN FIRST");
        ed_menu = 0;
        break;
    }
    case ED_BRIDGE_OUT: {
        int showing = ed_show_bridge;
        ed_clear_route_overlays();
        if (!showing) {
            ed_bridge_job = map_bridge_check_begin(&game, ed_x, ed_y,
                game.map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC, &ed_bridge);
            ed_show_bridge = !!ed_bridge_job;
        }
        strcpy(ed_note, showing ? "BRIDGE-OUT PREVIEW OFF" :
               ed_bridge_job ? "CHECKING BRIDGE ROUTES" : "POINT AT A BRIDGE FIRST");
        ed_menu = 0;
        break;
    }
    case ED_COVERAGE:
        ed_coverage = (ed_coverage + 1) % 3;
        ed_coverage_stale = 1;
        strcpy(ed_note, ed_coverage == 1 ? "COVERAGE: CAMP TANKS" : ed_coverage == 2 ? "COVERAGE: FORTRESS TANKS" : "COVERAGE OFF");
        break;
    case ED_DIFF:
        if (ed_diff) { ed_diff = 0; strcpy(ed_note, "CHANGES HIDDEN"); }
        else { ed_library_compare = 1; ed_library_open(EDITOR_VERSION); strcpy(ed_note, "PICK A VERSION TO COMPARE"); }
        break;
    case ED_CHECK_CAMPAIGN: {
        char error[96];
        ed_hflush();
        if (!ed_saved) strcpy(ed_note, "SAVE THE CAMPAIGN MAP FIRST");
        else {
            amiga_campaign_editor_check(ed_path, error);
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
        }
        break;
    }
    case ED_SHOW_TRIGGERS:
        ed_trig = 1; ed_trig_row = 0; ed_trig_edit = 0; ed_menu = 0;
        break;
    case ED_RESET: ed_new(1); strcpy(ed_note, "MAP ERASED"); break;
    case ED_APPLY: {
        MapResizeInfo loss;
        char resize_error[64];
        if (ed_option_size != ed_size && map_edit_resize(&game, ed_option_size, 0, &loss, resize_error)) {
            snprintf(ed_note, sizeof ed_note, "%.39s", resize_error);
            break;
        }
        int allow_weather = ed_option_weather_allowed();
        int weather = allow_weather && weather_allowed((Biome)ed_option_world, ed_option_weather) ?
                      ed_option_weather : WEATHER_CLEAR;
        if (game.map.custom_bases && !map_mode_has_flags(ed_option_mode) &&
            (map_custom_count(&game.map, 0, ST_FLAGHOUSE) || map_custom_count(&game.map, 1, ST_FLAGHOUSE))) {
            strcpy(ed_note, "REMOVE FLAG BUILDINGS FIRST");
            break;
        }
        if (ed_option_bridges != game.map.bridges_fixed) {   /* (bridges: rebuildable or not) */
            ed_hbegin();
            game.map.bridges_fixed = (uint8_t)!!ed_option_bridges;
            ed_saved = 0;
        }
        if (ed_option_world != ed_world || ed_option_time != game.map.time ||
            weather != game.map.weather || ed_option_music != game.map.music || ed_option_size != ed_size ||
            (game.map.custom_bases && (ed_option_mode != game.map.mode || ed_option_players != game.map.players))) {
            ed_world = ed_option_world;
            game.map.time = (uint8_t)ed_option_time;
            if (game.map.custom_bases) {
                game.map.players = (uint8_t)ed_option_players;
                game.map.mode = (uint8_t)ed_option_mode;
            }
            if (ed_option_size != ed_size) {
                map_edit_resize(&game, ed_option_size, 1, &loss, resize_error);
                ed_size = ed_option_size;
                ed_selected = ed_shape_stage = ed_paste = 0;
                ed_prepare_map();
                game.map.players = (uint8_t)ed_option_players;
                game.map.mode = (uint8_t)ed_option_mode;
            } else ed_prepare_map();
            game.map.music = (uint8_t)ed_option_music;
            game.map.weather = (uint8_t)weather;
            game.map.has_weather = allow_weather;
            ed_brush = ed_first_brush = 0;
            ed_saved = 0; ed_check_overlay = 0;
            strcpy(ed_note, ed_option_auto_mode && game.map.custom_bases ? mode_auto_notice : "MAP OPTIONS APPLIED");
        }
        ed_show_page(ED_MAIN);
        break;
    }
    case ED_SAVE: case ED_REPLACE_SAVE: ed_save(); break;
    case ED_TEST: ed_test(); break;
    case ED_VALIDATE:
        map_check_cancel(ed_check_job);
        ed_check_job =
            map_check_begin(&game, &ed_check, game.map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        ed_check_row = ed_check_scroll = 0;
        ed_check_overlay = 1;
        ed_checking = 1;
        break;
    case ED_PRIVATE_SAVE:
        if (!ed_saved || !ed_linked)
            strcpy(ed_note, "SAVE THIS MAP BEFORE BACKUP");
        else {
            amiga_library_start(&private_library, &settings.profile[settings.current], AMIGA_LIBRARY_SAVE,
                                ed_path, NULL, 0);
            private_open = 1;
            private_action = 0;
        }
        break;
    case ED_PRIVATE_LIST:
        amiga_library_start(&private_library, &settings.profile[settings.current], AMIGA_LIBRARY_LIST, NULL,
                            NULL, 0);
        private_open = 1;
        private_action = 0;
        private_confirm = 0;
        break;
    case ED_UPLOAD:
        if (share_job.pending||cloud_map_job.job.job.pending) strcpy(ed_note, "UPLOAD IN PROGRESS");
        else if (!ed_saved || !ed_linked) strcpy(ed_note, "SAVE THIS MAP BEFORE UPLOADING");
        else if(settings.profile[settings.current].session[0]){
            if (amiga_map_start(&cloud_map_job, ed_path, &settings.profile[settings.current]))
                strcpy(ed_note, "CANNOT START CLOUD PUBLICATION");
            else
                strcpy(ed_note, "PUBLISHING CLOUD MAP...");
        } else if (amiga_share_start(&share_job, ed_path, settings.profile[settings.current].name) == 0)
            strcpy(ed_note, "UPLOADING TO THE GALLERY...");
        else strcpy(ed_note, "CAN'T START UPLOAD");
        break;
    case ED_RESUME: editor_toggle_menu(); break;
    case ED_EXIT: recovery_clear(ED_DRAFT); ed_leave(); break;
    }
    ed_dirty = 1;
}

static void ed_choose(int action)
{
    if ((!ed_saved &&
         (action == ED_OPEN || action == ED_RANDOM || action == ED_GEN_SEED || action == ED_RESET || action == ED_EXIT)) ||
        (action >= ED_TEMPLATE_FLAG && action <= ED_TEMPLATE_TDM) ||
        (action == ED_APPLY && ed_option_size != ed_size)) {
        ed_confirm = action;
    } else if (action == ED_SAVE && !ed_linked) {
        BPTR existing = Lock((CONST_STRPTR)MY_MAP_PATH, ACCESS_READ);
        if (!existing) existing = Lock((CONST_STRPTR)MY_MAP_BACKUP, ACCESS_READ);
        if (existing) {
            UnLock(existing);
            ed_confirm = ED_REPLACE_SAVE;
        } else ed_action(action);
    } else
        ed_action(action);
    ed_yes = 0;
    ed_dirty = 1;
}

static void ed_option_step(int action, int direction)
{
    switch (action) {
    case ED_WORLD: {
        int mode = ed_option_mode;
        ed_option_world = biome_step((Biome)ed_option_world, direction);
        ed_option_music = 0;
        ed_option_mode = map_editor_mode_for_world(ed_option_mode, (Biome)ed_option_world);
        if (mode != ed_option_mode) ed_option_auto_mode = ed_option_mode == MAP_MODE_FLAG;
        if (!ed_option_weather_allowed() || !weather_allowed((Biome)ed_option_world, ed_option_weather))
            ed_option_weather = WEATHER_CLEAR;
        break;
    }
    case ED_WEATHER:
        if (ed_option_weather_allowed())
            ed_option_weather = weather_step((Biome)ed_option_world, ed_option_weather, direction, 0);
        break;
    case ED_MUSIC: ed_option_music = soundtrack_step(ed_option_world, ed_option_music, direction); break;
    case ED_TIME: ed_option_time = (ed_option_time + TIME_COUNT + direction) % TIME_COUNT; break;
    case ED_GAME_MODE:
        if (game.map.custom_bases || ed_option_size != ed_size) ed_option_mode = (ed_option_mode + MAP_MODE_COUNT + direction) % MAP_MODE_COUNT;
        ed_option_auto_mode = 0;
        break;
    case ED_PLAYERS:
        if (game.map.custom_bases || ed_option_size != ed_size) ed_option_players = map_custom_players(ed_option_size, ed_option_players, direction);
        break;
    case ED_BRIDGES: ed_option_bridges = !ed_option_bridges; break;
    case ED_GEN_SEED: ed_last_seed = (ed_last_seed % 100000u + 100000u + (uint32_t)direction) % 100000u; break;
    case ED_GEN_WATER: {                                 /* 0% .. 200%, then 25% .. 200% with shallow shores */
        int k = ed_gen.water / 25 + (ed_gen.shores ? 8 : 0);
        k = (k + direction + 17) % 17;
        ed_gen.shores = (uint8_t)(k > 8);
        ed_gen.water = (uint8_t)((k > 8 ? k - 8 : k) * 25);
        break;
    }
    case ED_GEN_FOREST: case ED_GEN_ROCKS: case ED_GEN_ROADS: case ED_GEN_BUILDINGS: {
        uint8_t *amount = action == ED_GEN_FOREST ? &ed_gen.forest : action == ED_GEN_ROCKS ? &ed_gen.rocks
                        : action == ED_GEN_ROADS ? &ed_gen.roads : &ed_gen.buildings;
        *amount = (uint8_t)((*amount / 25 + direction + 9) % 9 * 25);
        break;
    }
    case ED_GEN_SYMMETRY: ed_gen.symmetric ^= 1; break;
    case ED_TEST_TEAM: ed_test_team ^= 1; break;
    case ED_TEST_ALLIES: ed_test_allies = (ed_test_allies + direction + MATCH_PLAYERS) % MATCH_PLAYERS; break;
    case ED_TEST_FOES: ed_test_foes = (ed_test_foes + direction + MATCH_PLAYERS) % MATCH_PLAYERS; break;
    case ED_TEST_LEVEL: ed_test_level = AI_EASY + (ed_test_level - AI_EASY + direction + 3) % 3; break;
    case ED_MAP_SIZE:
        do ed_option_size = (ed_option_size + MAP_SIZES + direction) % MAP_SIZES;
        while (!map_size_fits(ed_option_size));
        ed_option_players = map_custom_players(ed_option_size, ed_option_players, 0);
        break;
    }
    ed_dirty = 1;
}

static void editor_step_impl(uint32_t now) {
    InputBits input = active ? player_input(0) : 0;
    InputBits held_joy = active && input_mode[0] != AMIGA_INPUT_KEYS ? player_joystick(0) : 0;
    InputBits pressed = held_joy & ~ed_joy;
    int dx, dy, k;
    ed_joy = held_joy;
    ed_test_joy &= held_joy;
    input &= ~ed_test_joy;
    if (ed_library || ed_naming) {
        for (k = 0; k < 128; k++)
            if (ed_pressed[k]) {
                if (k == 0x44 || k == 0x43)
                    pressed |= IN_FIRE;
                else if (k == 0x45)
                    pressed |= IN_MINE;
                else
                    pressed |= player_key_action(0, (UWORD)k);
            }
        memset(ed_pressed, 0, sizeof ed_pressed);
        ed_library_input(pressed);
        if ((ed_library || ed_naming) && ed_dirty)
            ed_library_draw();
        ed_wait_fire = 1;
        return;
    }
    for (k = 0; k < 128; k++) if (ed_pressed[k]) {
        InputBits action = player_key_action(0, (UWORD)k);
        if (!action && (k == 0x44 || k == 0x43)) action = IN_FIRE;
        if (ed_inspector) {
            if (k == 0x45)
                pressed |= IN_MINE;
            else
                pressed |= action;
            continue;
        }
        if (!ed_recover && !ed_menu && !ed_details && !ed_trig && k == 0x42) {
            if (ed_zoom == 2 && !ed_area.active) { ed_area_team ^= 1; ed_dirty = 1; }
            else if (!ed_zoom) ed_switch_category(1);
            continue;
        }
        if (!ed_recover && !ed_menu && !ed_zoom && !ed_details && !ed_trig &&
            (ed_shape_stage == ED_TERRAIN_DRAFT || ed_tool() == TOOL_SCATTER) && k >= 0x50 && k <= 0x57) {
            ed_draft_option(k);
            ed_pressed[k] = 0;
            ed_dirty = 1;
            continue;
        }
        if (!ed_recover && !ed_details && !ed_trig) {
            if (k == 0x58) {
                ed_history_move(0);
                continue;
            }
            if (k == 0x59) {
                ed_history_move(1);
                continue;
            }
        }
        if (!ed_recover && !action && !ed_menu && !ed_zoom && !ed_details && !ed_trig) {
            if (k >= 0x01 && k < 0x01 + 10) {              /* (the number row) */
                static const uint8_t slots[][2] = {
                    { CAT_GROUND, 0 }, { CAT_ROADS, 0 }, { CAT_GROUND, 1 }, { CAT_NATURE, 0 },
                    { CAT_NATURE, 1 }, { CAT_NATURE, 2 }, { CAT_BASE, 0 }
                };
                if (k - 1 >= (int)(sizeof slots / sizeof slots[0])) continue;
                ed_category = slots[k - 1][0];
                ed_first_brush = 0;
                ed_select_brush(slots[k - 1][1]);
            } else if (k == 0x52 || k == 0x53) {
                uint8_t list[sizeof base_tools];
                int count = ed_tools(list);
                ed_select_brush((ed_brush + count + (k == 0x52 ? -1 : 1)) % count);
            } else if (k == 0x54 || k == 0x55) ed_switch_category(k == 0x54 ? -1 : 1);
        }
        pressed |= action;
    }
    /* Mouse menu clicks use a separate selection from a remapped Return. */
    if (!ed_recover && !ed_menu && !ed_details && !ed_trig && ed_pressed[0x56]) {
        memset(ed_pressed, 0, sizeof ed_pressed);
        ed_toggle_zoom();
        return;
    }
    if (ed_select) pressed |= IN_FIRE;
    ed_select = 0;
    memset(ed_pressed, 0, sizeof ed_pressed);
    if (ed_recover) {
        if (pressed & IN_FIRE) {
            ed_recover = 0;
            Biome biome = BIOME_CLASSIC;
            if (recovery_read(ED_DRAFT, ed_text, sizeof ed_text) &&
                !mapfile_load_draft(&game.map, game.bases, &biome, ed_name, sizeof ed_name, ed_text, ed_seed)) {
                ed_world = biome; ed_size = game.map.size;
                ed_saved = ed_linked = 0; ed_prepare_map();
                ed_history.saved = ~0u; /* Recovery remains unsaved even after undoing later edits. */
                strcpy(ed_note, "DRAFT RESTORED - SAVE WHEN READY");
            }
            ed_wait_fire = 1; ed_dirty = 1;
        } else if (pressed & IN_MINE) {
            ed_recover = 0; recovery_clear(ED_DRAFT); ed_dirty = 1;
        }
        return;
    }
    if ((uint32_t)(now - ed_autosave_at) >= 30000) {
        BPTR directory;
        ed_autosave_at = now;
        directory = CreateDir((CONST_STRPTR)"PROGDIR:maps"); if (directory) UnLock(directory);
        if (!ed_saved && mapfile_save_draft(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text) &&
            recovery_write(ED_DRAFT, ed_text)) strcpy(ed_note, "COULD NOT SAVE RECOVERY DRAFT");
    }
    if (private_library.job.job.pending &&
        amiga_library_poll(&private_library, &settings.profile[settings.current]))
        ed_dirty = 1;
    if (private_open) {
        if (pressed & IN_MINE) {
            editor_toggle_menu();
            return;
        }
        if (!private_library.job.job.pending) {
            if (pressed & (IN_UP | IN_DOWN)) {
                int n = private_library.count;
                if (n)
                    private_selected = (private_selected + n + ((pressed & IN_UP) ? -1 : 1)) % n;
                private_confirm = 0;
            }
            if (pressed & (IN_LEFT | IN_RIGHT)) {
                private_action = (private_action + ((pressed & IN_LEFT) ? 2 : 1)) % 3;
                private_confirm = 0;
            }
            if (pressed & IN_FIRE) {
                if (private_action == 2)
                    amiga_library_start(&private_library, &settings.profile[settings.current],
                                        AMIGA_LIBRARY_LIST, NULL, NULL, 0);
                else if (private_library.count) {
                    if (private_selected >= private_library.count)
                        private_selected = 0;
                    AmigaPrivateDraft d = private_library.draft[private_selected];
                    if (private_action == 1 && !private_confirm) {
                        private_confirm = 1;
                        strcpy(private_library.message, "FIRE AGAIN: REMOVE THIS CLOUD COPY");
                    } else {
                        amiga_library_start(&private_library, &settings.profile[settings.current],
                                            private_action == 1 ? AMIGA_LIBRARY_DELETE : AMIGA_LIBRARY_GET,
                                            NULL, d.id, d.revision);
                        private_confirm = 0;
                    }
                }
            }
        }
        editor_menu_begin();
        label(18, 28, GOLD, "PRIVATE CLOUD MAPS");
        label(18, 44, WHITE, "ONLY YOUR CLOUD ACCOUNT CAN READ THESE");
        int top = private_selected >= 7 ? private_selected - 6 : 0;
        for (int i = top; i < private_library.count && i < top + 7; i++) {
            char line[48];
            snprintf(line, sizeof line, "%.30s R%d", private_library.draft[i].name,
                     private_library.draft[i].revision);
            menu_option_row(i == private_selected, 16, 303, 67 + (i - top) * 17, line, NULL);
        }
        static const char *actions[] = {"RESTORE COPY", "REMOVE COPY", "REFRESH"};
        label(18, 202, GOLD, actions[private_action]);
        char note[40];
        snprintf(note, sizeof note, "%.38s", private_library.message);
        label(18, 218, WHITE, note);
        label(18, 238, GOLD, "L/R: ACTION  FIRE: SELECT  MINE: BACK");
        editor_menu_present();
        return;
    }
    if ((pressed & IN_MINE) && (ed_paste || ed_mark || ed_shape_stage)) {
        ed_paste = ed_mark = ed_shape_stage = 0;
        ed_wait_fire = 1;
        strcpy(ed_note, "SELECTION CANCELLED");
        ed_dirty = 1;
        return;
    }
    if (pressed & IN_MINE) {
        editor_toggle_menu();
        return;
    }
    if(cloud_map_job.job.job.pending){char note[96];if(amiga_map_poll(&cloud_map_job,&settings.profile[settings.current],note)){snprintf(ed_note,sizeof ed_note,"%.39s",note);ed_dirty=1;}}
    if (share_job.pending) {
        int result = amiga_share_poll(&share_job);
        if (result) {
            strcpy(ed_note, result == 1 ? "UPLOADED TO THE GALLERY" :
                result == -2 ? "DAILY UPLOAD LIMIT REACHED" : "UPLOAD FAILED");
            ed_dirty = 1;
        }
    }
    dx = !!(input & IN_RIGHT) - !!(input & IN_LEFT);
    dy = !!(input & IN_DOWN) - !!(input & IN_UP);
    if (ed_checking) {
        if (pressed & (IN_LEFT | IN_RIGHT)) { ed_check_overlay = !ed_check_overlay; ed_dirty = 1; }
        if (pressed & (IN_UP | IN_DOWN)) ed_select_issue(ed_check_row + ((pressed & IN_DOWN) ? 1 : -1));
        if (pressed & IN_FIRE) {
            if (!ed_check.count) editor_toggle_menu();
            else ed_jump_issue();
            if (!ed_checking) return;
        }
        if (ed_dirty) { ed_render_check(); ed_dirty = 0; }
        return;
    }
    if (ed_trig) {
        if (!ed_trig_edit) {
            int rows = ed_trig_rows();
            if (pressed & (IN_UP | IN_DOWN)) {
                ed_trig_row = (ed_trig_row + rows + ((pressed & IN_UP) ? -1 : 1)) % rows;
                ed_note[0] = 0;
                ed_dirty = 1;
            }
            if ((pressed & IN_FIRE) && !ed_wait_fire) { ed_trig_choose(); ed_dirty = 1; }
            if (!(player_input(0) & IN_FIRE)) ed_wait_fire = 0;
        }
        if (ed_trig && ed_dirty) { ed_render_triggers(); ed_dirty = 0; }
        return;
    }
    if (ed_details) {
        if (ed_detail_edit < 0) {
            if (pressed & (IN_UP | IN_DOWN)) {
                ed_detail_row = (ed_detail_row + ((pressed & IN_UP) ? ED_DETAILS_ROWS - 1 : 1)) % ED_DETAILS_ROWS;
                ed_dirty = 1;
            }
            if (pressed & IN_FIRE) ed_detail_choose(ed_detail_row);
        }
        if (ed_details && ed_dirty) { ed_render_details(); ed_dirty = 0; }
        return;
    }
    if (ed_menu) {
        if (ed_confirm >= 0) {
            if (pressed & (IN_UP | IN_DOWN)) ed_yes ^= 1;
            if (pressed & (IN_LEFT | IN_RIGHT)) ed_yes = !!(pressed & IN_RIGHT);
            if (pressed) ed_dirty = 1;
            if (pressed & IN_FIRE) {
                int action = ed_confirm;
                ed_confirm = -1;
                if (ed_yes) ed_action(action);
            }
        } else {
            int action;
            if (pressed & (IN_UP | IN_DOWN)) {
                int rows = ed_rows[ed_page];
                int direction = pressed & IN_UP ? -1 : 1;
                do ed_row = (ed_row + rows + direction) % rows;
                while (!ed_menu_row_enabled(ed_row));
                ed_dirty = 1;
            }
            action = ed_actions[ed_page][ed_row];
            if ((ed_page == ED_OPTIONS && ((action >= ED_WORLD && action <= ED_PLAYERS) || action == ED_BRIDGES)) ||
                (action >= ED_GEN_WATER && action <= ED_GEN_SYMMETRY) || (action >= ED_TEST_TEAM && action <= ED_TEST_LEVEL)) {
                if (pressed & (IN_FIRE | IN_LEFT | IN_RIGHT)) ed_option_step(action, (pressed & IN_LEFT) ? -1 : 1);
            } else if (action == ED_GEN_SEED && (pressed & (IN_LEFT | IN_RIGHT))) {
                ed_option_step(action, (pressed & IN_LEFT) ? -1 : 1);
            } else if (pressed & IN_FIRE) ed_choose(action);
        }
        if (editor_on && ed_menu && !ed_checking && ed_dirty) {
            ed_render_menu();
            ed_dirty = 0;
        }
        return;
    }
    if (!dx) dx = !!(pressed & IN_RIGHT) - !!(pressed & IN_LEFT);
    if (!dy) dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP);
    if (ed_zoom) {
        if (pressed & IN_FIRE) {
            if (ed_zoom == 1) { ed_zoom_jump(); return; }
            if (ed_area_keyboard) ed_finish_area();
            else if (!ed_area.active) { ed_start_area(ed_zoom_x, ed_zoom_y); ed_area_keyboard = 1; }
            ed_dirty = 1;
        }
        if ((dx || dy) && (!ed_next_move || (int32_t)(now - ed_next_move) >= 0)) {
            int step = ed_zoom == 2 ? 1 : 4;
            ed_zoom_x += dx * step;
            ed_zoom_y += dy * step;
            if (ed_zoom_x < 0) ed_zoom_x = 0;
            if (ed_zoom_y < 0) ed_zoom_y = 0;
            if (ed_zoom_x >= game.map.w) ed_zoom_x = game.map.w - 1;
            if (ed_zoom_y >= game.map.h) ed_zoom_y = game.map.h - 1;
            if (ed_area_keyboard) map_area_move(&ed_area, &game.map, ed_zoom_x, ed_zoom_y);
            ed_next_move = now + (ed_next_move ? 80 : 220);
            ed_dirty = 1;
        }
        if (!dx && !dy) ed_next_move = 0;
        if (ed_dirty) { ed_render_zoom(); ed_dirty = 0; }
        return;
    }
    if ((dx || dy) && !panning && (!ed_next_move || (int32_t)(now - ed_next_move) >= 0)) {
        ed_x += dx; ed_y += dy;
        if (ed_x < 1) ed_x = 1;
        if (ed_y < 1) ed_y = 1;
        if (ed_x > game.map.w - 2) ed_x = game.map.w - 2;
        if (ed_y > game.map.h - 2) ed_y = game.map.h - 2;
        ed_center();
        ed_next_move = now + (ed_next_move ? 70 : 220);
    }
    if (!dx && !dy) ed_next_move = 0;
    if (ed_wait_fire && !(input & IN_FIRE)) ed_wait_fire = 0;
    if (!ed_wait_fire && !panning &&
        ((ed_tool() < TERRAIN_BRUSHES && !ed_draft_tool(ed_tool()) && ed_tool() != TOOL_SCATTER ?
          input | pressed : pressed) & IN_FIRE)) ed_place();
    if ((int32_t)(now - local_draw) >= 0) {
        game.weather = ed_show_weather && game.map.has_weather && ed_weather_allowed() &&
                       weather_allowed((Biome)ed_world, game.map.weather) ?
            (uint8_t)weather_preview((Biome)ed_world, game.map.weather, now) : WEATHER_CLEAR;
        draw_frame();
        local_draw = now + ONLINE_DRAW_MS;
    }
}

/* LOCAL GAME's MY MAP: the editor's last saved map */
const char *my_map_text(void)
{
    static char text[MAPFILE_MAX];
    FILE *f = fopen(MY_MAP_PATH, "r");
    size_t n;
    if (!f) f = fopen(MY_MAP_BACKUP, "r");
    if (!f) return NULL;
    n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    return n ? text : NULL;
}

void read_my_map_metadata(void)
{
    const char *text = my_map_text(), *value;
    int i;
    if (!text) return;
    my_map_size = SIZE_LARGE;
    my_map_arena = strstr(text, "\narena=yes\n") != NULL;
    value = strstr(text, "\nmode=");
    my_map_mode = value && strstr(text, "\nbases=custom\n") ? map_mode_from_name(value + 6) : -1;
    value = strstr(text, "\nsize=");
    if (value) {
        value += 6;
        for (i = 0; i < MAP_SIZES; i++)
            if (!strncmp(value, map_size_name[i], strlen(map_size_name[i]))) { my_map_size = i; break; }
    }
    value = strstr(text, "\nbiome=");
    if (value) {
        char name[20];
        size_t len;
        value += 7;
        len = strcspn(value, "\r\n");
        if (len < sizeof name) {
            memcpy(name, value, len);
            name[len] = 0;
            my_map_biome = biome_from_name(name);
        }
    }
}

/* Explicit diagnostic: uses its own draft names, never the user's recovery slots. */
int editor_recovery_test(void)
{
    static const char prefix[] = "PROGDIR:recovery-check";
    Biome biome = BIOME_CLASSIC; int ok = 1, i; FILE *f;
    map_set_next_size(SIZE_LARGE);
    memset(&game, 0, sizeof game);
    map_fill(&game.map, TILE_SAND);
    map_custom_begin(&game.map, game.bases, 4, MAP_MODE_CLASSIC);
    game.map.type[60][60] = TILE_WALL;
    recovery_clear(prefix);
    for (i = 0; i < 4; i++) {
        char name[24]; snprintf(name, sizeof name, "RECOVERY CHECK %d", i);
        ok &= !!mapfile_save_draft(&game.map, game.bases, BIOME_CLASSIC, name, ed_text, sizeof ed_text);
        ok &= recovery_write(prefix, ed_text) == 0;
    }
    f = fopen("PROGDIR:recovery-check.1.draft", "wb");
    if (f) { fputs("incomplete write", f); fclose(f); } else ok = 0;
    ok &= recovery_read(prefix, ed_text, sizeof ed_text);
    ok &= strstr(ed_text, "RECOVERY CHECK 2") != NULL;
    ok &= mapfile_load(&game.map, game.bases, &biome, NULL, 0, ed_text, 77) != 0;
    ok &= mapfile_load_draft(&game.map, game.bases, &biome, NULL, 0, ed_text, 77) == 0;
    ok &= game.map.type[60][60] == TILE_WALL && map_custom_error(&game.map, game.bases) != NULL;
    recovery_clear(prefix);
    printf("editor recovery: %s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : -1;
}

void editor_step(uint32_t now) {
    unsigned previous = ed_history.current;
    editor_step_impl(now);
    if (!editor_on)
        return;
    if (!painting && !(player_input(0) & IN_FIRE))
        ed_hflush();
    if (ed_heat && (ed_history.current != previous || (ed_heat_pending && !ed_history.active))) {
        ed_heat_pending = 0;
        ed_heat_refresh();
    }
    if (ed_shape_stage == ED_TERRAIN_DRAFT) {
        ed_update_plan();
        ed_check_crossings();
    } else if (ed_crossing_job || ed_check_pending) ed_plan_reset_check();
    if (ed_shape_stage == 2 && (ed_shape.x1 != ed_x || ed_shape.y1 != ed_y || ed_shape_valid < 0 ||
                                ed_history.current != previous)) {
        char error[64];
        ed_shape.x1 = ed_x;
        ed_shape.y1 = ed_y;
        ed_shape_valid = !map_shape_mask(&game.map, &ed_shape, &ed_shape_mask, error);
        if (ed_shape_valid)
            ed_shape_valid =
                !map_shape_paint(&game.map, game.bases, &ed_shape_mask, ed_shape_tile, ed_world, 0, error);
    }
    if (ed_coverage && (ed_coverage_stale || ed_history.current != previous)) {
        map_coverage(&game.map, ed_coverage == 1 ? TEAM_PLAYER : TEAM_ENEMY, &ed_cover);
        ed_coverage_stale = 0;
    }
    if (ed_diff && ed_history.current != previous)
        map_diff(&ed_diff_base, &game.map, ed_diff_mask, &ed_diff_info);
    if (ed_reach_job && map_reach_step(ed_reach_job, 512)) {
        map_reach_cancel(ed_reach_job);
        ed_reach_job = NULL;
        snprintf(ed_note, sizeof ed_note, "%d OPEN / %d BREACH ONLY", ed_reach.open, ed_reach.breach);
        ed_dirty = 1;
    }
    if (ed_bridge_job && map_bridge_check_step(ed_bridge_job, 512)) {
        map_bridge_check_cancel(ed_bridge_job);
        ed_bridge_job = NULL;
        snprintf(ed_note, sizeof ed_note, "%d DECK TILES / %d ROUTES LOST", ed_bridge.tiles, ed_bridge.count);
        ed_dirty = 1;
    }
    if (ed_check_job && map_check_step(ed_check_job, 128)) {
        map_check_cancel(ed_check_job);
        ed_check_job = NULL;
        ed_check_overlay = 1;
        ed_dirty = 1;
    }
    if (ed_bot && !ed_bot_done) {
        ed_bot_done = map_playtest_step(ed_bot, 1);
        if (ed_bot_done) {
            MapPlaytestStats stats;
            map_playtest_stats(ed_bot, &stats);
            snprintf(ed_note, sizeof ed_note, "%.39s",
                     stats.failed ? stats.error : "BOT TEST COMPLETE - EXPORT THE REPORT");
        }
        if (ed_page == ED_BOTS)
            ed_dirty = 1;
    }
    if (ed_paste && (ed_paste_x != ed_x || ed_paste_y != ed_y)) {
        char error[64];
        ed_paste_valid = !ed_paste_transaction(0, error);
        ed_paste_x = ed_x;
        ed_paste_y = ed_y;
        snprintf(ed_note, sizeof ed_note, "%.39s", ed_paste_valid ? "READY: FIRE PASTE; MINE CANCEL" : error);
        ed_dirty = 1;
    }
}

int editor_zoom_frame(void) {
    if (!ed_canvas_zoom)
        return 0;
    View v = {0};
    int ts = ed_ts();
    v.width = EDITOR_WIDTH;
    v.rows = (EDITOR_FIELD_H + 7) / 8;
    v.world_x = cam_x * ts / 16;
    v.world_y = cam_y * ts / 16;
    fill(INK, 0, FIELD_TOP, EDITOR_WIDTH - 1, FIELD_TOP + v.rows * 8 - 1);
    for (int y = cam_y / 16; y < game.map.h && y * ts < v.world_y + EDITOR_FIELD_H; y++)
        for (int x = cam_x / 16; x < game.map.w && x * ts < v.world_x + EDITOR_WIDTH; x++)
            editor_art_preview(&v, game.map.sid[y][x] ? TILE_SAND : game.map.type[y][x], 0, x * ts, y * ts,
                               ts, ts, 0);
    for (int i = 0; i < game.map.num_st; i++) {
        Structure *b = &game.map.st[i];
        if (!b->type || (!b->hp && !(struct_info[b->type].flags & SF_INDESTRUCTIBLE)))
            continue;
        editor_art_preview(&v, TILE_SAND, b->type, b->x * ts, b->y * ts, struct_info[b->type].w * ts,
                           struct_info[b->type].h * ts, 0);
    }
    editor_cursor(&v);
    draw_editor_panels();
    wait_for_display();
    presentation.BitMap = display_buffers[back_buffer]->sb_BitMap;
    BltBitMapRastPort(frame, 0, 0, &presentation, 0, 0, WIDTH, HEIGHT, 0xc0);
    BltBitMapRastPort(frame, 0, FIELD_TOP, &presentation, 0, TOP, EDITOR_WIDTH, EDITOR_FIELD_H, 0xc0);
    present_frame();
    return 1;
}
static void ed_library_refresh(void) {
    ed_library_count = ed_library == 3 ? editor_recent_read(ED_LIBRARY, ed_recents)
                                       : editor_library_list(ED_LIBRARY, ed_library, ed_entries);
    if (ed_library_row >= ed_library_count)
        ed_library_row = ed_library_count ? ed_library_count - 1 : 0;
    ed_library_valid = 0;
    memset(&ed_library_clip, 0, sizeof ed_library_clip);
    if (ed_library_row >= ed_library_count)
        return;
    char error[64];
    if (ed_library == EDITOR_PREFAB) {
        ed_library_valid =
            !editor_library_read(ED_LIBRARY, &ed_entries[ed_library_row], &ed_library_clip, NULL, 0, error);
        return;
    }
    if (ed_library == EDITOR_VERSION) {
        if (editor_library_read(ED_LIBRARY, &ed_entries[ed_library_row], NULL, ed_text, sizeof ed_text,
                                error))
            return;
    } else {
        FILE *f = fopen(ed_recents[ed_library_row], "rb");
        if (!f)
            return;
        size_t n = fread(ed_text, 1, sizeof ed_text - 1, f);
        int ok = !ferror(f) && fgetc(f) == EOF;
        fclose(f);
        if (!ok)
            return;
        ed_text[n] = 0;
    }
    if (!ed_library_map)
        ed_library_map = malloc(sizeof *ed_library_map);
    if (ed_library_map) {
        Biome b;
        map_set_next_size(SIZE_LARGE);
        ed_library_valid =
            !mapfile_load_draft(ed_library_map, ed_library_bases, &b, NULL, 0, ed_text, ed_seed);
    }
}
static void ed_library_open(int kind) {
    ed_library_dirs();
    ed_library = kind;
    ed_menu = 0;
    ed_library_row = ed_library_confirm = 0;
    ed_library_refresh();
    ed_wait_fire = ed_dirty = 1;
}
static void ed_name_begin(int action) {
    if (action == 1) {
        if (ed_selected) {
            char error[64];
            MapSelection a = ed_selection;
            if (map_clip_copy(&ed_clip, &game.map, a.x0, a.y0, a.x1, a.y1, error)) {
                snprintf(ed_note, sizeof ed_note, "%.39s", error);
                return;
            }
        }
        if (!ed_clip.w) {
            strcpy(ed_note, "SELECT AND COPY A PREFAB FIRST");
            return;
        }
    }
    ed_library_dirs();
    ed_naming = action;
    ed_menu = 0;
    ed_library_confirm = 0;
    snprintf(ed_library_name, sizeof ed_library_name, action == 1 ? "Prefab %d" : "Version %d",
             ed_library_count + 1);
    if (action == 3)
        snprintf(ed_library_name, sizeof ed_library_name, "%.35s copy", ed_name);
    ed_wait_fire = ed_dirty = 1;
}
static void ed_name_save(void) {
    char error[64];
    int action = ed_naming;
    if (!ed_library_name[0]) {
        strcpy(ed_note, "ENTER A NAME");
        return;
    }
    if (action == 3) {
        char path[1024], old_name[64];
        if (editor_copy_path("PROGDIR:maps/edit-", ed_library_name, path)) {
            strcpy(ed_note, "NO FREE COPY FILENAME");
            return;
        }
        snprintf(old_name, sizeof old_name, "%s", ed_name);
        snprintf(ed_name, sizeof ed_name, "%s", ed_library_name);
        if (!mapfile_save_draft(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text) ||
            ed_write_map(path, ed_text)) {
            snprintf(ed_name, sizeof ed_name, "%s", old_name);
            strcpy(ed_note, "COULD NOT SAVE COPY");
            return;
        }
        snprintf(ed_path, sizeof ed_path, "%s", path);
        ed_linked = ed_saved = 1;
        ed_hflush();
        map_history_saved(&ed_history);
        recovery_clear(ED_DRAFT);
        editor_recent_add(ED_LIBRARY, path);
    } else {
        if (action == 2 &&
            !mapfile_save_draft(&game.map, game.bases, (Biome)ed_world, ed_name, ed_text, sizeof ed_text)) {
            strcpy(ed_note, "COULD NOT SNAPSHOT MAP");
            return;
        }
        if (editor_library_save(ED_LIBRARY, action, ed_library_name, ed_world, &ed_clip, ed_text, error)) {
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
            return;
        }
    }
    ed_naming = 0;
    if (ed_library)
        ed_library_refresh();
    strcpy(ed_note, action == 3   ? "SEPARATE COPY SAVED"
                    : action == 1 ? "PREFAB SAVED"
                                  : "NAMED VERSION SAVED");
}
static void ed_library_load(void) {
    if (ed_library_row >= ed_library_count)
        return;
    char error[64];
    if (ed_library_compare && ed_library == EDITOR_VERSION) {   /* Canvas View: what's changed since this one */
        if (!ed_library_valid || !ed_library_map) { strcpy(ed_note, "CAN'T READ THAT VERSION"); return; }
        if (ed_library_compare == 2) {
            if (map_restore_area_layers(&game.map, game.bases, ed_library_map, ed_selection, ed_world,
                                        ed_layers, 0, error) < 0) {
                snprintf(ed_note, sizeof ed_note, "%.39s", error);
                return;
            }
            ed_hbegin();
            if (map_restore_area_layers(&game.map, game.bases, ed_library_map, ed_selection, ed_world,
                                        ed_layers, 1, error) < 0) {
                snprintf(ed_note, sizeof ed_note, "%.39s", error);
                return;
            }
            ed_saved = 0;
            ed_library = ed_library_compare = ed_menu = 0;
            ed_wait_fire = ed_dirty = 1;
            ed_prepare_map();
            strcpy(ed_note, "AREA RESTORED - ONE UNDO STEP");
            return;
        }
        ed_library_compare = 0;
        ed_diff_base = *ed_library_map;
        ed_diff = 1;
        ed_library = 0;
        ed_wait_fire = 1;
        map_diff(&ed_diff_base, &game.map, ed_diff_mask, &ed_diff_info);
        snprintf(ed_note, sizeof ed_note, "%d TILES +%d -%d BUILDINGS", ed_diff_info.tiles, ed_diff_info.added,
                 ed_diff_info.removed);
        return;
    }
    if (ed_library == EDITOR_PREFAB) {
        if (editor_library_read(ED_LIBRARY, &ed_entries[ed_library_row], &ed_clip, NULL, 0, error)) {
            snprintf(ed_note, sizeof ed_note, "%.39s", error);
            return;
        }
        ed_library = 0;
        ed_paste = 1;
        ed_paste_move = ed_mark = ed_shape_stage = 0;
        ed_paste_x = -10000;
        ed_wait_fire = 1;
        return;
    }
    if (ed_library == 3) {
        if (ed_load_file(ed_recents[ed_library_row])) {
            ed_library = 0;
            strcpy(ed_note, "RECENT MAP OPENED");
        } else
            strcpy(ed_note, "COULD NOT OPEN RECENT MAP");
        return;
    }
    if (editor_library_read(ED_LIBRARY, &ed_entries[ed_library_row], NULL, ed_text, sizeof ed_text, error)) {
        snprintf(ed_note, sizeof ed_note, "%.39s", error);
        return;
    }
    if (!ed_library_map)
        ed_library_map = malloc(sizeof *ed_library_map);
    Biome biome;
    if (!ed_library_map || mapfile_load_draft(ed_library_map, ed_library_bases, &biome, ed_name,
                                              sizeof ed_name, ed_text, ed_seed)) {
        strcpy(ed_note, "INVALID VERSION");
        return;
    }
    ed_hflush();
    map_check_cancel(ed_check_job);
    ed_check_job = NULL;
    ed_check_overlay = 0;
    game.map = *ed_library_map;
    memcpy(game.bases, ed_library_bases, sizeof ed_library_bases);
    ed_world = biome;
    ed_size = game.map.size;
    ed_saved = ed_linked = ed_library = 0;
    ed_path[0] = 0;
    ed_x = game.map.w / 2;
    ed_y = game.map.h / 2;
    ed_prepare_map();
    map_history_free(&ed_history);
    map_history_init(&ed_history, 1024 * 1024);
    ed_history.saved = ~0u;
    ed_bot_free();
    ed_paste = ed_mark = ed_selected = ed_shape_stage = 0;
    ed_heat_refresh();
    strcpy(ed_note, "VERSION RESTORED AS A SEPARATE DRAFT");
}
static void ed_library_input(InputBits pressed) {
    if (!pressed)
        return;
    if (ed_naming) {
        if (pressed & IN_MINE)
            ed_naming = 0;
        else if (pressed & IN_FIRE)
            ed_name_save();
        ed_dirty = 1;
        return;
    }
    if (ed_library_confirm) {
        if (pressed & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT))
            ed_library_yes ^= 1;
        if (pressed & IN_MINE)
            ed_library_confirm = 0;
        else if (pressed & IN_FIRE) {
            int action = ed_library_confirm;
            ed_library_confirm = 0;
            if (ed_library_yes) {
                if (action == 1) {
                    if (editor_library_delete(ED_LIBRARY, &ed_entries[ed_library_row]))
                        strcpy(ed_note, "COULD NOT DELETE ENTRY");
                    ed_library_refresh();
                } else
                    ed_library_load();
            }
        }
        ed_dirty = 1;
        return;
    }
    if (pressed & IN_MINE) {
        ed_library = 0;
        ed_dirty = 1;
        return;
    }
    if (pressed & IN_LEFT) {
        if (ed_library != 3)
            ed_name_begin(ed_library);
        return;
    }
    if (pressed & IN_RIGHT) {
        if (ed_library != 3 && ed_library_count) {
            ed_library_confirm = 1;
            ed_library_yes = 0;
        }
        return;
    }
    int dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP);
    if (dy && ed_library_count) {
        ed_library_row = (ed_library_row + ed_library_count + dy) % ed_library_count;
        ed_library_refresh();
    }
    if ((pressed & IN_FIRE) && ed_library_count) {
        if (!ed_saved && ed_library != EDITOR_PREFAB) {
            ed_library_confirm = 2;
            ed_library_yes = 0;
        } else
            ed_library_load();
    }
    ed_dirty = 1;
}
static int ed_library_text(UWORD code, UWORD qualifier) {
    if (code == 0x44 || code == 0x43)
        ed_name_save();
    else if (code == 0x45)
        ed_naming = 0;
    else {
        size_t n = strlen(ed_library_name);
        if (code == 0x41 && n)
            ed_library_name[n - 1] = 0;
        else if (KeymapBase && n < 40) {
            struct InputEvent ev = {0};
            char raw[8];
            ev.ie_Class = IECLASS_RAWKEY;
            ev.ie_Code = code;
            ev.ie_Qualifier = qualifier;
            if (MapRawKey(&ev, raw, sizeof raw, NULL) == 1 && raw[0] >= 32 && raw[0] <= 126) {
                ed_library_name[n] = raw[0];
                ed_library_name[n + 1] = 0;
            }
        }
    }
    ed_dirty = 1;
    return 1;
}
static void ed_library_draw(void) {
    ed_dirty = 0;
    editor_menu_begin();
    if (ed_naming) {
        local_center(160, 35, GOLD,
                     ed_naming == 1   ? "NAME THIS PREFAB"
                     : ed_naming == 2 ? "NAME THIS VERSION"
                                      : "SAVE AS / SEPARATE COPY");
        label(22, 87, WHITE, "NAME (UP TO 40 CHARACTERS)");
        char text[35];
        snprintf(text, sizeof text, "%.34s", ed_library_name);
        label(22, 117, GOLD, text);
        menu_option_row(1, 22, 151, 174, "SAVE", NULL);
        menu_option_row(0, 169, 297, 174, "CANCEL", NULL);
    } else if (ed_library_confirm) {
        local_center(160, 72, GOLD,
                     ed_library_confirm == 1 ? "REMOVE THIS LIBRARY ENTRY?" : "DISCARD CHANGES AND OPEN?");
        menu_option_row(ed_library_yes, 22, 151, 150, "YES", NULL);
        menu_option_row(!ed_library_yes, 169, 297, 150, "CANCEL", NULL);
    } else {
        local_center(160, 34, GOLD,
                     ed_library == 1   ? "PREFAB LIBRARY"
                     : ed_library == 2 ? "NAMED LOCAL VERSIONS"
                                       : "RECENT MAPS");
        int first = ed_library_row / 6 * 6;
        for (int i = first; i < ed_library_count && i < first + 6; i++) {
            char text[22];
            const char *name = ed_entries[i].name;
            if (ed_library == 3) {
                name = strrchr(ed_recents[i], '/');
                if (!name)
                    name = strrchr(ed_recents[i], ':');
                name = name ? name + 1 : ed_recents[i];
            }
            snprintf(text, sizeof text, "%.20s", name);
            menu_option_row(i == ed_library_row, 16, 185, 67 + (i - first) * 20, text, NULL);
        }
        if (!ed_library_count)
            label(22, 72, WHITE, "NO ENTRIES YET");
        if (ed_library_valid) {
            if (ed_library == EDITOR_PREFAB) {
                int ts = 108 / ed_library_clip.w;
                if (ts > 108 / ed_library_clip.h)
                    ts = 108 / ed_library_clip.h;
                if (ts > 16)
                    ts = 16;
                int ox = 194 + (108 - ed_library_clip.w * ts) / 2,
                    oy = 56 + (108 - ed_library_clip.h * ts) / 2;
                for (int y = 0; y < ed_library_clip.h; y++)
                    for (int x = 0; x < ed_library_clip.w; x++)
                        editor_art_preview(NULL, ed_library_clip.tiles[y][x], 0, ox + x * ts, oy + y * ts, ts,
                                           ts, 0);
                for (int i = 0; i < ed_library_clip.n; i++) {
                    MapClipStructure *b = &ed_library_clip.st[i];
                    editor_art_preview(NULL, TILE_SAND, b->type, ox + b->x * ts, oy + b->y * ts,
                                       struct_info[b->type].w * ts, struct_info[b->type].h * ts, 0);
                }
            } else {
                ed_mini_map(ed_library_map, 194, 56, 108, 108);
            }
        }
        label(22, 199, WHITE,
              ed_library == 1   ? "FIRE: PLACE PREVIEW"
              : ed_library == 3 ? "FIRE: OPEN MAP"
                                : "FIRE: OPEN SEPARATE DRAFT");
        if (ed_library != 3) {
            label(16, 228, GOLD, "< SAVE NEW");
            label(120, 228, WHITE, "> REMOVE");
        }
        label(247, 228, WHITE, "BACK");
    }
    if (ed_note[0])
        label(16, 246, GOLD, ed_note);
    editor_menu_present();
}
