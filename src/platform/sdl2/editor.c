/* SPDX-License-Identifier: MIT */
#include "platform/sdl2/editor.h"
#include "common/editor_library.h"
#include "common/map_edit.h"
#include "common/map_playtest.h"
#include "common/recovery.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif
#include "common/soundtrack.h"
#include "platform/sdl2/input.h"
#include "platform/sdl2/maps.h"
#include "platform/sdl2/render.h"
#include "platform/sdl2/ui.h"

enum { K_TILE, K_STRUCT, K_ERASE, K_SHORE, K_PATH, K_SMOOTH, K_RIVER, K_BRIDGE_TEMPLATE, K_SCATTER };   /* (K_SHORE: deep water ringed with shallow; K_PATH: a road from A to B) */
enum { TOOL_SAND, TOOL_ROAD, TOOL_WATER, TOOL_ROCK, TOOL_BUSH, TOOL_WALL, TOOL_RUBBLE,
       TOOL_TOWER, TOOL_BUNKER, TOOL_DEPOT, TOOL_BARRACKS, TOOL_DOME, TOOL_HQ, TOOL_AID, TOOL_POW,
       TOOL_RADAR, TOOL_POWER, TOOL_WAREHOUSE, TOOL_HELIPAD, TOOL_MG, TOOL_TWIN, TOOL_CANNON,
       TOOL_ROCKET, TOOL_HEAVY, TOOL_MORTAR, TOOL_CANOPY, TOOL_GATE_H,
       TOOL_GATE_V, TOOL_FLAG, TOOL_GARAGE, TOOL_ICE, TOOL_OIL, TOOL_CRATER, TOOL_SHALLOW, TOOL_SHORE, TOOL_BRIDGE, TOOL_PATH, TOOL_SMOOTH, TOOL_WRECK, TOOL_ERASE, TOOL_RIVER, TOOL_BRIDGE_TEMPLATE, TOOL_SCATTER };
static const struct { const char *name; int kind, v; } tools[] = {
    { "SAND", K_TILE, TILE_SAND }, { "ROAD", K_TILE, TILE_ROAD }, { "WATER", K_TILE, TILE_WATER },
    { "ROCK", K_TILE, TILE_ROCK }, { "BUSHES", K_TILE, TILE_TREE }, { "WALL", K_TILE, TILE_WALL },
    { "RUBBLE", K_TILE, TILE_RUBBLE },
    { "TOWER", K_STRUCT, ST_TOWER }, { "BUNKER", K_STRUCT, ST_BUNKER }, { "DEPOT", K_STRUCT, ST_DEPOT },
    { "BARRACKS", K_STRUCT, ST_BARRACKS }, { "BIO-DOME", K_STRUCT, ST_DOME }, { "HQ", K_STRUCT, ST_HQ },
    { "FIRST AID", K_STRUCT, ST_FIRSTAID }, { "POW CAMP", K_STRUCT, ST_POWCAMP }, { "RADAR", K_STRUCT, ST_RADAR },
    { "POWER", K_STRUCT, ST_POWER }, { "WAREHOUSE", K_STRUCT, ST_WAREHOUSE }, { "HELIPAD", K_STRUCT, ST_HELIPAD },
    { "MG NEST", K_STRUCT, ST_T_MG }, { "TWIN GUN", K_STRUCT, ST_T_TWIN }, { "CANNON", K_STRUCT, ST_T_CANNON },
    { "ROCKETS", K_STRUCT, ST_T_ROCKET }, { "HEAVY GUN", K_STRUCT, ST_T_HEAVY }, { "MORTAR", K_STRUCT, ST_T_MORTAR },
    { "TREE TOP", K_TILE, TILE_CANOPY }, { "GATE H", K_STRUCT, ST_GATE_H },
    { "GATE V", K_STRUCT, ST_GATE_V }, { "FLAG BASE", K_STRUCT, ST_FLAGHOUSE }, { "GARAGE", K_STRUCT, ST_GARAGE }, { "ICE", K_TILE, TILE_ICE }, { "OIL SPILL", K_TILE, TILE_OIL }, { "CRATER", K_TILE, TILE_CRATER },
    { "SHALLOW", K_TILE, TILE_SHALLOW }, { "SHORE", K_SHORE, TILE_WATER }, { "BRIDGE", K_TILE, TILE_BRIDGE },
    { "PATH", K_PATH, TILE_ROAD }, { "SMOOTH", K_SMOOTH, 0 }, { "WRECKED BRIDGE", K_TILE, TILE_WRECK }, { "ERASE", K_ERASE, 0 },
    { "RIVER", K_RIVER, TILE_WATER }, { "BRIDGE TEMPLATE", K_BRIDGE_TEMPLATE, TILE_BRIDGE },
    { "SCATTER", K_SCATTER, TILE_TREE },
};
enum { TERRAIN_DRAG_SPAN = 1, TERRAIN_DRAG_POINT };
enum { TOOL_TOP = 46, TOOL_ROW = 18, TOOLS_VISIBLE = 5, SIDEBAR_X = 289, BAR_Y = 199 };
enum { CAT_GROUND, CAT_ROADS, CAT_NATURE, CAT_BASE, CATEGORY_COUNT };
enum { BAR_MAP, BAR_AREA, BAR_TIME, BAR_WEATHER, BAR_DETAILS, BAR_COUNT };
static const uint8_t ground[] = { TOOL_SAND, TOOL_WATER, TOOL_SHALLOW, TOOL_SHORE, TOOL_ICE, TOOL_CRATER, TOOL_ERASE, TOOL_RIVER };
static const uint8_t roads[] = { TOOL_ROAD, TOOL_RUBBLE, TOOL_OIL, TOOL_BRIDGE, TOOL_PATH, TOOL_WRECK, TOOL_BRIDGE_TEMPLATE };
static const uint8_t nature[] = { TOOL_ROCK, TOOL_BUSH, TOOL_CANOPY, TOOL_SMOOTH, TOOL_SCATTER };
static const uint8_t base[] = { TOOL_WALL, TOOL_GATE_H, TOOL_GATE_V, TOOL_GARAGE, TOOL_FLAG, TOOL_HQ,
    TOOL_AID, TOOL_BARRACKS, TOOL_RADAR, TOOL_TOWER, TOOL_BUNKER, TOOL_DEPOT, TOOL_DOME, TOOL_POW,
    TOOL_POWER, TOOL_WAREHOUSE, TOOL_HELIPAD, TOOL_MG, TOOL_TWIN, TOOL_CANNON, TOOL_ROCKET, TOOL_HEAVY, TOOL_MORTAR };
static const struct { const char *name; const uint8_t *tools; int count; } categories[] = {
    { "GROUND", ground, sizeof ground }, { "ROADS", roads, sizeof roads },
    { "NATURE", nature, sizeof nature }, { "BASE", base, sizeof base }
};
static const SDL_Rect bar[BAR_COUNT] = {
    {8, BAR_Y, 48, 14}, {59, BAR_Y, 72, 14}, {134, BAR_Y, 66, 14}, {203, BAR_Y, 91, 14}, {297, BAR_Y, 80, 14}
};
static MapHistory history;
static unsigned history_generation;
static MapCheckJob *check_job;
static MapBridgeJob *bridge_job;
static MapBridgeReport bridge_report;
static MapReachJob *reach_job;
static MapReachability reach;
static MapClip clip;
static EditorLibraryEntry library_entries[EDITOR_LIBRARY_MAX];
static char recent_paths[EDITOR_RECENT_MAX][1024];
static MapClip library_clip;
static Game *library_preview;
static Map diff_base;                                    /* the named version the map is compared with */
static uint8_t diff_mask[MAP_H][MAP_W];
static MapDiffInfo diff_info;
static char diff_name[41];
static int library_preview_valid;
static void library_open(Editor *e, int kind);
static void diff_refresh(Editor *e);
static void library_input(Editor *e, InputBits pressed, int key, int mx, int my, int click);
static void library_draw(SDL_Renderer *r, const Style *st, Editor *e);
static void name_begin(Editor *e, int action);
static int tile_size(const Editor *e) {
    static const int sizes[] = {16, 8, 32};
    return sizes[e->zoom % 3];
}
static void canvas_camera(const Editor *e, int *x, int *y) {
    int ts = tile_size(e);
    game_camera(e->g, 0, (280 * TILE_SIZE + ts - 1) / ts, (193 * TILE_SIZE + ts - 1) / ts, 256, x, y);
    *x = *x * ts / TILE_SIZE;
    *y = *y * ts / TILE_SIZE;
}
static void undo_push(Editor *e);
static MapPlaytest *bot_test, *bot_baseline;
static int bot_saved_snapshot;
static MapShapeMask shape_mask;
static MapRiverCrossings river_crossings;
static MapCrossingJob *river_check_job;
static MapCrossingWarning river_warning;
enum { RIVER_CHECK_IDLE, RIVER_CHECK_QUEUED, RIVER_CHECK_RUNNING, RIVER_CHECK_DONE };
static const char *const river_crossing_names[] = {"BRIDGE", "FORD", "GAP"};
static MapTerrainPlan terrain_plan;
static const TileType scatter_tiles[] = {TILE_TREE, TILE_ROCK, TILE_RUBBLE};
static const char *const scatter_names[] = {"TREES", "ROCKS", "RUBBLE"};

int editor_scatter_selected(const Editor *e)
{
    return !e->menu && !e->shape_stage && !e->paste && !e->mark && !e->trig_pick &&
           tools[e->tool].kind == K_SCATTER;
}
static MapCoverage coverage_map;
/* TEST & VALIDATE's choices: kept while the game runs (opening another map keeps them) */
static struct { int team, allies, foes, level; } test_opts = { TEAM_PLAYER, 0, 1, AI_NORMAL };
/* RANDOM MAP's choices: amounts in percent of the world's usual (25 steps, 0..200), symmetry */
static WorldgenStyle gen_style = WORLDGEN_STYLE_DEFAULT;
static char bot_report[1240], *bot_snapshot;
static int bot_done;
static void bot_clear_current(void) {
    map_playtest_free(bot_test);
    bot_test = NULL;
    free(bot_snapshot);
    bot_snapshot = NULL;
    bot_done = 0;
    bot_report[0] = 0;
    bot_saved_snapshot = 0;
}
static void bot_clear(void) {
    bot_clear_current();
    map_playtest_free(bot_baseline);
    bot_baseline = NULL;
}
static void inspector_begin(Editor *e);
static void inspector_input(Editor *e, InputBits nav, InputBits pressed, int key, int mx, int my, int buttons,
                            int wheel, int click);
static void inspector_draw(SDL_Renderer *r, Editor *e, int cam_x, int cam_y);
static void inspector_panel(SDL_Renderer *r, Editor *e);
static void shape_apply(Editor *e, int pressed);
static void selection_action(Editor *e, int action);
static int paste_transaction(Editor *e, int commit, char error[64]);
static void bot_input(Editor *e, InputBits pressed, int key, int mx, int my, int click);
static void bot_draw(SDL_Renderer *r, const Editor *e);
static void bot_heat_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y);
static void bot_compare_export(Editor *e);
static void trig_input(Editor *e, InputBits pressed, int key, int mx, int my, int click);
static void trig_draw(SDL_Renderer *r, const HudColors *c, Editor *e);
static void zones_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y);
static void trig_pick_apply(Editor *e);
static void trig_pick_cancel(Editor *e);
static void trig_open_panel(Editor *e);

static int category_tools(const Editor *e, uint8_t *list)
{
    int i, n = 0;
    for (i = 0; i < categories[e->category].count; i++) {
        int tool = categories[e->category].tools[i];
        int classic = e->g->biome == BIOME_CLASSIC || (e->g->map.custom_bases && e->g->map.mode == MAP_MODE_CLASSIC);
        if (tools[tool].kind == K_TILE && !map_surface_allowed((Biome)e->g->biome, classic, (TileType)tools[tool].v)) continue;
        if (tool == TOOL_BRIDGE_TEMPLATE && !map_surface_allowed((Biome)e->g->biome, classic, TILE_BRIDGE)) continue;
        if (tool == TOOL_RIVER && !map_surface_allowed((Biome)e->g->biome, classic, TILE_WATER)) continue;
        if (tools[tool].kind == K_SHORE && !map_surface_allowed((Biome)e->g->biome, classic, TILE_SHALLOW)) continue;
        if (tool == TOOL_GARAGE && !e->g->map.custom_bases) continue;
        if (tool == TOOL_FLAG && e->g->map.custom_bases && !map_mode_has_flags(e->g->map.mode)) continue;
        list[n++] = (uint8_t)tool;
    }
    return n;
}

static void select_tool(Editor *e, int index)
{
    uint8_t list[sizeof base];
    int n = category_tools(e, list);
    if (index < 0 || index >= n) return;
    if (e->shape_stage == ED_TERRAIN_DRAFT && list[index] != e->tool) {
        e->shape_stage = 0;
        e->terrain_drag = 0;
    }
    e->tool = list[index];
    if (index < e->first_tool) e->first_tool = index;
    if (index >= e->first_tool + TOOLS_VISIBLE) e->first_tool = index - TOOLS_VISIBLE + 1;
}

static void switch_category(Editor *e, int delta)
{
    e->category = (e->category + delta + CATEGORY_COUNT) % CATEGORY_COUNT;
    e->first_tool = 0;
    select_tool(e, 0);
}

static void scroll_tools(Editor *e, int delta)
{
    uint8_t list[sizeof base];
    int max = category_tools(e, list) - TOOLS_VISIBLE;
    e->first_tool += delta;
    if (e->first_tool > max) e->first_tool = max;
    if (e->first_tool < 0) e->first_tool = 0;
}

static void step_tool(Editor *e, int delta)
{
    uint8_t list[sizeof base];
    int i, n = category_tools(e, list);
    for (i = 0; i < n && list[i] != e->tool; i++) {}
    select_tool(e, (i + n + delta) % n);
}

static void eyedropper(Editor *e) {
    int old_category = e->category, old_first = e->first_tool;
    const Map *m = &e->g->map;
    int sid = m->sid[e->cy][e->cx];
    int kind = sid ? K_STRUCT : K_TILE, value = sid ? m->st[sid - 1].type : m->type[e->cy][e->cx];
    for (int category = 0; category < CATEGORY_COUNT; category++) {
        for (int i = 0; i < categories[category].count; i++) {
            int tool = categories[category].tools[i];
            if (tools[tool].kind == kind && tools[tool].v == value) {
                e->category = category;
                e->first_tool = 0;
                uint8_t list[sizeof base];
                int n = category_tools(e, list);
                for (int j = 0; j < n; j++)
                    if (list[j] == tool) {
                        select_tool(e, j);
                        return;
                    }
            }
        }
    }
    e->category = old_category;
    e->first_tool = old_first;
}
static void zoom_step(Editor *e, int delta) {
    static const int order[] = {1, 0, 2};
    int i = 0;
    while (order[i] != e->zoom)
        i++;
    i += delta;
    if (i < 0)
        i = 0;
    if (i > 2)
        i = 2;
    e->zoom = order[i];
    e->drag = e->mouse_tile = 0;
}
static const SDL_Rect VIEW = { 5, 3, 280, 193 };
static const SDL_Rect OVERVIEW = { 106, 22, 172, 172 };
static char text_buf[MAPFILE_MAX];

static void say(Editor *e, const char *m)
{
    snprintf(e->msg, sizeof e->msg, "%.63s", m);
    e->msg_t = 120;
}

/* only the map: no vehicles, soldiers, mines or helicopters while editing */
static void tidy(Game *g)
{
    g->num_props = 0;
    memset(g->men, 0, sizeof g->men);
    memset(g->mines, 0, sizeof g->mines);
    memset(g->helis, 0, sizeof g->helis);
    memset(g->effects, 0, sizeof g->effects);
    g->num_tanks = 1;                                    /* tank 0 is only the camera */
    memset(&g->tanks[0], 0, sizeof g->tanks[0]);
}

/* the view is the camera "tank" (tank 0); keep its centre inside the map */
static void set_view(Editor *e)
{
    Tank *t = &e->g->tanks[0];
    if (e->view_x < (VIEW.w * TILE_SIZE / tile_size(e)) / 2)
        e->view_x = (VIEW.w * TILE_SIZE / tile_size(e)) / 2;
    if (e->view_y < (VIEW.h * TILE_SIZE / tile_size(e)) / 2)
        e->view_y = (VIEW.h * TILE_SIZE / tile_size(e)) / 2;
    if (e->view_x > (e->g->map.w * TILE_SIZE) - (VIEW.w * TILE_SIZE / tile_size(e)) / 2)
        e->view_x = (e->g->map.w * TILE_SIZE) - (VIEW.w * TILE_SIZE / tile_size(e)) / 2;
    if (e->view_y > (e->g->map.h * TILE_SIZE) - (VIEW.h * TILE_SIZE / tile_size(e)) / 2)
        e->view_y = (e->g->map.h * TILE_SIZE) - (VIEW.h * TILE_SIZE / tile_size(e)) / 2;
    t->x = t->prev_x = FX(e->view_x);
    t->y = t->prev_y = FX(e->view_y);
}

int editor_trackpad(void *context, int mx, int my, double dx, double dy, double magnify,
                    int pinch, int begin, int end, int buttons)
{
    Editor *e = context;
    int on_canvas = mx >= VIEW.x && mx < VIEW.x + VIEW.w && my >= VIEW.y && my < VIEW.y + VIEW.h;
    int blocked = e->menu || e->overview || e->details || e->library || e->naming || e->help ||
                  e->checking || e->bridge_report || e->bot_open || e->trig_open || e->palette ||
                  e->recovery_pending || e->confirm;
    if (!on_canvas || blocked) {
        e->trackpad_x = e->trackpad_y = e->trackpad_magnify = 0;
        return 0;
    }
    if (buttons || e->drag) {
        e->trackpad_x = e->trackpad_y = e->trackpad_magnify = 0;
        return 1;
    }

    int changed = 0;
    if (pinch) {
        const double step = 0.18;
        if (begin) e->trackpad_magnify = 0;
        e->trackpad_magnify += magnify;
        while (e->trackpad_magnify >= step || e->trackpad_magnify <= -step) {
            int dir = e->trackpad_magnify > 0 ? 1 : -1;
            int old_size = tile_size(e), cam_x, cam_y;
            canvas_camera(e, &cam_x, &cam_y);
            zoom_step(e, dir);
            e->trackpad_magnify -= dir * step;
            int size = tile_size(e);
            if (size == old_size) {
                e->trackpad_magnify = 0;
                break;
            }
            int x = mx - VIEW.x, y = my - VIEW.y;
            e->view_x = (cam_x + x) * TILE_SIZE / old_size + (VIEW.w / 2 - x) * TILE_SIZE / size;
            e->view_y = (cam_y + y) * TILE_SIZE / old_size + (VIEW.h / 2 - y) * TILE_SIZE / size;
            set_view(e);
            changed = 1;
        }
        if (end) e->trackpad_magnify = 0;
    } else {
        if (begin) e->trackpad_x = e->trackpad_y = 0;
        e->trackpad_x -= dx * TILE_SIZE / tile_size(e);
        e->trackpad_y -= dy * TILE_SIZE / tile_size(e);
        int px = (int)e->trackpad_x, py = (int)e->trackpad_y;
        e->trackpad_x -= px;
        e->trackpad_y -= py;
        if (px || py) {
            e->view_x += px;
            e->view_y += py;
            set_view(e);
            changed = 1;
        }
    }

    if (changed) {
        int cam_x, cam_y;
        canvas_camera(e, &cam_x, &cam_y);
        int x = (mx - VIEW.x + cam_x) / tile_size(e);
        int y = (my - VIEW.y + cam_y) / tile_size(e);
        e->cx = x < e->g->map.w ? x : e->g->map.w - 1;
        e->cy = y < e->g->map.h ? y : e->g->map.h - 1;
        e->mouse_tile = 1;
    }
    return 1;
}

static void place_camera(Editor *e)                   /* centre the view on the cursor */
{
    e->view_x = e->cx * TILE_SIZE + TILE_SIZE / 2;
    e->view_y = e->cy * TILE_SIZE + TILE_SIZE / 2;
    set_view(e);
}

static void keep_cursor_in_view(Editor *e)            /* nudge the view when the keys walk off it */
{
    int sx = e->cx * TILE_SIZE + TILE_SIZE / 2 - e->view_x, sy = e->cy * TILE_SIZE + TILE_SIZE / 2 - e->view_y;
    int mx = (VIEW.w * TILE_SIZE / tile_size(e)) / 2 - 32, my = (VIEW.h * TILE_SIZE / tile_size(e)) / 2 - 32;
    if (sx < -mx) e->view_x += sx + mx;
    if (sx > mx)  e->view_x += sx - mx;
    if (sy < -my) e->view_y += sy + my;
    if (sy > my)  e->view_y += sy - my;
    set_view(e);
}

/* L: the sets of modes a map can be made for (the map file's modes= line; the menu offers it for those) */
static const char *const ed_modes[6] = { NULL, "flag", "conquest", "deathmatch,warlord", "annihilation", "annihilation,deathmatch,warlord" };
static const char *const ed_modes_say[6] = { "MODES: ANY (CAMPS)", "MODES: CAPTURE THE FLAG", "MODES: CONQUEST",
                                             "MODES: TEAM DEATHMATCH, WARLORD", "MODES: ANNIHILATION", "MODES: EVERY ARENA FIGHT" };

/* the map as text, with its modes= line (the menu's: not the game's) */
static unsigned map_text(Editor *e, char *buf, unsigned cap)
{
    unsigned n = mapfile_save_draft(&e->g->map, e->g->bases, (Biome)e->g->biome, e->name, buf, cap);
    char *nl;
    if (!n || e->g->map.custom_bases || !e->modes || !(nl = strchr(buf, '\n')) || !(nl = strchr(nl + 1, '\n'))) return n;
    {
        char line[64];
        unsigned len = (unsigned)snprintf(line, sizeof line, "modes=%s\n", ed_modes[e->modes]);
        if (n + len >= cap) return n;
        memmove(nl + 1 + len, nl + 1, strlen(nl + 1) + 1);
        memcpy(nl + 1, line, len);
        return n + len;
    }
}

/* the map again from its text (the camps built, or not: an arena) */
static void rebuild(Editor *e)
{
    if (!map_text(e, text_buf, sizeof text_buf)) return;
    game_init_map(e->g, e->seed, text_buf);
    tidy(e->g);
}

/* P, O: a point at the cursor, or none if there's one there already; how many now (-1: full) */
static int toggle_point(int16_t *xs, int16_t *ys, uint8_t *n, int most, int cx, int cy)
{
    int k;
    for (k = 0; k < *n; k++)
        if (abs(xs[k] - cx) <= 1 && abs(ys[k] - cy) <= 1) {   /* there: it goes */
            for (; k + 1 < *n; k++) { xs[k] = xs[k + 1]; ys[k] = ys[k + 1]; }
            (*n)--;
            return 0;
        }
    if (*n >= most) return -1;
    xs[*n] = (int16_t)cx; ys[*n] = (int16_t)cy; (*n)++;
    return 1;
}

static int in_base(const Game *g, int x, int y);         /* (below) */

/* New maps start with bare ground and editable team areas. */
static void make_empty(Editor *e, int size)
{
    Game *g = e->g;
    Map *m = &g->map;
    int x, y, time = m->time, music = m->music, weather = m->weather, has_weather = m->has_weather;
    int players = m->custom_bases ? m->players : 2, mode = m->custom_bases ? m->mode : MAP_MODE_CLASSIC;
    MapDetails details = m->details;
    memset(m, 0, sizeof *m);
    m->details = details;
    map_set_size(m, size);
    m->time = (uint8_t)time;
    m->music = (uint8_t)music;
    m->weather = (uint8_t)weather;
    m->has_weather = (uint8_t)has_weather;
    for (y = 0; y < m->h; y++)
        for (x = 0; x < m->w; x++)
            map_set(m, x, y, x && y && x < m->w - 1 && y < m->h - 1 ? TILE_SAND : TILE_ROCK);
    map_custom_begin(m, g->bases, players, mode);
    e->modes = 0;
    e->mark = 0;
    e->cx = m->w / 2;
    e->cy = m->h / 2;
    tidy(g);
    place_camera(e);
}

static const char *draft_prefix(void)
{
    static char prefix[1100];
    snprintf(prefix, sizeof prefix, "%srecovery", maps_user_dir());
    return prefix;
}

static int editor_load_game(Game *g, const char *text, uint32_t seed, int draft)
{
    Biome biome = BIOME_CLASSIC;
    if (!draft) return game_init_map(g, seed, text);
    memset(g, 0, sizeof *g);
    if (mapfile_load_draft(&g->map, g->bases, &biome, NULL, 0, text, seed)) return -1;
    g->biome = (uint8_t)biome;
    return 0;
}
static void menu_count_rows(void);
static void editor_open_impl(Editor *e, Game *g, const char *text, const char *path, int user, uint32_t seed, int biome, int draft)
{
    char saved_path[sizeof e->path];
    menu_count_rows();
    snprintf(saved_path, sizeof saved_path, "%s", path ? path : "");
    memset(e, 0, sizeof *e);
    bot_clear_current();
    history_generation++;
    map_history_free(&history);
    map_history_init(&history, 16 * 1024 * 1024);
    if (draft)
        history.saved = ~0u; /* A recovered draft has no saved state to undo back to. */
    map_bridge_check_cancel(bridge_job);
    bridge_job = NULL;
    map_check_cancel(check_job);
    check_job = NULL;
    diff_name[0] = 0;
    map_reach_cancel(reach_job);
    reach_job = NULL;
    e->layer_locks = MAP_LAYER_ZONES;
    map_crossing_check_cancel(river_check_job);
    river_check_job = NULL;
    e->g = g;
    e->seed = seed;
    e->brush = 1;
    e->river_banks = e->bridge_approaches = 1;
    e->scatter_density = 60;
    e->scatter_spacing = 2;
    e->show_time = e->show_weather = 1;
    e->detail_edit = -1;
    if (!text || editor_load_game(g, text, seed, draft) != 0) {
        memset(g, 0, sizeof *g);
        g->biome = (uint8_t)biome;
        snprintf(e->name, sizeof e->name, "New map");
        make_empty(e, SIZE_LARGE);
        text = NULL;
    } else {
        if (draft) mapfile_load_draft(&g->map, g->bases, NULL, e->name, sizeof e->name, text, seed);
        else mapfile_load(&g->map, g->bases, NULL, e->name, sizeof e->name, text, seed);
        g->map.weather = (uint8_t)weather_visual((Biome)g->biome, g->map.weather);
        {   /* (its modes= line: which of L's sets) */
            const char *ml = strstr(text, "\nmodes=");
            int k;
            if (ml) {
                char v[64];
                int n = 0;
                ml += 7;
                while (ml[n] && ml[n] != '\n' && n < 63) { v[n] = ml[n]; n++; }
                v[n] = 0;
                for (k = 1; k < 6; k++) if (!strcmp(v, ed_modes[k])) e->modes = k;
                if (!e->modes) e->modes = strstr(v, "annihilation") ? 4 : strstr(v, "conquest") ? 2 : strstr(v, "deathmatch") ? 3 : 1;
            }
        }
        if (user && saved_path[0]) snprintf(e->path, sizeof e->path, "%s", saved_path);
        e->user = user && saved_path[0];
        if (g->map.arena) {
            e->cx = g->map.spawn_tx[0];
            e->cy = g->map.spawn_ty[0];
        } else {
            e->cx = (g->bases[TEAM_PLAYER].x0 + g->bases[TEAM_PLAYER].x1) / 2;
            e->cy = g->bases[TEAM_PLAYER].y0 - 4 > 2 ? g->bases[TEAM_PLAYER].y0 - 4 : g->bases[TEAM_PLAYER].y1 + 8;
        }
    }
    e->autosave_at = SDL_GetTicks();
    if (!text) e->recovery_pending = recovery_read(draft_prefix(), text_buf, sizeof text_buf);
    map_normalize_surfaces(&g->map, (Biome)g->biome, g->biome == BIOME_CLASSIC || (g->map.custom_bases && g->map.mode == MAP_MODE_CLASSIC));
    tidy(g);
    place_camera(e);

}

void editor_open(Editor *e, Game *g, const char *text, const char *path, int user, uint32_t seed, int biome)
{ editor_open_impl(e, g, text, path, user, seed, biome, 0); }

static int in_base(const Game *g, int x, int y)
{
    int k;
    for (k = 0; k < 2; k++) {
        const Base *b = &g->bases[k];
        if (x >= b->x0 - 1 && x <= b->x1 + 1 && y >= b->y0 - 1 && y <= b->y1 + 5) return 1;
    }
    return 0;
}

static void remove_structure(Map *m, int sid)
{
    Structure *st = &m->st[sid - 1];
    const StructInfo *si = &struct_info[st->type];
    int x, y;
    for (y = st->y; y < st->y + si->h; y++)
        for (x = st->x; x < st->x + si->w; x++)
            if (m->sid[y][x] == sid) map_set(m, x, y, TILE_SAND);
    st->type = ST_NONE;
}

static void paint_tile(Editor *e, int x, int y, TileType t)
{
    Map *m = &e->g->map;
    if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1 || (!m->custom_bases && in_base(e->g, x, y))) return;
    if ((t == TILE_BRIDGE || t == TILE_WRECK) && !map_water_depth(m->type[y][x]) && m->type[y][x] != TILE_BRIDGE)
        return;                                          /* (over water only) */
    if (m->sid[y][x]) { remove_structure(m, m->sid[y][x]); e->dirty = 1; }
    if (m->type[y][x] != (uint8_t)t) { map_set(m, x, y, t); e->dirty = 1; }
}

/* the Shore brush: deep water under the brush, then shallow water round any deep water near it, from
 * the ground that can take it (sand, roads, bushes, rubble, ice, oil: not rock, walls or buildings). The
 * ring is about half the brush wide, 1 to 3 tiles. With symmetry, every tile mirrored. */
static int shore_ground(int t)
{
    return t == TILE_SAND || t == TILE_ROAD || t == TILE_STUMP || t == TILE_TREE || t == TILE_RUBBLE ||
           t == TILE_RUINS || t == TILE_CANOPY || t == TILE_ICE || t == TILE_OIL;
}

static void shore_put(Editor *e, int x, int y, TileType t)
{
    char error[64];
    if (!e->symmetry) { paint_tile(e, x, y, t); return; }
    if (!map_edit_stamp(&e->g->map, e->g->bases, x, y, 1, t, 0, e->symmetry, error)) e->dirty = 1;
}

int editor_shore_width(int brush) { return brush <= 2 ? 1 : brush <= 4 ? 2 : 3; }

static void shore_paint(Editor *e)
{
    Map *m = &e->g->map;
    int r = e->brush - 1, width = editor_shore_width(e->brush), x, y, dx, dy;
    int x0 = e->cx - r / 2 - (r & 1), y0 = e->cy - r / 2 - (r & 1), x1 = e->cx + r / 2, y1 = e->cy + r / 2;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) shore_put(e, x, y, TILE_WATER);
    for (y = y0 - width; y <= y1 + width; y++)
        for (x = x0 - width; x <= x1 + width; x++) {
            int near = 0;
            if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1 || m->sid[y][x] || !shore_ground(m->type[y][x])) continue;
            for (dy = -width; dy <= width && !near; dy++)
                for (dx = -width; dx <= width && !near; dx++)
                    near = dx * dx + dy * dy <= width * width + width && map_get(m, x + dx, y + dy) == TILE_WATER;
            if (near) shore_put(e, x, y, TILE_SHALLOW);
        }
}

static int place(Editor *e, int type)
{
    Map *m = &e->g->map;
    const StructInfo *si = &struct_info[type];
    int x, y, x0 = e->cx, y0 = e->cy;
    int owner = map_editor_owner(m, e->g->bases, type, x0, y0);
    if (owner < 0) { say(e, "PLACE INSIDE A TEAM AREA"); return 0; }
    if (m->custom_bases && (type == ST_GARAGE || type == ST_FLAGHOUSE)) {
        if (type == ST_GARAGE && map_custom_count(m, owner, type) >= m->players / 2) {
            say(e, "THIS TEAM HAS ALL ITS GARAGES"); return 0;
        }
        if (type == ST_FLAGHOUSE && (!map_mode_has_flags(m->mode) || map_custom_count(m, owner, type))) {
            say(e, "FLAG BASE UNAVAILABLE"); return 0;
        }
    }
    for (y = y0; y < y0 + si->h; y++)
        for (x = x0; x < x0 + si->w; x++) {
            if (x < 1 || y < 1 || x >= e->g->map.w - 1 || y >= e->g->map.h - 1 || (!m->custom_bases && in_base(e->g, x, y))) {
                say(e, "NOT ON A BASE OR THE EDGE");
                return 0;
            }
            if (m->sid[y][x] || m->type[y][x] == TILE_WATER || m->type[y][x] == TILE_CRATER || m->type[y][x] == TILE_ROCK || m->type[y][x] == TILE_WALL) {
                say(e, "SOMETHING IS IN THE WAY");
                return 0;
            }
        }
    {
        int i, old_count = m->num_st, placed;
        for (i = 0; i < old_count && m->st[i].type != ST_NONE; i++) {}
        m->num_st = i;
        placed = map_place_structure(m, (StructType)type, x0, y0, owner);
        if (m->num_st < old_count) m->num_st = old_count;
        if (placed < 0) { say(e, "THE MAP IS FULL"); return 0; }
    }
    e->dirty = 1;
    return 1;
}

static void undo_push(Editor *e) {
    map_history_commit(&history, e->g, e->name, e->modes);
    if (map_history_begin(&history, e->g, e->name, e->modes))
        say(e, "UNDO UNAVAILABLE - NOT ENOUGH MEMORY");
    map_check_cancel(check_job);
    check_job = NULL;
    e->validation_pending = 0;
    e->check_overlay = 0;
    e->paste_x = -10000;
    e->heat_stale = 1;
    e->heat_refresh = 1;
}
static void undo(Editor *e, int redo) {
    if (map_history_move(&history, e->g, e->name, &e->modes, redo)) {
        e->selected = e->paste = e->shape_stage = 0;
        e->dirty = map_history_dirty(&history);
        e->check_overlay = 0;
        map_check_cancel(check_job);
        check_job =
            map_check_begin(e->g, &e->check, e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        e->validation_pending = check_job != NULL;
        e->paste_x = -10000;
        tidy(e->g);
        set_view(e);
        switch_category(e, 0);
        say(e, redo ? "REDONE" : "UNDONE");
    } else
        say(e, redo ? "NOTHING TO REDO" : "NOTHING TO UNDO");
}

/* ---- the fill and the clipboard ------------------------------------------------------------ */
/* the ground of one kind, from the cursor out (and its mirror, with symmetry): one undo step, the
 * same rules as the brush and shapes (no base ground, buildings or blocked spawns; the world's ground) */
static void fill(Editor *e, TileType t)
{
    char error[64], done[48];
    if (map_fill_mask(&e->g->map, e->g->bases, e->cx, e->cy, (int)t, e->symmetry, &shape_mask, error) ||
        map_shape_paint(&e->g->map, e->g->bases, &shape_mask, (int)t, e->g->biome, 0, error)) {
        say(e, error);
        return;
    }
    undo_push(e);
    map_shape_paint(&e->g->map, e->g->bases, &shape_mask, (int)t, e->g->biome, 1, error);
    e->dirty = 1;
    snprintf(done, sizeof done, "FILLED %d TILES - ONE UNDO STEP", shape_mask.count);
    say(e, done);
}

static int copy_selection(Editor *e, MapSelection r, char error[64])
{
    if (e->terrain_only) return map_clip_copy_terrain(&clip, &e->g->map, e->g->bases, r, error);
    if (e->layer_locks != MAP_LAYER_ZONES)
        return map_clip_copy_layers(&clip, &e->g->map, e->g->bases, r,
                                    MAP_LAYER_ALL & ~e->layer_locks, error);
    return map_clip_copy(&clip, &e->g->map, r.x0, r.y0, r.x1, r.y1, error);
}

static void copy_rect(Editor *e, int x0, int y0, int x1, int y1) {
    char error[64];
    if (copy_selection(e, (MapSelection){x0, y0, x1, y1}, error))
        say(e, error);
    else {
        e->selection =
            (MapSelection){x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, x0 > x1 ? x0 : x1, y0 > y1 ? y0 : y1};
        e->selected = 1;
        char text[64];
        snprintf(text, sizeof text, "%s %d X %d; V PREVIEWS PASTE",
                 clip.terrain_only ? "COPIED GROUND" : "COPIED", clip.w, clip.h);
        say(e, text);
    }
    e->paste_x = -10000;
}
static void paste(Editor *e) {
    if (!clip.w) {
        say(e, "COPY A SELECTION FIRST");
        return;
    }
    e->paste = 1;
    e->paste_move = 0;
    e->shape_stage = 0;
    e->mark = 0;
    e->paste_x = -10000;
    e->wait_fire = 1;
    say(e, "PASTE PREVIEW - FIRE APPLY; MINE CANCEL");
}
static void clip_transform(Editor *e, int turns, int h, int v) {
    if (e->paste_move) {
        say(e, "DUPLICATE THE SELECTION TO TRANSFORM IT");
        return;
    }
    char error[64];
    if (map_clip_transform(&clip, turns, h, v, error))
        say(e, error);
    else {
        e->paste_x = -10000;
        say(e, "TRANSFORMED - BUILDINGS KEEP THEIR FACING");
    }
}
static void paste_confirm(Editor *e) {
    char error[64];
    undo_push(e);
    if (paste_transaction(e, 1, error))
        say(e, error);
    else {
        e->dirty = 1;
        e->selection = (MapSelection){e->cx, e->cy, e->cx + clip.w - 1, e->cy + clip.h - 1};
        e->selected = 1;
        e->paste = 0;
        e->wait_fire = 1;
        e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
        if (clip.with_scripts && (clip.nzones || clip.ntrig)) {
            char line[64];
            snprintf(line, sizeof line, "PASTED WITH %d ZONE%s, %d TRIGGER%s", clip.nzones, clip.nzones == 1 ? "" : "S",
                     clip.ntrig, clip.ntrig == 1 ? "" : "S");
            say(e, line);
        } else say(e, "PASTED COMPLETE SELECTION");
    }
}

int editor_river_crossings(const Editor *e)
{
    return !e->menu && e->shape_stage == ED_TERRAIN_DRAFT &&
           tools[e->tool].kind == K_RIVER && river_crossings.count;
}

static void river_crossing_cycle(Editor *e)
{
    if (!river_crossings.count || !river_crossings.available) return;
    MapRiverCrossing choice = river_crossings.sites[e->river_crossing];
    choice.kind = (uint8_t)((choice.kind + 1) % (RIVER_GAP + 1));
    int i = 0;
    for (; i < e->river_choice_count; i++)
        if (e->river_choices[i].at.x == choice.at.x && e->river_choices[i].at.y == choice.at.y) break;
    if (i == RIVER_CROSSING_LIMIT) {
        say(e, "CROSSING CHOICE LIMIT REACHED; START A NEW RIVER");
        return;
    }
    if (i == e->river_choice_count) e->river_choice_count++;
    e->river_choices[i] = choice;
    e->shape_valid = -1;
}

static int terrain_preview(Editor *e, char error[64])
{
    int kind = tools[e->tool].kind;
    MapWaypoint points[MAP_WAYPOINTS];
    MapWaypoint cursor = {e->cx, e->cy};
    int n = e->waypoint_count;
    if (kind == K_BRIDGE_TEMPLATE)
        return map_bridge_plan(&e->g->map, e->g->bases, e->waypoints[0], cursor, e->brush > 1 ? 2 : 1,
                               e->bridge_wreck, e->bridge_approaches, e->symmetry, e->g->biome, &terrain_plan, error);
    memcpy(points, e->waypoints, (size_t)n * sizeof *points);
    if (e->waypoint_move >= 0) points[e->waypoint_move] = cursor;
    else if (n < MAP_WAYPOINTS && (points[n - 1].x != cursor.x || points[n - 1].y != cursor.y))
        points[n++] = cursor;
    if (kind == K_RIVER) {
        int result = map_river_plan(&e->g->map, e->g->bases, points, n, e->brush, e->river_banks,
                                    e->symmetry, e->g->biome, e->river_preset, e->river_choices, e->river_choice_count,
                                    &river_crossings, &terrain_plan, error);
        if (e->river_crossing >= river_crossings.count) e->river_crossing = 0;
        return result;
    }
    if (map_waypoint_mask(&e->g->map, points, n, e->brush, e->symmetry, &shape_mask, error)) {
        memset(&terrain_plan, 0, sizeof terrain_plan);
        return -1;
    }
    return map_path_plan(&e->g->map, e->g->bases, &shape_mask, e->g->biome, &terrain_plan);
}

static uint64_t river_gaps(void)
{
    uint64_t gaps = 0;
    for (int i = 0; i < river_crossings.count; i++)
        if (river_crossings.sites[i].kind == RIVER_GAP) gaps |= UINT64_C(1) << i;
    return gaps;
}

static void river_check_reset(Editor *e, int queued)
{
    map_crossing_check_cancel(river_check_job);
    river_check_job = NULL;
    memset(&river_warning, 0, sizeof river_warning);
    e->river_check_state = queued ? RIVER_CHECK_QUEUED : RIVER_CHECK_IDLE;
    e->river_warn_confirm = 0;
    e->river_check_due = e->frame + 8;
}

static void river_check_update(Editor *e, int active)
{
    if (!active) {
        if (e->river_check_state != RIVER_CHECK_IDLE) river_check_reset(e, 0);
        return;
    }
    if (e->river_check_state == RIVER_CHECK_QUEUED && (int32_t)(e->frame - e->river_check_due) >= 0) {
        river_check_job = map_crossing_check_begin(e->g, e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC,
                                     terrain_plan.tiles, river_crossings.group, river_gaps(),
                                     river_crossings.available ? TILE_SHALLOW : TILE_ROAD, &river_warning);
        if (!river_check_job) {
            river_warning.unavailable = 1;
            e->river_check_state = RIVER_CHECK_DONE;
        } else e->river_check_state = RIVER_CHECK_RUNNING;
    }
    if (river_check_job && map_crossing_check_step(river_check_job, 8192)) {
        map_crossing_check_cancel(river_check_job);
        river_check_job = NULL;
        e->river_check_state = RIVER_CHECK_DONE;
    }
}

static void terrain_confirm(Editor *e)
{
    char error[64];
    int kind = tools[e->tool].kind;
    int outdated = e->preview_x != e->cx || e->preview_y != e->cy ||
                   e->preview_width != e->brush || e->shape_valid < 0;
    int changes = terrain_preview(e, error);
    if (changes <= 0) { say(e, changes < 0 ? error : "NO TERRAIN TO CHANGE"); return; }
    if (kind == K_RIVER && river_gaps()) {
        if (outdated) river_check_reset(e, 1);
        if (e->river_check_state != RIVER_CHECK_DONE) {
            say(e, "WAIT FOR THE CROSSING ROUTE CHECK");
            return;
        }
        if (!e->river_warn_confirm && (river_warning.lost || river_warning.unavailable)) {
            e->river_warn_confirm = 1;
            say(e, river_warning.lost ? "ROUTES LOST - ENTER / START AGAIN TO APPLY" :
                                        "ROUTES UNVERIFIED - ENTER / START AGAIN TO APPLY");
            return;
        }
    }
    undo_push(e);
    map_terrain_apply(&e->g->map, &terrain_plan);
    e->shape_stage = 0;
    e->terrain_drag = 0;
    e->dirty = 1;
    e->wait_fire = 1;
    e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
    say(e, kind == K_RIVER ? "RIVER LAID - ONE UNDO STEP" :
           kind == K_PATH ? "ROAD LAID - ONE UNDO STEP" : "BRIDGE LAID - ONE UNDO STEP");
}

static int waypoint_at_cursor(const Editor *e)
{
    for (int i = e->waypoint_count - 1; i >= 0; i--)
        if (e->waypoints[i].x == e->cx && e->waypoints[i].y == e->cy) return i;
    return -1;
}

static void terrain_point(Editor *e)
{
    int kind = tools[e->tool].kind;
    if (e->shape_stage != ED_TERRAIN_DRAFT) {
        e->shape_stage = ED_TERRAIN_DRAFT;
        e->river_choice_count = e->river_crossing = 0;
        river_crossings.count = 0;
        e->waypoint_count = 0;
        e->waypoint_move = -1;
        e->terrain_drag = 0;
    } else if (kind == K_BRIDGE_TEMPLATE) {
        terrain_confirm(e);
        return;
    }
    if (e->waypoint_move >= 0) {
        e->waypoints[e->waypoint_move] = (MapWaypoint){e->cx, e->cy};
        e->waypoint_move = -1;
        e->shape_valid = -1;
        e->wait_fire = 1;
        return;
    }
    int n = e->waypoint_count;
    if (n && e->waypoints[n - 1].x == e->cx && e->waypoints[n - 1].y == e->cy) return;
    if (n == MAP_WAYPOINTS) { say(e, "WAYPOINT LIMIT REACHED"); return; }
    e->waypoints[n] = (MapWaypoint){e->cx, e->cy};
    e->waypoint_count++;
    e->wait_fire = 1;
    e->shape_valid = -1;
    if (!n) say(e, kind == K_BRIDGE_TEMPLATE ? "CHOOSE THE OPPOSITE BANK" : "CLICK OR FIRE TO ADD POINTS");
}

static int scatter_preview(Editor *e)
{
    return map_scatter_plan(&e->g->map, e->g->bases, (MapWaypoint){e->cx, e->cy}, e->brush,
                            e->scatter_density, e->scatter_spacing, scatter_tiles[e->scatter_tile],
                            e->symmetry, e->seed, &terrain_plan);
}

static void apply(Editor *e, int pressed)
{
    int k = tools[e->tool].kind, v = tools[e->tool].v, x, y, r = e->brush - 1;
    if (e->trig_pick) {                                  /* TRIGGERS: a place on the map, picked */
        if (pressed) {
            trig_pick_apply(e);
            e->wait_fire = 1;
            e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
        }
        return;
    }
    if (e->shape_stage == ED_TERRAIN_DRAFT ||
        ((k == K_PATH || k == K_RIVER || k == K_BRIDGE_TEMPLATE) && !e->shape_stage && !e->mark && !e->paste)) {
        if (pressed) terrain_point(e);
        return;
    }
    if (e->shape_stage == 3) {                           /* Fill Area, armed from the menu */
        if (pressed) {
            fill(e, (TileType)e->shape_tile);
            e->shape_stage = 0;
            e->wait_fire = 1;
            e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
        }
        return;
    }
    if (e->shape_stage) {
        shape_apply(e, pressed);
        return;
    }
    if (e->mark) {
        if (pressed) {
            copy_rect(e, e->mark_x, e->mark_y, e->cx, e->cy);
            e->mark = 0;
            e->wait_fire = 1;
            e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
        }
        return;
    }
    if (e->paste) {
        if (pressed)
            paste_confirm(e);
        return;
    }
    if (k == K_SCATTER) {
        if (scatter_preview(e)) {
            if (pressed || !history.active) undo_push(e);
            map_terrain_apply(&e->g->map, &terrain_plan);
            e->dirty = 1;
        }
        return;
    }
    if (k == K_SMOOTH) {                                 /* the Smooth brush: held, it keeps tidying */
        if (pressed) undo_push(e);
        if (map_smooth(&e->g->map, e->g->bases, e->cx, e->cy, e->brush, e->g->biome, e->symmetry)) e->dirty = 1;
        return;
    }
    if (k == K_SHORE) {                                  /* the Shore brush (with or without symmetry) */
        if (pressed) undo_push(e);
        shore_paint(e);
        return;
    }
    if (e->symmetry) {
        char error[64];
        if (pressed)
            undo_push(e);
        int xx = e->cx, yy = e->cy;
        if (k == K_TILE) {
            xx -= r / 2 + (r & 1);
            yy -= r / 2 + (r & 1);
        }
        if (k != K_STRUCT || pressed) {
            if (map_edit_stamp(&e->g->map, e->g->bases, xx, yy, k == K_TILE ? e->brush : 1,
                               k == K_ERASE ? TILE_SAND : v, k == K_STRUCT ? v : 0, e->symmetry, error))
                say(e, error);
            else
                e->dirty = 1;
        }
        return;
    }
    if (pressed) undo_push(e);                           /* (each stroke can be undone) */
    if (k == K_TILE) {
        for (y = e->cy - r / 2 - (r & 1); y <= e->cy + r / 2; y++)
            for (x = e->cx - r / 2 - (r & 1); x <= e->cx + r / 2; x++)
                paint_tile(e, x, y, (TileType)v);
    } else if (k == K_ERASE) {
        Map *m = &e->g->map;
        if (m->sid[e->cy][e->cx] && (m->custom_bases || !in_base(e->g, e->cx, e->cy))) { remove_structure(m, m->sid[e->cy][e->cx]); e->dirty = 1; }
        else paint_tile(e, e->cx, e->cy, TILE_SAND);
    } else if (pressed && k == K_STRUCT) {
        place(e, v);
    }
}

const char *editor_test_map(Editor *e)
{
    const char *error = map_custom_error(&e->g->map, e->g->bases);
    if (error) { say(e, error); return NULL; }
    return map_text(e, text_buf, sizeof text_buf) ? text_buf : NULL;
}

int editor_test_setup(Editor *e, const char *map_text, MatchSetup *out)
{
    return map_test_setup(map_text, e->g->map.arena, e->seed, test_opts.team, test_opts.allies, test_opts.foes,
                          test_opts.level, out);
}

int editor_save(Editor *e)
{
    if (!editor_test_map(e)) return -1;
    if (!e->user || !e->path[0]) {                       /* a new file of your own */
        int i;
        for (i = 1; i < 1000; i++) {
            FILE *f;
            snprintf(e->path, sizeof e->path, "%smymap_%03d.ofpmap", maps_user_dir(), i);
            if ((f = fopen(e->path, "rb")) == NULL) break;
            fclose(f);
        }
        if (!strcmp(e->name, "New map") || !e->name[0]) {
            snprintf(e->name, sizeof e->name, "My map %d", i);
            map_text(e, text_buf, sizeof text_buf);
        }
        e->user = 1;
    }
    if (maps_write(e->path, text_buf) != 0) { say(e, "COULD NOT SAVE"); return -1; }
    e->dirty = 0;
    recovery_clear(draft_prefix());
    map_history_commit(&history, e->g, e->name, e->modes);
    map_history_saved(&history);
    editor_recent_add(maps_editor_dir(), e->path);
    say(e, "SAVED");
    return 0;
}

void editor_notice(Editor *e, const char *msg) { say(e, msg); }

void editor_resume_test(Editor *e, InputBits nav, int mx, int my, int buttons)
{
    e->blocked_nav = nav;
    e->blocked_buttons = buttons;
    e->prev = 0;
    e->next_step = 0;
    e->drag = e->mouse_tile = e->last_buttons = 0;
    e->last_mx = mx;
    e->last_my = my;
    say(e, "BACK FROM TEST RUN");
}

enum { CHECK_TOP = 137, CHECK_ROW_H = 9 };
static const SDL_Rect CHECK_JUMP = { 13, 194, 129, 13 }, CHECK_BACK = { 299, 194, 72, 13 }, CHECK_ROUTES = { 150, 194, 140, 13 };
static const char mode_auto_notice[] = "MODE SET TO CAPTURE THE FLAG";

int editor_check(Editor *e)
{
    int mode = e->modes == 2 || (!e->modes && e->g->map.num_points) ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC;
    map_check_playability(e->g, &e->check, mode);
    e->check_overlay = 1;
    e->check_row = e->check_scroll = 0;
    return e->check.errors;
}

enum {
    E_CLOSED,
    E_MAIN,
    E_FILE,
    E_OPTIONS,
    E_NETWORK,
    E_OPEN,
    E_EDIT,
    E_TRANSFORM,
    E_TEMPLATES,
    E_SELECTION,
    E_SHAPES,
    E_VIEW,
    E_TEST,
    E_RANDOM
};
enum { E_SHOW_FILE = 1, E_SHOW_OPTIONS, E_SHOW_NETWORK, E_SHOW_OPEN, E_BACK, E_RESUME, E_EXIT, E_APPLY, E_LOAD,
       E_WORLD, E_WEATHER, E_TIME, E_MUSIC, E_SIZE, E_MODE, E_PLAYERS, E_CLOUD_BACKUP, E_CLOUD_LIBRARY,
       E_TEST_SHOW, E_TEST_TEAM, E_TEST_ALLIES, E_TEST_FOES, E_TEST_LEVEL,
       E_BRIDGES, E_TRIGGERS, E_RANDOM_SHOW, E_GEN_SEED, E_GEN_WATER, E_GEN_FOREST, E_GEN_ROCKS, E_GEN_ROADS, E_GEN_BUILDINGS, E_GEN_SYMMETRY };
enum {
    E_EDIT_SHOW = 1024,
    E_CLIP_COPY,
    E_CLIP_PASTE,
    E_CLIP_ROTATE,
    E_CLIP_HALF,
    E_CLIP_H,
    E_CLIP_V,
    E_TRANSFORM_SHOW,
    E_SYMMETRY,
    E_TEMPLATES_SHOW,
    E_TEMPLATE_FLAG,
    E_TEMPLATE_CONQUEST,
    E_TEMPLATE_TDM,
    E_UNDO,
    E_REDO,
    E_BOT_TEST,
    E_SELECTION_SHOW,
    E_SHAPES_SHOW,
    E_SELECT,
    E_CUT,
    E_MOVE,
    E_DUPLICATE,
    E_DELETE_SELECTION,
    E_REPLACE_SELECTION,
    E_SHAPE_LINE,
    E_SHAPE_RECT,
    E_SHAPE_CIRCLE,
    E_SHAPE_FILLED_RECT,
    E_SHAPE_FILLED_CIRCLE,
    E_FILL,
    E_PICK,
    E_VIEW_SHOW,
    E_ZOOM_OUT,
    E_ZOOM_IN,
    E_GRID,
    E_COVERAGE,
    E_PREFABS,
    E_RECENT,
    E_VERSIONS,
    E_SAVE_AS, E_CAMPAIGN_BRANCHES,
    E_INSPECT,
    E_DIFF, E_TERRAIN_ONLY, E_RESTORE_AREA, E_BRIDGE_OUT, E_REACH,
    E_LOCK_GROUND, E_LOCK_BUILDINGS, E_LOCK_ZONES
};
enum { MENU_X = 42, MENU_Y = 25, MENU_W = 300, MENU_TOP = 52, MENU_ROW = 15, OPEN_VISIBLE = 8, MENU_VISIBLE = 9, MENU_ROWS_MAX = 14 };
static const struct {
    const char *name;
    int action;
} menu_rows[][MENU_ROWS_MAX] = {
    [E_MAIN] = {{"FILE  >", E_SHOW_FILE},
                {"OPTIONS  >", E_SHOW_OPTIONS},
                {"NETWORK  >", E_SHOW_NETWORK},
                {"TEST & VALIDATE  >", E_TEST_SHOW},
                {"TRIGGERS  >", E_TRIGGERS},
                {"EDITING TOOLS  >", E_EDIT_SHOW},
                {"BOT PLAYTEST  >", E_BOT_TEST},
                {"BACK TO EDITOR", E_RESUME},
                {"BACK TO MAIN MENU", E_EXIT}},
    [E_FILE] = {{"OPEN  >", E_SHOW_OPEN},
                {"SAVE", SDLK_F2},
                {"SAVE AS / SEPARATE COPY", E_SAVE_AS},
                {"RECENT MAPS", E_RECENT},
                {"NAMED VERSIONS", E_VERSIONS},
                {"PREFAB LIBRARY", E_PREFABS},
                {"RANDOM MAP  >", E_RANDOM_SHOW},
                {"ERASE MAP", SDLK_c},
                {"CAMPAIGN BRANCHES", E_CAMPAIGN_BRANCHES},
                {"BACK", E_BACK}},
    [E_OPTIONS] = {{"SET WORLD", E_WORLD},
                   {"SET WEATHER", E_WEATHER},
                   {"SET TIME OF DAY", E_TIME},
                   {"SOUNDTRACK", E_MUSIC},
                   {"SET SIZE", E_SIZE},
                   {"GAME MODE", E_MODE},
                   {"PLAYERS", E_PLAYERS},
                   {"BRIDGES", E_BRIDGES},
                   {"APPLY", E_APPLY},
                   {"BACK", E_BACK}},
    [E_NETWORK] = {{"BACK UP PRIVATELY", E_CLOUD_BACKUP},
                   {"PRIVATE CLOUD LIBRARY", E_CLOUD_LIBRARY},
                   {"PUBLISH / SHARE MAP", SDLK_F8},
                   {"BACK", E_BACK}},
    [E_EDIT] = {{"UNDO", E_UNDO},
                {"REDO", E_REDO},
                {"COPY SELECTION", E_CLIP_COPY},
                {"PASTE PREVIEW", E_CLIP_PASTE},
                {"TRANSFORM CLIPBOARD  >", E_TRANSFORM_SHOW},
                {"SYMMETRY", E_SYMMETRY},
                {"STARTER LAYOUTS  >", E_TEMPLATES_SHOW},
                {"MORE TOOLS  >", E_SELECTION_SHOW},
                {"BACK", E_BACK}},
    [E_TRANSFORM] = {{"ROTATE 90", E_CLIP_ROTATE},
                     {"ROTATE 180", E_CLIP_HALF},
                     {"MIRROR LEFT / RIGHT", E_CLIP_H},
                     {"MIRROR TOP / BOTTOM", E_CLIP_V},
                     {"BACK", E_BACK}},
    [E_TEMPLATES] = {{"CAPTURE THE FLAG", E_TEMPLATE_FLAG},
                     {"CONQUEST", E_TEMPLATE_CONQUEST},
                     {"TEAM DEATHMATCH", E_TEMPLATE_TDM},
                     {"BACK", E_BACK}},
    [E_SELECTION] = {{"SELECT AREA", E_SELECT},
                     {"CUT", E_CUT},
                     {"MOVE PREVIEW", E_MOVE},
                     {"DUPLICATE PREVIEW", E_DUPLICATE},
                     {"DELETE SELECTION", E_DELETE_SELECTION},
                     {"REPLACE TERRAIN WITH TOOL", E_REPLACE_SELECTION},
                     {"DRAW SHAPES  >", E_SHAPES_SHOW},
                     {"OBJECT INSPECTOR", E_INSPECT},
                     {"TERRAIN ONLY", E_TERRAIN_ONLY},
                     {"RESTORE VERSION AREA", E_RESTORE_AREA},
                     {"LOCK GROUND LAYER", E_LOCK_GROUND},
                     {"LOCK BUILDINGS LAYER", E_LOCK_BUILDINGS},
                     {"LOCK ZONES LAYER", E_LOCK_ZONES},
                     {"BACK", E_BACK}},
    [E_SHAPES] = {{"LINE", E_SHAPE_LINE},
                  {"RECTANGLE", E_SHAPE_RECT},
                  {"CIRCLE", E_SHAPE_CIRCLE},
                  {"FILLED RECTANGLE", E_SHAPE_FILLED_RECT},
                  {"FILLED CIRCLE", E_SHAPE_FILLED_CIRCLE},
                  {"FILL AREA", E_FILL},
                  {"EYEDROPPER", E_PICK},
                  {"CANVAS VIEW  >", E_VIEW_SHOW},
                  {"BACK", E_BACK}},
    [E_VIEW] = {{"ZOOM OUT", E_ZOOM_OUT},
                {"ZOOM IN", E_ZOOM_IN},
                {"TOGGLE TILE GRID", E_GRID},
                {"TURRET COVERAGE", E_COVERAGE},
                {"CHANGES SINCE A VERSION", E_DIFF},
                {"SPAWN REACHABILITY", E_REACH},
                {"BACK", E_BACK}},
    [E_TEST] = {{"TEST FROM THE START", SDLK_F9},
                {"TEST FROM THE CURSOR", SDLK_F10},
                {"PLAY AS", E_TEST_TEAM},
                {"BOTS WITH YOU", E_TEST_ALLIES},
                {"BOTS AGAINST YOU", E_TEST_FOES},
                {"BOT LEVEL", E_TEST_LEVEL},
                {"VALIDATE MAP", SDLK_F7},
                {"BRIDGE OUT AT CURSOR", E_BRIDGE_OUT},
                {"BACK", E_BACK}},
    [E_RANDOM] = {{"GENERATE NEW MAP", SDLK_g},
                  {"SEED (FIRE: BUILD IT)", E_GEN_SEED},
                  {"WATER", E_GEN_WATER},
                  {"FOREST", E_GEN_FOREST},
                  {"ROCKS", E_GEN_ROCKS},
                  {"ROADS", E_GEN_ROADS},
                  {"BUILDINGS", E_GEN_BUILDINGS},
                  {"SYMMETRY", E_GEN_SYMMETRY},
                  {"BACK", E_BACK}}};
static int menu_counts[E_RANDOM + 1];                 /* (counted from menu_rows: rows to the first empty one) */
static MapEntry open_maps[MAPS_MAX];
static int open_count;

static int menu_visible(const Editor *e) { return e->menu == E_OPEN ? OPEN_VISIBLE : MENU_VISIBLE; }
static int menu_first(const Editor *e)            /* the first row in view: the chosen one kept in sight */
{
    int vis = menu_visible(e);
    return e->msel >= vis ? e->msel - vis + 1 : 0;
}
static void menu_count_rows(void)
{
    int m, r;
    if (menu_counts[E_MAIN]) return;
    for (m = E_MAIN; m <= E_RANDOM; m++) {
        for (r = 0; r < MENU_ROWS_MAX && menu_rows[m][r].name; r++) {}
        menu_counts[m] = r;
    }
}

static void editor_page(Editor *e, int page)
{
    menu_count_rows();
    e->menu = page;
    e->msel = 0;
    e->drag = e->overview = 0;
}

static void inspector_begin(Editor *e) {
    e->inspector = 1;
    e->help = 0;
    e->inspect_index = map_object_at(&e->g->map, e->cx, e->cy);
    e->paste = e->mark = e->shape_stage = e->selected = 0;
    e->drag = 0;
    e->next_step = 0;
    editor_page(e, E_CLOSED);
    e->wait_fire = 1;
}
static int check_jump_available(const Editor *e)
{
    return e->check.count && map_issue_has_location(&e->g->map, &e->check.issues[e->check_row]);
}

static void check_input(Editor *e, InputBits pressed, int key, int click, int mx, int my, int wheel)
{
    SDL_Point p = { mx, my };
    int row = e->check_row + !!((pressed & IN_DOWN) || key == SDLK_DOWN)
                          - !!((pressed & IN_UP) || key == SDLK_UP) - wheel;
    int accept = (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if (key == SDLK_F7 || key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE) ||
        (click && SDL_PointInRect(&p, &CHECK_BACK))) {
        e->checking = 0;
        e->wait_fire = 1;
        return;
    }
    if (click && mx >= 13 && mx < 371 && my >= CHECK_TOP && my < CHECK_TOP + CHECK_ROW_H * MAP_CHECK_ROWS) {
        int hit = e->check_scroll + (my - CHECK_TOP) / CHECK_ROW_H;
        if (hit < e->check.count) row = hit;
    }
    if ((pressed & (IN_LEFT | IN_RIGHT)) || key == SDLK_LEFT || key == SDLK_RIGHT ||
        (click && SDL_PointInRect(&p, &CHECK_ROUTES))) e->check_overlay = !e->check_overlay;
    if (!e->check.count) {
        if (accept) e->checking = 0;
        return;
    }
    e->check_row = row < 0 ? 0 : row >= e->check.count ? e->check.count - 1 : row;
    if (e->check_row < e->check_scroll) e->check_scroll = e->check_row;
    if (e->check_row >= e->check_scroll + MAP_CHECK_ROWS) e->check_scroll = e->check_row - MAP_CHECK_ROWS + 1;
    if ((accept || (click && SDL_PointInRect(&p, &CHECK_JUMP))) && check_jump_available(e)) {
        const MapIssue *issue = &e->check.issues[e->check_row];
        e->cx = issue->x;
        e->cy = issue->y;
        place_camera(e);
        e->checking = 0;
        editor_page(e, E_CLOSED);
        say(e, issue->text);
    }
    e->wait_fire = 1;
}

static void bridge_begin(Editor *e)
{
    if (map_get(&e->g->map, e->cx, e->cy) != TILE_BRIDGE) {
        say(e, "PLACE THE CURSOR ON AN INTACT BRIDGE");
        return;
    }
    bridge_job = map_bridge_check_begin(e->g, e->cx, e->cy,
                    e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC, &bridge_report);
    if (!bridge_job) {
        say(e, "THIS BRIDGE COULD NOT BE ANALYZED");
        return;
    }
    e->bridge_report = e->bridge_pending = 1;
    e->bridge_row = 0;
    e->wait_fire = 1;
}

static void bridge_input(Editor *e, InputBits pressed, int key, int wheel)
{
    if (key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE)) {
        map_bridge_check_cancel(bridge_job);
        bridge_job = NULL;
        e->bridge_report = e->bridge_pending = 0;
        return;
    }
    if (e->bridge_pending || !bridge_report.count) return;
    int row = e->bridge_row + !!((pressed & IN_DOWN) || key == SDLK_DOWN) -
              !!((pressed & IN_UP) || key == SDLK_UP) - wheel;
    e->bridge_row = row < 0 ? 0 : row >= bridge_report.count ? bridge_report.count - 1 : row;
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER || (pressed & IN_FIRE)) {
        const MapRouteMetric *metric = &bridge_report.losses[e->bridge_row].route;
        e->cx = metric->from_x;
        e->cy = metric->from_y;
        place_camera(e);
        e->bridge_report = 0;
        say(e, "START OF THE SELECTED ROUTE");
    }
}

static void restore_selected_area(Editor *e)
{
    if (!e->diff || !diff_name[0] || !e->selected) {
        say(e, "COMPARE A NAMED VERSION AND SELECT AN AREA");
        return;
    }
    char error[64];
    int changes = map_restore_area_layers(&e->g->map, e->g->bases, &diff_base, e->selection, e->g->biome,
                                          MAP_LAYER_ALL & ~e->layer_locks, 0, error);
    if (changes <= 0) {
        say(e, changes < 0 ? error : "NO CHANGES ON UNLOCKED LAYERS");
        return;
    }
    undo_push(e);
    if (map_restore_area_layers(&e->g->map, e->g->bases, &diff_base, e->selection, e->g->biome,
                                MAP_LAYER_ALL & ~e->layer_locks, 1, error) < 0)
        say(e, error);
    else {
        e->dirty = e->diff = 1;
        say(e, "AREA RESTORED - ONE UNDO STEP");
    }
}

static int editor_weather_allowed(const Editor *e)
{
    const Map *m = &e->g->map;
    return map_editor_allows_weather(m->custom_bases ? m->mode : -1, (Biome)e->g->biome);
}

static int option_weather_allowed(const Editor *e)
{
    const Map *m = &e->g->map;
    int mode = m->custom_bases || e->option_size != m->size ? e->option_mode : -1;
    return map_editor_allows_weather(mode, (Biome)e->option_world);
}

static int menu_row_enabled(const Editor *e, int row)
{
    return e->menu != E_OPTIONS || menu_rows[E_OPTIONS][row].action != E_WEATHER || option_weather_allowed(e);
}

static void option_change(Editor *e, int action, int delta)
{
    switch (action) {
    case E_WORLD: {
        int mode = e->option_mode;
        e->option_world = biome_step((Biome)e->option_world, delta);
        e->option_music = 0;
        e->option_mode = map_editor_mode_for_world(e->option_mode, (Biome)e->option_world);
        if (mode != e->option_mode) e->option_auto_mode = e->option_mode == MAP_MODE_FLAG;
        if (!option_weather_allowed(e) ||
            (e->option_weather && !weather_allowed((Biome)e->option_world, e->option_weather - 1)))
            e->option_weather = 0;
        break;
    }
    case E_WEATHER:
        if (option_weather_allowed(e)) {
            int current = e->option_weather ? e->option_weather - 1 : WEATHER_COUNT;
            int next = weather_step((Biome)e->option_world, current, delta, 1);
            e->option_weather = next == WEATHER_COUNT ? 0 : next + 1;
        }
        break;
    case E_MUSIC: e->option_music = soundtrack_step(e->option_world, e->option_music, delta); break;
    case E_TIME: e->option_time = (e->option_time + delta + TIME_COUNT) % TIME_COUNT; break;
    case E_SIZE:
        e->option_size = (e->option_size + delta + MAP_SIZES) % MAP_SIZES;
        e->option_players = map_custom_players(e->option_size, e->option_players, 0);
        break;
    case E_MODE:
        e->option_mode = (e->option_mode + delta + MAP_MODE_COUNT) % MAP_MODE_COUNT;
        e->option_auto_mode = 0;
        break;
    case E_PLAYERS: e->option_players = map_custom_players(e->option_size, e->option_players, delta); break;
    case E_BRIDGES: e->option_bridges_fixed = !e->option_bridges_fixed; break;
    }
}

static void apply_options(Editor *e)
{
    Map *m = &e->g->map;
    if (m->custom_bases && !map_mode_has_flags(e->option_mode) &&
        (map_custom_count(m, 0, ST_FLAGHOUSE) || map_custom_count(m, 1, ST_FLAGHOUSE))) {
        say(e, "REMOVE FLAG BUILDINGS BEFORE CHANGING MODE");
        return;
    }
    char resize_error[64];
    MapResizeInfo resize_info;
    if (e->option_size != m->size && map_edit_resize(e->g, e->option_size, 0, &resize_info, resize_error)) {
        say(e, resize_error);
        e->confirm = E_APPLY;
        e->confirm_yes = 0;
        return;
    }
    undo_push(e);
    if (e->option_size != m->size)
        map_edit_resize(e->g, e->option_size, 1, &resize_info, resize_error);
    e->selected = e->shape_stage = e->paste = 0;
    e->g->biome = (uint8_t)e->option_world;
    m->time = (uint8_t)e->option_time;
    m->has_weather = option_weather_allowed(e) && e->option_weather &&
                     weather_allowed((Biome)e->option_world, e->option_weather - 1);
    m->weather = m->has_weather ? (uint8_t)(e->option_weather - 1) : WEATHER_CLEAR;
    if (m->custom_bases) {
        m->mode = (uint8_t)e->option_mode;
        m->players = (uint8_t)e->option_players;
    }
    m->music = (uint8_t)e->option_music;
    m->bridges_fixed = (uint8_t)!!e->option_bridges_fixed;
    map_normalize_surfaces(m, (Biome)e->g->biome, e->g->biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC));
    e->g->weather = m->weather;
    switch_category(e, 0);
    e->dirty = 1;
    editor_page(e, E_MAIN);
    say(e, e->option_auto_mode && m->custom_bases ? mode_auto_notice : "MAP OPTIONS APPLIED");
}

static void open_map(Editor *e)
{
    MapEntry *entry = &open_maps[e->open_index];
    char *text = maps_read(entry->path);
    Map *map = malloc(sizeof *map);
    Base bases[2];
    map_set_next_size(SIZE_LARGE);
    if (text && map && mapfile_load_draft(map, bases, NULL, NULL, 0, text, e->seed) == 0) {
        editor_open_impl(e, e->g, text, entry->path, entry->user, e->seed, BIOME_CLASSIC, 1);
        e->dirty = 0;
        map_history_saved(&history);
        editor_recent_add(maps_editor_dir(), entry->path);
    } else
        say(e, "COULD NOT OPEN MAP");
    free(map);
    free(text);
}

/* a random map to start from (this size), from a seed and RANDOM MAP's amounts and symmetry: the same
 * seed and settings give the same map */
static void random_map(Editor *e, uint32_t seed)
{
    int players = e->g->map.custom_bases ? e->g->map.players : 2;
    int mode = e->g->map.custom_bases ? e->g->map.mode : MAP_MODE_CLASSIC;
    int music = e->g->map.music;
    char line[48];
    MapDetails details = e->g->map.details;
    undo_push(e);
    e->seed = seed;
    map_set_next_size(e->g->map.size);
    worldgen_set_next_style(&gen_style);
    game_init(e->g, e->seed, (Biome)e->g->biome);
    worldgen_set_next_style(NULL);
    map_custom_clear_generated_bases(&e->g->map, e->g->bases, players, mode);
    e->g->enhanced_rules = e->g->biome != BIOME_CLASSIC && mode != MAP_MODE_CLASSIC;
    game_prepare_surfaces(e->g, e->seed, 1);
    e->g->map.details = details;
    e->g->map.music = (uint8_t)music;
    map_set_next_size(SIZE_LARGE);
    tidy(e->g);
    switch_category(e, 0);
    e->dirty = 1;
    snprintf(line, sizeof line, "RANDOM MAP, SEED %u", (unsigned)seed);
    editor_page(e, E_CLOSED);                            /* (see it: the menu would cover it) */
    say(e, line);
}

static int editor_menu_input(Editor *e, InputBits pressed, int key, int mx, int my, int click)
{
    Map *m = &e->g->map;
    int action = 0, ok = (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER;
    int back = (pressed & IN_MINE) || key == SDLK_ESCAPE || key == ED_KEY_MENU;
    int dx = !!(pressed & IN_RIGHT) - !!(pressed & IN_LEFT);
    int dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP);
    if (e->confirm) {
        if (back) { e->confirm = 0; return 0; }
        if (dx || dy) e->confirm_yes = dx ? dx > 0 : !e->confirm_yes;
        if (click && my >= 111 && my < 131 && mx >= MENU_X + 8 && mx < MENU_X + MENU_W - 8) {
            e->confirm_yes = mx >= MENU_X + MENU_W / 2;
            ok = 1;
        }
        if (!ok) return 0;
        action = e->confirm_yes ? e->confirm : 0;
        e->confirm = 0;
    } else {
        int n = e->menu == E_OPEN ? open_count + 1 : menu_counts[e->menu];
        if (back) {
            editor_page(e, e->menu == E_MAIN ? E_CLOSED : e->menu == E_OPEN ? E_FILE : E_MAIN);
            return 0;
        }
        if (dy)
            do e->msel = (e->msel + n + dy) % n;
            while (!menu_row_enabled(e, e->msel));
        if (click && mx >= MENU_X && mx < MENU_X + MENU_W && my >= MENU_TOP) {
            int row = (my - MENU_TOP) / MENU_ROW;
            if (row < menu_visible(e)) {
                int first = menu_first(e);
                if (first + row < n && menu_row_enabled(e, first + row)) {
                    e->msel = first + row; ok = 1;
                }
            }
        }
        if (e->menu == E_OPEN) action = e->msel == open_count ? E_BACK : E_LOAD;
        else action = menu_rows[e->menu][e->msel].action;
        if (action >= E_TEST_TEAM && action <= E_TEST_LEVEL && (dx || ok)) {
            int d = dx ? dx : 1;
            if (action == E_TEST_TEAM) test_opts.team ^= 1;
            if (action == E_TEST_ALLIES) test_opts.allies = (test_opts.allies + d + MATCH_PLAYERS) % MATCH_PLAYERS;
            if (action == E_TEST_FOES) test_opts.foes = (test_opts.foes + d + MATCH_PLAYERS) % MATCH_PLAYERS;
            if (action == E_TEST_LEVEL) test_opts.level = AI_EASY + (test_opts.level - AI_EASY + d + 3) % 3;
            return 0;
        }
        if (action >= E_GEN_WATER && action <= E_GEN_SYMMETRY && (dx || ok)) {
            uint8_t *amount = action == E_GEN_WATER ? &gen_style.water : action == E_GEN_FOREST ? &gen_style.forest
                            : action == E_GEN_ROCKS ? &gen_style.rocks : action == E_GEN_ROADS ? &gen_style.roads
                            : action == E_GEN_BUILDINGS ? &gen_style.buildings : NULL;
            if (amount == &gen_style.water) {             /* 0% .. 200%, then 25% .. 200% with shallow shores */
                int k = gen_style.water / 25 + (gen_style.shores ? 8 : 0);
                k = (k + (dx ? dx : 1) + 17) % 17;
                gen_style.shores = (uint8_t)(k > 8);
                gen_style.water = (uint8_t)((k > 8 ? k - 8 : k) * 25);
            } else if (amount) *amount = (uint8_t)((*amount / 25 + (dx ? dx : 1) + 9) % 9 * 25);   /* 0, 25 ... 200 */
            else gen_style.symmetric ^= 1;
            return 0;
        }
        if (action == E_GEN_SEED && dx && !ok) {
            e->seed = (uint32_t)((e->seed % 100000u + 100000u + (uint32_t)dx) % 100000u);
            return 0;
        }
        if (action == E_COVERAGE && dx && !ok) {
            e->coverage = (e->coverage + 3 + dx) % 3;
            e->coverage_stale = 1;
            return 0;
        }
        if ((action >= E_WORLD && action <= E_PLAYERS) || action == E_BRIDGES) {
            if ((action != E_MODE && action != E_PLAYERS) || m->custom_bases || e->option_size != m->size)
                if (dx || ok) option_change(e, action, dx ? dx : 1);
            return 0;
        }
        if (!ok) return 0;
        if (action == E_LOAD) e->open_index = e->msel;
        if ((action == E_APPLY && e->option_size != m->size) ||
            ((action >= E_TEMPLATE_FLAG && action <= E_TEMPLATE_TDM)) ||
            (e->dirty && (action == E_LOAD || action == E_EXIT || action == SDLK_c || action == SDLK_g ||
                          action == E_GEN_SEED))) {
            e->confirm = action;
            e->confirm_yes = 0;
            return 0;
        }
    }
    switch (action) {
    case E_INSPECT:
        inspector_begin(e);
        e->last_mx = mx;
        e->last_my = my;
        return 0;
    case E_PREFABS:
        library_open(e, EDITOR_PREFAB);
        return 0;
    case E_VERSIONS:
        library_open(e, EDITOR_VERSION);
        return 0;
    case E_RECENT:
        library_open(e, 3);
        return 0;
    case E_CAMPAIGN_BRANCHES:
        editor_page(e, E_CLOSED);
        e->details = 2;
        e->detail_row = 0;
        e->detail_edit = -1;
        return 0;
    case E_SAVE_AS:
        name_begin(e, 3);
        return 0;
    case E_VIEW_SHOW:
        editor_page(e, E_VIEW);
        return 0;
    case E_ZOOM_OUT:
        zoom_step(e, -1);
        set_view(e);
        return 0;
    case E_ZOOM_IN:
        zoom_step(e, 1);
        set_view(e);
        return 0;
    case E_GRID:
        e->grid ^= 1;
        return 0;
    case E_COVERAGE:
        e->coverage = (e->coverage + 1) % 3;
        e->coverage_stale = 1;
        return 0;
    case E_DIFF:
        if (e->diff) { e->diff = 0; say(e, "CHANGES HIDDEN"); }
        else if (diff_name[0]) { e->diff = 1; diff_refresh(e); }
        else { library_open(e, EDITOR_VERSION); say(e, "PICK A VERSION, THEN D: SHOW CHANGES"); }
        return 0;
    case E_PICK:
        eyedropper(e);
        editor_page(e, E_CLOSED);
        return 0;
    case E_REACH:
        editor_page(e, E_CLOSED);
        {
            MapReachJob *job = map_reach_begin(&e->g->map, e->cx, e->cy, &reach);
            if (!job) say(e, "PLACE THE CURSOR ON A GARAGE OR ARENA SPAWN");
            else {
                map_reach_cancel(reach_job);
                reach_job = job;
                e->reach_overlay = 1;
            }
        }
        return 0;
    case E_LOCK_GROUND: case E_LOCK_BUILDINGS: case E_LOCK_ZONES:
        e->layer_locks ^= 1 << (action - E_LOCK_GROUND);
        e->terrain_only = e->layer_locks == (MAP_LAYER_BUILDINGS | MAP_LAYER_ZONES);
        return 0;
    case E_TERRAIN_ONLY:
        e->terrain_only ^= 1;
        e->layer_locks = MAP_LAYER_ZONES | (e->terrain_only ? MAP_LAYER_BUILDINGS : 0);
        editor_page(e, E_CLOSED);
        say(e, e->terrain_only ? "SELECTIONS EDIT TERRAIN ONLY" : "SELECTIONS INCLUDE BUILDINGS");
        return 0;
    case E_RESTORE_AREA:
        editor_page(e, E_CLOSED);
        restore_selected_area(e);
        return 0;
    case E_BRIDGE_OUT:
        editor_page(e, E_CLOSED);
        bridge_begin(e);
        return 0;
    case E_SELECTION_SHOW:
        editor_page(e, E_SELECTION);
        return 0;
    case E_SHAPES_SHOW:
        editor_page(e, E_SHAPES);
        return 0;
    case E_SELECT:
        e->mark = 1;
        e->paste = e->shape_stage = 0;
        e->mark_x = e->cx;
        e->mark_y = e->cy;
        editor_page(e, E_CLOSED);
        say(e, "SECOND CORNER: FIRE TO SELECT");
        return 0;
    case E_CUT:
    case E_MOVE:
    case E_DUPLICATE:
    case E_DELETE_SELECTION:
    case E_REPLACE_SELECTION:
        selection_action(e, action);
        editor_page(e, E_CLOSED);
        return 0;
    case E_SHAPE_LINE:
    case E_SHAPE_RECT:
    case E_SHAPE_CIRCLE:
    case E_SHAPE_FILLED_RECT:
    case E_SHAPE_FILLED_CIRCLE:
        if (tools[e->tool].kind != K_TILE) {
            say(e, "SELECT A TERRAIN TOOL BEFORE DRAWING");
            return 0;
        }
        e->shape_tile = tools[e->tool].v;
        e->shape = (MapShape){action - E_SHAPE_LINE, e->cx, e->cy, e->cx, e->cy, e->brush, e->symmetry};
        e->shape_stage = 1;
        e->shape_valid = -1;
        e->paste = e->mark = 0;
        editor_page(e, E_CLOSED);
        say(e, "FIRE: START SHAPE; FIRE AGAIN: FINISH");
        return 0;
    case E_FILL:
        if (tools[e->tool].kind != K_TILE) {
            say(e, "SELECT A TERRAIN TOOL BEFORE FILLING");
            return 0;
        }
        e->shape_tile = tools[e->tool].v;
        e->shape_stage = 3;
        e->shape_valid = -1;
        e->paste = e->mark = 0;
        editor_page(e, E_CLOSED);
        say(e, "FIRE: FILL THE GROUND HERE");
        return 0;
    case E_EDIT_SHOW:
        editor_page(e, E_EDIT);
        return 0;
    case E_TRANSFORM_SHOW:
        editor_page(e, E_TRANSFORM);
        return 0;
    case E_TEMPLATES_SHOW:
        editor_page(e, E_TEMPLATES);
        return 0;
    case E_UNDO:
        undo(e, 0);
        return 0;
    case E_REDO:
        undo(e, 1);
        return 0;
    case E_CLIP_COPY:
        e->mark = 1;
        e->mark_x = e->cx;
        e->mark_y = e->cy;
        editor_page(e, E_CLOSED);
        say(e, "MOVE TO SECOND CORNER; FIRE TO COPY");
        return 0;
    case E_CLIP_PASTE:
        paste(e);
        editor_page(e, E_CLOSED);
        return 0;
    case E_CLIP_ROTATE:
        clip_transform(e, 1, 0, 0);
        return 0;
    case E_CLIP_HALF:
        clip_transform(e, 2, 0, 0);
        return 0;
    case E_CLIP_H:
        clip_transform(e, 0, 1, 0);
        return 0;
    case E_CLIP_V:
        clip_transform(e, 0, 0, 1);
        return 0;
    case E_SYMMETRY:
        e->symmetry = (e->symmetry + 1) % MAP_SYMMETRY_COUNT;
        return 0;
    case E_TEMPLATE_FLAG:
    case E_TEMPLATE_CONQUEST:
    case E_TEMPLATE_TDM: {
        char error[64];
        undo_push(e);
        int mode = action == E_TEMPLATE_FLAG       ? MAP_MODE_FLAG
                   : action == E_TEMPLATE_CONQUEST ? MAP_MODE_CONQUEST
                                                   : MAP_MODE_TDM;
        if (map_edit_template(e->g, mode, e->g->map.players, e->g->map.size, error))
            say(e, error);
        else {
            tidy(e->g);
            e->dirty = 1;
            e->paste = e->mark = 0;
            editor_page(e, E_CLOSED);
            say(e, "STARTER LAYOUT READY - UNDO TO RESTORE");
        }
        return 0;
    }
    case E_BOT_TEST:
        editor_page(e, E_CLOSED);
        e->bot_open = 1;
        e->bot_row = e->bot_page = 0;
        e->msg_t = 0;
        return 0;
    case E_TEST_SHOW: editor_page(e, E_TEST); return 0;
    case E_TRIGGERS: editor_page(e, E_CLOSED); trig_open_panel(e); return 0;
    case E_RANDOM_SHOW: editor_page(e, E_RANDOM); return 0;
    case E_GEN_SEED: random_map(e, e->seed % 100000u); return 0;
    case E_SHOW_FILE: editor_page(e, E_FILE); return 0;
    case E_SHOW_OPTIONS:
        e->option_auto_mode = 0;
        e->option_world = e->g->biome; e->option_time = m->time;
        e->option_music = m->music;
        e->option_weather = editor_weather_allowed(e) && m->has_weather &&
                            weather_allowed((Biome)e->g->biome, m->weather) ? m->weather + 1 : 0;
        e->option_size = m->size;
        e->option_mode = m->custom_bases ? m->mode : MAP_MODE_CLASSIC;
        e->option_players = m->custom_bases ? m->players : map_custom_players(m->size, 2, 0);
        e->option_bridges_fixed = m->bridges_fixed;
        editor_page(e, E_OPTIONS);
        return 0;
    case E_SHOW_NETWORK: editor_page(e, E_NETWORK); return 0;
    case E_SHOW_OPEN: open_count = maps_scan(open_maps, MAPS_MAX); editor_page(e, E_OPEN); return 0;
    case E_BACK:
        editor_page(e, e->menu == E_OPEN || e->menu == E_RANDOM ? E_FILE
                       : e->menu == E_VIEW   ? E_SHAPES
                       : e->menu == E_SHAPES ? E_SELECTION
                       : e->menu == E_TRANSFORM || e->menu == E_TEMPLATES || e->menu == E_SELECTION ? E_EDIT
                                                                                                    : E_MAIN);
        return 0;
    case E_RESUME: editor_page(e, E_CLOSED); return 0;
    case E_APPLY: apply_options(e); return 0;
    case E_LOAD: open_map(e); return 0;
    }
    return action;
}

static void toggle_overview(Editor *e)
{
    e->overview = !e->overview;
    e->area.active = e->area_keyboard = 0;
    e->overview_x = e->cx; e->overview_y = e->cy;
    e->drag = e->help = e->checking = 0;
    e->next_step = 0;
}

static void overview_move(Editor *e, int dx, int dy)
{
    e->overview_x += dx; e->overview_y += dy;
    if (e->overview_x < 0) e->overview_x = 0;
    if (e->overview_y < 0) e->overview_y = 0;
    if (e->overview_x >= e->g->map.w) e->overview_x = e->g->map.w - 1;
    if (e->overview_y >= e->g->map.h) e->overview_y = e->g->map.h - 1;
}

enum { DETAIL_DONE = 5, DETAIL_ROWS };
static const char *const detail_labels[DETAIL_DONE] = { "NAME", "DESCRIPTION", "AUTHOR", "CONTACT", "NEXT MISSION FILE" };
static const int detail_y[DETAIL_ROWS] = { 39, 62, 118, 141, 164, 187 };
static const int branch_y[] = {39, 77, 115, 187};
static const char *const branch_labels[] = {"WIN / NEXT MISSION FILE", "LOSS OR DRAW MISSION FILE",
                                            "OBJECTIVE TRIGGER NUMBER AND MISSION FILE"};


static char *detail_field(Editor *e, int row, size_t *cap)
{
    MapDetails *d = &e->g->map.details;
    if (e->details == 2) {
        if (row == 0) { *cap = sizeof d->next_map; return d->next_map; }
        if (row == 1) { *cap = sizeof d->next_loss; return d->next_loss; }
        *cap = sizeof d->next_objective;
        return d->next_objective;
    }
    switch (row) {
    case 0: *cap = 41; return e->name;
    case 1: *cap = sizeof d->description; return d->description;
    case 2: *cap = sizeof d->author; return d->author;
    case 3: *cap = sizeof d->contact; return d->contact;
    default: *cap = sizeof d->next_map; return d->next_map;
    }
}

void editor_text(Editor *e, const char *text)
{
    size_t cap, n;
    if (e->palette) {                                    /* the palette's search (its own / key aside) */
        n = strlen(e->palette_query);
        if (!n && !strcmp(text, "/")) return;
        while (*text && n + 1 < sizeof e->palette_query) {
            unsigned char ch = (unsigned char)*text++;
            if (ch >= ' ' && ch <= '~') e->palette_query[n++] = (char)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
        }
        e->palette_query[n] = 0;
        e->palette_row = 0;
        return;
    }
    if (e->naming) {
        size_t len = strlen(e->library_name);
        while (*text && len < 40) {
            unsigned char ch = (unsigned char)*text++;
            if (ch >= 32 && ch <= 126)
                e->library_name[len++] = (char)ch;
        }
        e->library_name[len] = 0;
        return;
    }
    if (e->trig_open && e->trig_text_edit) {             /* a trigger's message */
        n = strlen(e->trig_draft);
        while (*text && n + 1 < sizeof e->trig_draft) {
            unsigned char ch = (unsigned char)*text++;
            if (ch >= ' ' && ch <= '~') e->trig_draft[n++] = (char)ch;
        }
        e->trig_draft[n] = 0;
        return;
    }
    if (!e->details || e->detail_edit < 0) return;
    detail_field(e, e->detail_edit, &cap);
    n = strlen(e->detail_draft);
    while (*text && n + 1 < cap) {
        unsigned char ch = (unsigned char)*text++;
        if (ch >= ' ' && ch <= '~') e->detail_draft[n++] = (char)ch;
    }
    e->detail_draft[n] = 0;
}

static void details_input(Editor *e, int key, InputBits pressed, int click, int x, int y)
{
    int done = e->details == 2 ? 3 : DETAIL_DONE;
    const int *rows = e->details == 2 ? branch_y : detail_y;
    if (e->detail_edit >= 0) {
        size_t len = strlen(e->detail_draft);
        if (key == SDLK_BACKSPACE && len) e->detail_draft[len - 1] = 0;
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || (click && x >= 32 && x < 352 && y >= rows[done] && y < 202)) {
            size_t cap;
            char *dst = detail_field(e, e->detail_edit, &cap);
            if (strcmp(dst, e->detail_draft)) {
                undo_push(e);
                snprintf(dst, cap, "%s", e->detail_draft);
                e->dirty = 1;
            }
        } else if (key != SDLK_ESCAPE) return;
        SDL_StopTextInput();
        e->detail_edit = -1;
        return;
    }
    if (key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE)) { e->details = 0; return; }
    if (pressed & IN_UP) e->detail_row = (e->detail_row + done) % (done + 1);
    if (pressed & IN_DOWN) e->detail_row = (e->detail_row + 1) % (done + 1);
    if (click) {
        if (x < 32 || x >= 352 || y < rows[0] || y >= 202) return;
        for (e->detail_row = done; y < rows[e->detail_row]; e->detail_row--) {}
    }
    if (click || (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        size_t cap;
        if (e->detail_row == done) { e->details = 0; return; }
        e->detail_edit = e->detail_row;
        snprintf(e->detail_draft, sizeof e->detail_draft, "%s", detail_field(e, e->detail_row, &cap));
        SDL_StartTextInput();
    }
}

static void area_commit(Editor *e)
{
    Base next[2] = { e->g->bases[0], e->g->bases[1] };
    int changed = map_area_finish(&e->area, &e->g->map, next);
    if (changed > 0) {
        undo_push(e);
        e->g->bases[e->area.team] = next[e->area.team];
        map_editor_update_turrets(&e->g->map, e->g->bases);
        e->dirty = 1;
        say(e, "TEAM AREA UPDATED");
    } else if (changed < 0) say(e, "AREA CONFLICT OR A GARAGE / FLAG IS OUTSIDE");
}

static void area_select(Editor *e, int x, int y)
{
    int k, radius = (3 * e->g->map.w + OVERVIEW.w - 1) / OVERVIEW.w;
    for (k = 0; k < 2; k++) {
        const Base *b = &e->g->bases[k];
        if (x >= b->x0 - radius && y >= b->y0 - radius && x <= b->x1 + radius && y <= b->y1 + radius) {
            e->area_team = k;
            break;
        }
    }
    map_area_start(&e->area, e->g->bases, e->area_team, x, y, radius);
}

void editor_scroll(Editor *e, int dx, int dy)
{
    if (e->details || e->checking) return;
    if (e->overview) {
        overview_move(e, dx, dy);
        if (e->area_keyboard) map_area_move(&e->area, &e->g->map, e->overview_x, e->overview_y);
        return;
    }
    e->cx += dx; e->cy += dy;
    if (e->cx < 0) e->cx = 0;
    if (e->cy < 0) e->cy = 0;
    if (e->cx > e->g->map.w - 1) e->cx = e->g->map.w - 1;
    if (e->cy > e->g->map.h - 1) e->cy = e->g->map.h - 1;
    place_camera(e);
}

/* ---- the command palette: type a few letters of any menu row or tool, Enter goes there ---- */
enum { PALETTE_MAX = 220, PALETTE_SHOWN = 8 };
typedef struct { char name[48]; int menu, row, tool; } PaletteEntry;
static const char *const menu_titles[] = {"", "MAP EDITOR", "FILE", "OPTIONS", "NETWORK", "OPEN MAP", "EDITING TOOLS",
                                          "TRANSFORM CLIPBOARD", "STARTER LAYOUTS", "SELECTION TOOLS", "DRAW SHAPES",
                                          "CANVAS VIEW", "TEST & VALIDATE", "RANDOM MAP"};
static const struct { int action, menu; } submenus[] = {
    {E_SHOW_FILE, E_FILE}, {E_SHOW_OPTIONS, E_OPTIONS}, {E_SHOW_NETWORK, E_NETWORK}, {E_TEST_SHOW, E_TEST},
    {E_EDIT_SHOW, E_EDIT}, {E_TRANSFORM_SHOW, E_TRANSFORM}, {E_TEMPLATES_SHOW, E_TEMPLATES},
    {E_SELECTION_SHOW, E_SELECTION}, {E_SHAPES_SHOW, E_SHAPES}, {E_VIEW_SHOW, E_VIEW}, {E_RANDOM_SHOW, E_RANDOM}};

static int palette_value_row(int action)            /* rows whose value is chosen there: opened, not run */
{
    return (action >= E_WORLD && action <= E_PLAYERS) || action == E_BRIDGES ||
           (action >= E_TEST_TEAM && action <= E_TEST_LEVEL) || (action >= E_GEN_SEED && action <= E_GEN_SYMMETRY) ||
           action == E_SYMMETRY || action == E_COVERAGE;
}

static int palette_words_match(const char *name, const char *query)
{
    char word[32];
    while (*query) {
        int n = 0;
        while (*query == ' ') query++;
        while (*query && *query != ' ' && n < 31) {
            char ch = *query++;
            word[n++] = (char)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
        }
        word[n] = 0;
        if (n && !strstr(name, word)) return 0;
    }
    return 1;
}

static int palette_list(const Editor *e, PaletteEntry *out, int max)
{
    int m, r, c, n = 0, i;
    menu_count_rows();
    for (m = E_MAIN; m <= E_RANDOM && n < max; m++) {
        if (m == E_OPEN) continue;
        for (r = 0; r < menu_counts[m] && n < max; r++) {
            int action = menu_rows[m][r].action;
            if (action == E_BACK || action == E_RESUME) continue;
            snprintf(out[n].name, sizeof out[n].name, "%s: %s", menu_titles[m], menu_rows[m][r].name);
            out[n].menu = m; out[n].row = r; out[n].tool = -1;
            if (palette_words_match(out[n].name, e->palette_query)) n++;
        }
    }
    for (c = 0; c < CATEGORY_COUNT && n < max; c++) {
        Editor probe = *e;
        uint8_t list[sizeof base];
        int count;
        probe.category = c;
        count = category_tools(&probe, list);
        for (i = 0; i < count && n < max; i++) {
            const char *name = list[i] == TOOL_SHALLOW && e->g->biome == BIOME_VOLCANIC ? "CRUST" : tools[list[i]].name;
            snprintf(out[n].name, sizeof out[n].name, "TOOL: %s (%s)", name, categories[c].name);
            out[n].menu = -1; out[n].row = c; out[n].tool = i;
            if (palette_words_match(out[n].name, e->palette_query)) n++;
        }
    }
    return n;
}

static int palette_open_menu(Editor *e, int menu)    /* there the way a player would go: each parent's row chosen */
{
    int k, r, parent = -1, row = -1;
    if (menu == E_MAIN) { editor_page(e, E_MAIN); return 1; }
    for (k = 0; k < (int)(sizeof submenus / sizeof submenus[0]); k++)
        if (submenus[k].menu == menu)
            for (parent = E_MAIN; parent <= E_RANDOM && row < 0; parent++)
                for (r = 0; r < menu_counts[parent]; r++)
                    if (menu_rows[parent][r].action == submenus[k].action) { row = r; break; }
    if (row < 0) return 0;
    parent--;
    if (!palette_open_menu(e, parent)) return 0;
    e->msel = row;
    editor_menu_input(e, IN_FIRE, 0, -1, -1, 0);
    return e->menu == menu;
}

static int palette_run(Editor *e, const PaletteEntry *p)    /* the key the chosen row gives, as from its menu */
{
    e->palette = 0;
    if (p->menu < 0) {                                   /* a tool: its category, then it */
        e->category = p->row; e->first_tool = 0;
        select_tool(e, p->tool);
        editor_page(e, E_CLOSED);
        say(e, tools[e->tool].name);
        return 0;
    }
    if (!palette_open_menu(e, p->menu)) { editor_page(e, E_CLOSED); return 0; }
    e->msel = p->row;
    if (!menu_row_enabled(e, p->row)) { say(e, "NOT AVAILABLE ON THIS MAP"); return 0; }
    if (palette_value_row(menu_rows[p->menu][p->row].action)) return 0;   /* (left open there: choose its value) */
    return editor_menu_input(e, IN_FIRE, 0, -1, -1, 0);
}

static int palette_input(Editor *e, InputBits pressed, int key, int mx, int my, int click)
{
    PaletteEntry list[PALETTE_MAX];
    int n = palette_list(e, list, PALETTE_MAX), first;
    if (key) pressed = 0;                                /* (typing: the keyboard's own moves are its keys, not the pad's) */
    if (key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE)) { e->palette = 0; return 0; }
    if (key == SDLK_BACKSPACE) {
        size_t len = strlen(e->palette_query);
        if (len) e->palette_query[len - 1] = 0;
        e->palette_row = 0;
        return 0;
    }
    if ((pressed & IN_DOWN) || key == SDLK_DOWN) e->palette_row++;
    if ((pressed & IN_UP) || key == SDLK_UP) e->palette_row--;
    if (e->palette_row >= n) e->palette_row = n - 1;
    if (e->palette_row < 0) e->palette_row = 0;
    first = e->palette_row >= PALETTE_SHOWN ? e->palette_row - PALETTE_SHOWN + 1 : 0;
    if (click && mx >= MENU_X && mx < MENU_X + MENU_W && my >= MENU_TOP + 12 && my < MENU_TOP + 12 + PALETTE_SHOWN * MENU_ROW) {
        int row = first + (my - MENU_TOP - 12) / MENU_ROW;
        if (row < n) { e->palette_row = row; key = SDLK_RETURN; }
    }
    if (n && (key == SDLK_RETURN || key == SDLK_KP_ENTER || (pressed & IN_FIRE))) return palette_run(e, &list[e->palette_row]);
    return 0;
}

static void palette_begin(Editor *e)
{
    editor_page(e, E_CLOSED);
    e->palette = 1; e->palette_row = 0; e->palette_query[0] = 0;
    e->paste = e->mark = e->shape_stage = 0;
}

static void palette_draw(SDL_Renderer *r, const HudColors *c, const Editor *e)
{
    PaletteEntry list[PALETTE_MAX];
    int n = palette_list(e, list, PALETTE_MAX), i, first = e->palette_row >= PALETTE_SHOWN ? e->palette_row - PALETTE_SHOWN + 1 : 0;
    char line[64];
    ui_panel(r, MENU_X, MENU_Y, MENU_W, 181);
    ui_text_bold(r, MENU_X + 11, 34, 1, c->value, "GO TO");
    snprintf(line, sizeof line, "> %s%s", e->palette_query, ui_blink(500) ? "_" : "");
    ui_text(r, MENU_X + 60, 34, 1, UI_WHITE, line);
    for (i = first; i < n && i < first + PALETTE_SHOWN; i++) {
        int y = MENU_TOP + 12 + (i - first) * MENU_ROW, on = i == e->palette_row;
        ui_fill(r, MENU_X + 7, y - 3, MENU_W - 14, MENU_ROW - 2, on ? c->value : (Rgb){ 17, 18, 15 });
        ui_text(r, MENU_X + 12, y, 1, on ? (Rgb){ 20, 18, 10 } : UI_WHITE, list[i].name);
    }
    if (!n) ui_text(r, MENU_X + 12, MENU_TOP + 12, 1, UI_GREY, "NOTHING BY THAT NAME");
    ui_text(r, MENU_X + 11, 177, 1, UI_GREY, "TYPE TO FIND   ENTER GO   ESC CLOSE");
}

static int editor_update_impl(Editor *e, InputBits nav, int key, int mx, int my, int buttons, int wheel) {
    InputBits pressed;
    int dx = 0, dy = 0, cam_x, cam_y;
    int click;
    int menu_action = e->menu != E_CLOSED;
    int right_panel = mx >= SIDEBAR_X && mx < 378 && my >= 4 && my < BAR_Y;
    if (key == SDLK_m && !(SDL_GetModState() & KMOD_CTRL) &&
        (e->shape_stage == ED_TERRAIN_DRAFT || editor_scatter_selected(e)))
        e->blocked_nav |= nav & IN_MINE;   /* M can also be mapped to the menu's erase action. */
    e->blocked_nav &= nav;
    e->blocked_buttons &= buttons;
    nav &= ~e->blocked_nav;
    buttons &= ~e->blocked_buttons;
    click = (buttons & ~e->last_buttons) & SDL_BUTTON(SDL_BUTTON_LEFT);
    pressed = (InputBits)(nav & ~e->prev);
    e->prev = nav;
    e->frame++;
    if (e->msg_t)
        e->msg_t--;
    if (e->library || e->naming) {
        library_input(e, pressed, key, mx, my, click);
        e->last_mx = mx;
        e->last_my = my;
        e->last_buttons = buttons;
        e->wait_fire = 1;
        return ED_NOTHING;
    }
    if (e->bot_open) {
        bot_input(e, pressed, key, mx, my, click);
        return ED_NOTHING;
    }
    if (!(nav & IN_FIRE)) e->wait_fire = 0;
    if (e->recovery_pending) {
        if (pressed & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT)) e->recovery_choice ^= 1;
        click = click && my >= 122 && my < 146 && mx >= 24 && mx < 356;
        if (click) e->recovery_choice = mx >= 192;
        if ((pressed & (IN_FIRE | IN_MINE)) || key == SDLK_RETURN || key == SDLK_ESCAPE || click) {
            int restore = !(pressed & IN_MINE) && key != SDLK_ESCAPE && !e->recovery_choice;
            e->recovery_pending = 0;
            if (restore && recovery_read(draft_prefix(), text_buf, sizeof text_buf)) {
                editor_open_impl(e, e->g, text_buf, NULL, 0, e->seed, BIOME_CLASSIC, 1);
                e->dirty = 1;
                say(e, "DRAFT RESTORED - SAVE AS A NEW MAP");
            } else recovery_clear(draft_prefix());
            e->blocked_nav = nav;
        }
        return ED_NOTHING;
    }
    if ((uint32_t)(SDL_GetTicks() - e->autosave_at) >= 30000) {
        e->autosave_at = SDL_GetTicks();
        if (e->dirty && map_text(e, text_buf, sizeof text_buf) && recovery_write(draft_prefix(), text_buf))
            say(e, "DRAFT COULD NOT BE SAVED");
    }
    if (e->bridge_report) {
        bridge_input(e, pressed, key, wheel);
        e->last_buttons = buttons;
        e->blocked_nav |= nav;
        e->blocked_buttons |= buttons;
        return ED_NOTHING;
    }
    if (e->checking) {
        check_input(e, pressed, key, click, mx, my, wheel);
        if (!e->checking) {
            e->blocked_nav |= nav;
            e->blocked_buttons |= buttons;
        }
        e->last_buttons = e->checking ? buttons : 0;
        e->last_mx = mx;
        e->last_my = my;
        return ED_NOTHING;
    }
    if (e->details) {
        details_input(e, key, pressed, click, mx, my);
        e->last_buttons = buttons;
        return ED_NOTHING;
    }
    if (e->trig_open) {
        trig_input(e, pressed, key, mx, my, click);
        e->last_buttons = buttons;
        e->wait_fire = 1;
        if (!e->trig_open) { e->blocked_nav |= nav; e->blocked_buttons |= buttons; }
        return ED_NOTHING;
    }
    if (e->palette) {
        int fire_held = !!(nav & IN_FIRE);
        key = palette_input(e, pressed, key, mx, my, click);
        e->last_buttons = buttons;
        e->blocked_nav |= nav & (IN_FIRE | IN_MINE);
        e->blocked_buttons |= buttons;
        nav = pressed = buttons = 0; wheel = 0;
        e->wait_fire = fire_held;
        if (!key) return ED_NOTHING;
        menu_action = 1;
        goto after_menu;
    }
    if (!e->inspector && !e->overview && (key == SDLK_SLASH || (key == SDLK_k && (SDL_GetModState() & KMOD_CTRL)))) {
        palette_begin(e);
        return ED_NOTHING;
    }
    if (e->inspector) {
        inspector_input(e, nav, pressed, key, mx, my, buttons, wheel, click);
        e->last_mx = mx;
        e->last_my = my;
        e->last_buttons = buttons;
        return ED_NOTHING;
    }
    if (!e->menu && !e->overview && key == SDLK_F3) {
        inspector_begin(e);
        e->last_mx = mx;
        e->last_my = my;
        return ED_NOTHING;
    }
    if (!e->menu && !e->overview && e->shape_stage != ED_TERRAIN_DRAFT && click) {
        int button;
        for (button = 0; button < BAR_COUNT; button++)
            if (SDL_PointInRect(&(SDL_Point){ mx, my }, &bar[button])) break;
        if (button < BAR_COUNT) {
            if (button == BAR_MAP) toggle_overview(e);
            else if (button == BAR_AREA) {
                if (e->g->map.custom_bases) { toggle_overview(e); e->overview = 2; e->msg_t = 0; }
                else say(e, "IMPORTED MAP AREAS ARE FIXED");
            } else if (button == BAR_TIME) e->show_time ^= 1;
            else if (button == BAR_WEATHER) {
                if (editor_weather_allowed(e)) e->show_weather ^= 1;
            }
            else { e->details = 1; e->detail_row = 0; }
            e->last_buttons = buttons;
            return ED_NOTHING;
        }
    }
    if (!e->menu && key == SDLK_F6) {
        toggle_overview(e);
        e->last_buttons = buttons;
        return ED_NOTHING;
    }
    if (e->overview) {
        int hit = SDL_PointInRect(&(SDL_Point){ mx, my }, &OVERVIEW);
        int accept = (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER;
        int x = (mx - OVERVIEW.x) * e->g->map.w / OVERVIEW.w;
        int y = (my - OVERVIEW.y) * e->g->map.h / OVERVIEW.h;
        if (key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE)) toggle_overview(e);
        else if (e->overview == 2 && key == SDLK_TAB && !e->area.active) e->area_team ^= 1;
        else if (e->overview == 2 && click && !e->area.active && my >= 28 && my < 60 && mx >= 15 && mx < 95) {
            e->area_team = my >= 44;
        } else if (e->overview == 2 && click && hit && !e->area.active) {
            area_select(e, x, y);
            e->area_keyboard = 0;
        } else if (e->overview == 2 && e->area.active && !e->area_keyboard) {
            map_area_move(&e->area, &e->g->map, x, y);
            if (!(buttons & SDL_BUTTON(SDL_BUTTON_LEFT))) area_commit(e);
        } else if (e->overview == 2 && accept) {
            if (e->area.active) { area_commit(e); e->area_keyboard = 0; }
            else { area_select(e, e->overview_x, e->overview_y); e->area_keyboard = 1; }
        } else if (e->overview == 1 && ((click && hit) || accept)) {
            if (click && hit) { e->overview_x = x; e->overview_y = y; }
            e->cx = e->overview_x; e->cy = e->overview_y;
            place_camera(e);
            toggle_overview(e);
            e->wait_fire = 1;
        } else {
            int directions = IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT;
            uint32_t now = SDL_GetTicks();
            if (!(nav & directions)) e->next_step = 0;
            else if ((pressed & directions) || (e->next_step && (int32_t)(now - e->next_step) >= 0)) {
                int step = e->overview == 2 ? 1 : 4;
                overview_move(e, step * (!!(nav & IN_RIGHT) - !!(nav & IN_LEFT)),
                              step * (!!(nav & IN_DOWN) - !!(nav & IN_UP)));
                if (e->area_keyboard) map_area_move(&e->area, &e->g->map, e->overview_x, e->overview_y);
                e->next_step = now + (e->next_step ? 80 : 220);
            }
        }
        e->last_buttons = buttons;
        e->last_mx = mx; e->last_my = my;
        return ED_NOTHING;
    }
    if (!e->menu && e->trig_pick && (key == SDLK_ESCAPE || (pressed & IN_MINE))) {
        trig_pick_cancel(e);
        e->wait_fire = 1;
        e->blocked_buttons |= buttons;
        return ED_NOTHING;
    }
    if (!e->menu && (e->paste || e->mark || e->shape_stage) && (key == SDLK_ESCAPE || (pressed & IN_MINE))) {
        e->paste = e->mark = e->shape_stage = 0;
        e->wait_fire = 1;
        e->blocked_buttons |= buttons;
        e->blocked_nav |= nav & IN_MINE;
        e->terrain_drag = 0;
        say(e, "SELECTION CANCELLED");
        return ED_NOTHING;
    }
    if (!e->menu && e->paste) {
        if (key == SDLK_ESCAPE || (pressed & IN_MINE)) {
            e->paste = 0;
            e->wait_fire = 1;
            say(e, "PASTE CANCELLED");
            return ED_NOTHING;
        }
        if (key == SDLK_e || key == SDLK_h || key == SDLK_q || key == SDLK_j || key == SDLK_r) {
            clip_transform(e,
                           key == SDLK_e   ? 1
                           : key == SDLK_r ? 2
                                           : 0,
                           key == SDLK_q || key == SDLK_h, key == SDLK_j);
            key = 0;
        }
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            paste_confirm(e);
            return ED_NOTHING;
        }
    }
    if (!e->menu && e->shape_stage == ED_TERRAIN_DRAFT) {
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == ED_KEY_MENU) {
            terrain_confirm(e);
            return ED_NOTHING;
        }
        if (key == SDLK_BACKSPACE) {
            if (e->waypoint_move >= 0) e->waypoint_move = -1;
            else if (--e->waypoint_count == 0) e->shape_stage = 0;
            e->shape_valid = -1;
            return ED_NOTHING;
        }
        if (key == SDLK_m && tools[e->tool].kind != K_BRIDGE_TEMPLATE) {
            int point = waypoint_at_cursor(e);
            if (point >= 0) {
                e->waypoint_move = point;
                e->shape_valid = -1;
                say(e, "MOVE THE POINT, THEN CLICK OR FIRE");
            } else say(e, "PLACE THE CURSOR ON A WAYPOINT");
            return ED_NOTHING;
        }
        if (tools[e->tool].kind == K_RIVER && key == SDLK_p) {
            e->river_preset = (e->river_preset + 1) % (RIVER_GAP + 1);
            e->shape_valid = -1;
            return ED_NOTHING;
        }
        if (tools[e->tool].kind == K_RIVER && (key == SDLK_c || key == SDLK_t)) {
            if (!river_crossings.count) say(e, "NO ROAD CROSSINGS IN THIS PREVIEW");
            else if (key == SDLK_c) e->river_crossing = (e->river_crossing + 1) % river_crossings.count;
            else if (river_crossings.available) river_crossing_cycle(e);
            else say(e, "THIS WORLD SUPPORTS GAPS ONLY");
            return ED_NOTHING;
        }
        if (key == SDLK_t && tools[e->tool].kind == K_BRIDGE_TEMPLATE) {
            e->bridge_approaches ^= 1;
            e->shape_valid = -1;
            return ED_NOTHING;
        }
        if (key == SDLK_b && tools[e->tool].kind != K_PATH) {
            if (tools[e->tool].kind == K_BRIDGE_TEMPLATE) e->bridge_wreck ^= 1;
            else e->river_banks ^= 1;
            e->shape_valid = -1;
            return ED_NOTHING;
        }
    }
    if (editor_scatter_selected(e) && !(SDL_GetModState() & KMOD_CTRL)) {
        if (key == SDLK_m) { e->scatter_tile = (e->scatter_tile + 1) % 3; return ED_NOTHING; }
        if (key == SDLK_b) { e->scatter_density = e->scatter_density % 100 + 20; return ED_NOTHING; }
        if (key == SDLK_t) { e->scatter_spacing = e->scatter_spacing % 3 + 1; return ED_NOTHING; }
    }
    if (!e->menu && e->reach_overlay && key == SDLK_ESCAPE) {
        map_reach_cancel(reach_job);
        reach_job = NULL;
        e->reach_overlay = 0;
        return ED_NOTHING;
    }
    if (!e->menu && (key == ED_KEY_MENU || key == SDLK_ESCAPE)) {
        editor_page(e, E_MAIN);
        return ED_NOTHING;
    }
    if (e->menu) {
        int fire_held = !!(nav & IN_FIRE);
        e->last_buttons = buttons;
        key = editor_menu_input(e, pressed, key, mx, my, click);
        if (!e->menu) {
            e->blocked_nav |= nav & (IN_FIRE | IN_MINE);
            e->blocked_buttons |= buttons;
        }
        nav = pressed = buttons = wheel = 0;
        e->wait_fire = fire_held;
        if (!key) return ED_NOTHING;
    }
after_menu:
    if (!menu_action && !(SDL_GetModState() & KMOD_CTRL) &&
        (key == SDLK_z || (e->dirty && (key == SDLK_g || key == SDLK_c)))) {
        editor_page(e, E_MAIN);
        if (key == SDLK_z) {
            editor_menu_input(e, IN_DOWN, 0, -1, -1, 0);
            editor_menu_input(e, IN_FIRE, 0, -1, -1, 0);
            option_change(e, E_SIZE, 1);
            e->confirm = E_APPLY;
        } else e->confirm = key;
        e->confirm_yes = 0;
        return ED_NOTHING;
    }
    if (right_panel) {
        if (wheel) scroll_tools(e, -wheel);
        if (click && my >= 33 && my < 43 && (mx < 309 || mx >= 358)) switch_category(e, mx < 309 ? -1 : 1);
        else if (click && my >= 43 && my < TOOL_TOP) scroll_tools(e, -TOOLS_VISIBLE);
        else if (click && my >= TOOL_TOP && my < TOOL_TOP + TOOLS_VISIBLE * TOOL_ROW)
            select_tool(e, e->first_tool + (my - TOOL_TOP) / TOOL_ROW);
        else if (click && my >= TOOL_TOP + TOOLS_VISIBLE * TOOL_ROW && my < 147)
            scroll_tools(e, TOOLS_VISIBLE);
    }

    if (!e->menu && (SDL_GetModState() & KMOD_CTRL)) {
        if (key == SDLK_x || key == SDLK_m || key == SDLK_d) {
            selection_action(e, key == SDLK_x ? E_CUT : key == SDLK_m ? E_MOVE : E_DUPLICATE);
            return ED_NOTHING;
        }
        if (key >= SDLK_1 && key <= SDLK_3) {
            if (tools[e->tool].kind != K_TILE) {
                say(e, "SELECT A TERRAIN TOOL BEFORE DRAWING");
                return ED_NOTHING;
            }
            e->shape_tile = tools[e->tool].v;
            e->shape = (MapShape){key - SDLK_1, e->cx, e->cy, e->cx, e->cy, e->brush, e->symmetry};
            e->shape_stage = 1;
            e->shape_valid = -1;
            e->paste = e->mark = 0;
            e->wait_fire = 1;
            say(e, "FIRE START; MOVE; FIRE TO DRAW");
            return ED_NOTHING;
        }
    }
    if ((SDL_GetModState() & KMOD_CTRL) && (key == SDLK_z || key == SDLK_y || key == SDLK_c || key == SDLK_v)) {
        if (key == SDLK_z) undo(e, (SDL_GetModState() & KMOD_SHIFT) != 0);
        else if (key == SDLK_y) undo(e, 1);
        else if (key == SDLK_v) paste(e);
        else if (e->mark) { copy_rect(e, e->mark_x, e->mark_y, e->cx, e->cy); e->mark = 0; }
        else say(e, "M MARKS THE FIRST CORNER, CTRL+C THE OTHER");
        key = 0;
    }
    switch (key) {
    case SDLK_F1: e->help = !e->help; e->checking = 0; break;
    case SDLK_F7:                                         /* is it playable? */
        map_check_cancel(check_job);
        check_job =
            map_check_begin(e->g, &e->check, e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        e->validation_pending = check_job != NULL;
        e->check_overlay = 0;
        e->checking = 1;
        e->help = 0;
        return ED_NOTHING;
    case SDLK_u: undo(e, 0); break;                      /* (and Ctrl+Z / Ctrl+Y, Ctrl+Shift+Z) */
    case SDLK_r: undo(e, 1); break;
    case SDLK_m:                                         /* copy: M here, M (or Ctrl+C) at the other corner */
        if (!e->mark) { e->mark = 1; e->mark_x = e->cx; e->mark_y = e->cy; say(e, "FIRST CORNER: M AT THE OTHER"); }
        else { copy_rect(e, e->mark_x, e->mark_y, e->cx, e->cy); e->mark = 0; }
        break;
    case SDLK_v: paste(e); break;
    case SDLK_f:                                         /* fill the area of one ground kind */
        if (tools[e->tool].kind == K_TILE) fill(e, (TileType)tools[e->tool].v);
        else say(e, "FILL: PICK A GROUND TOOL FIRST");
        break;
    case SDLK_F10: return editor_test_map(e) ? ED_PLAY_HERE : ED_NOTHING;   /* try it, from the cursor */
    case SDLK_q: case SDLK_PAGEUP: step_tool(e, -1); break;
    case SDLK_e: case SDLK_PAGEDOWN: step_tool(e, 1); break;
    case SDLK_LEFTBRACKET: switch_category(e, -1); break;
    case SDLK_RIGHTBRACKET: switch_category(e, 1); break;
    case SDLK_TAB: switch_category(e, (SDL_GetModState() & KMOD_SHIFT) ? -1 : 1); break;
    case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5: e->brush = key - SDLK_0; break;
    case SDLK_F2:
        if (editor_save(e) != 0) return ED_NOTHING;
        map_check_cancel(check_job);
        check_job =
            map_check_begin(e->g, &e->check, e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        e->validation_pending = check_job != NULL;
        say(e, "SAVED - CHECKING ALL SPAWN ROUTES");
        return ED_SAVED;
    case SDLK_F9: return editor_test_map(e) ? ED_PLAY : ED_NOTHING;
    case E_CLOUD_LIBRARY: return ED_CLOUD_LIBRARY;
    case E_CLOUD_BACKUP:
        if(e->dirty||!e->user||!e->path[0]){say(e,"SAVE THE MAP BEFORE BACKUP");return ED_NOTHING;}
        return ED_CLOUD_BACKUP;
    case SDLK_F8:
        if (e->dirty || !e->user || !e->path[0]) { say(e, "SAVE THE MAP BEFORE UPLOADING"); return ED_NOTHING; }
        return ED_SHARE;
    case E_EXIT: recovery_clear(draft_prefix()); return ED_QUIT;
    case SDLK_g:                                         /* a fresh random map, a new seed: RANDOM MAP's amounts */
        random_map(e, (e->seed * 1103515245u + 12345u) % 100000u);
        break;
    case SDLK_c: { undo_push(e);
        make_empty(e, e->g->map.size);
        switch_category(e, 0);
        e->dirty = 1;
        say(e, "CLEARED");
        break;
    }
    case SDLK_b: {
        Map *m = &e->g->map;
        int mode = m->mode;
        undo_push(e);
        e->g->biome = (uint8_t)biome_step((Biome)e->g->biome, 1);
        m->music = 0;
        map_normalize_surfaces(&e->g->map, (Biome)e->g->biome, e->g->biome == BIOME_CLASSIC || (e->g->map.custom_bases && e->g->map.mode == MAP_MODE_CLASSIC));
        switch_category(e, 0);
        if (m->custom_bases)
            m->mode = (uint8_t)map_editor_mode_for_world(m->mode, (Biome)e->g->biome);
        if (!editor_weather_allowed(e) || !weather_allowed((Biome)e->g->biome, m->weather)) {
            m->has_weather = 0;
            e->g->weather = m->weather = WEATHER_CLEAR;
        }
        e->dirty = 1;
        say(e, m->mode != mode && m->mode == MAP_MODE_FLAG ? mode_auto_notice : "TERRAIN TYPE CHANGED");
        break;
    }
    case SDLK_t: {                                        /* when the battle is fought */
        static const char *msgs[TIME_COUNT] = { "FOUGHT BY DAY", "FOUGHT AT DUSK", "FOUGHT AT NIGHT" };
        e->g->map.time = (uint8_t)((e->g->map.time + 1) % TIME_COUNT);
        e->dirty = 1;
        say(e, msgs[e->g->map.time]);
        break;
    }
    case SDLK_k: {                                        /* the map's weather (sKy; W moves) */
        Map *m = &e->g->map;
        if (!editor_weather_allowed(e)) { say(e, "WEATHER DISABLED FOR THIS WORLD OR MODE"); break; }
        undo_push(e);
        int weather = weather_step((Biome)e->g->biome, m->has_weather ? m->weather : WEATHER_COUNT, 1, 1);
        m->has_weather = weather != WEATHER_COUNT;
        e->g->weather = m->weather = m->has_weather ? (uint8_t)weather : WEATHER_CLEAR;
        e->dirty = 1;
        say(e, m->has_weather ? weather_label(m->weather) : "WEATHER: AS THE SERVER SAYS");
        break;
    }
    case SDLK_p: {                                        /* conquest: a capture point at the cursor (or not) */
        Map *m = &e->g->map;
        int r2;
        undo_push(e);
        r2 = toggle_point(m->point_tx, m->point_ty, &m->num_points, 3, e->cx, e->cy);
        e->dirty = 1;
        if (r2 < 0) say(e, "THREE CAPTURE POINTS ALREADY: P ON ONE TAKES IT AWAY");
        else { char b2[48]; snprintf(b2, sizeof b2, r2 ? "CAPTURE POINT %c (%d OF 3)" : "CAPTURE POINT GONE (%d LEFT)", r2 ? 'A' + m->num_points - 1 : m->num_points, m->num_points); say(e, b2); }
        break;
    }
    case SDLK_o: {                                        /* an arena: a spawn point at the cursor (or not) */
        Map *m = &e->g->map;
        int r2;
        undo_push(e);
        if (m->custom_bases) { say(e, "GARAGES ARE THE STARTING POSITIONS"); break; }
        r2 = toggle_point(m->spawn_tx, m->spawn_ty, &m->num_spawns, 8, e->cx, e->cy);
        if (m->arena && m->num_spawns < 2) { m->arena = 0; rebuild(e); }   /* (an arena needs two at least) */
        e->dirty = 1;
        if (r2 < 0) say(e, "EIGHT SPAWN POINTS ALREADY: O ON ONE TAKES IT AWAY");
        else { char b2[48]; snprintf(b2, sizeof b2, r2 ? "SPAWN POINT %d OF 8" : "SPAWN POINT GONE (%d LEFT)", m->num_spawns); say(e, b2); }
        break;
    }
    case SDLK_n: {                                        /* an arena (No camps), or camps again */
        Map *m = &e->g->map;
        if (m->custom_bases) { say(e, "CHOOSE THE GAME MODE IN MAP OPTIONS"); break; }
        if (!m->arena && m->num_spawns < 2) { say(e, "AN ARENA NEEDS SPAWN POINTS: O, TWO AT LEAST"); break; }
        undo_push(e);
        m->arena = !m->arena;
        if (!m->arena && e->g->bases[TEAM_PLAYER].x0 < 0) {   /* (camps again: where they'd go on a new map) */
            e->g->bases[TEAM_PLAYER].x0 = 10;  e->g->bases[TEAM_PLAYER].y0 = 100;
            e->g->bases[TEAM_ENEMY].x0 = 100;  e->g->bases[TEAM_ENEMY].y0 = 10;
        }
        rebuild(e);
        e->dirty = 1;
        say(e, m->arena ? "AN ARENA: NO CAMPS, THE SPAWN POINTS" : "CAMPS AGAIN");
        break;
    }
    case SDLK_l: {                                        /* the modes it's made for */
        undo_push(e);
        if (e->g->map.custom_bases) { say(e, "CHOOSE THE GAME MODE IN MAP OPTIONS"); break; }
        e->modes = (e->modes + 1) % 6;
        e->dirty = 1;
        say(e, ed_modes_say[e->modes]);
        break;
    }
    case SDLK_x: {                                        /* the extras: not said, none, pickups, the hill, both */
        Map *m = &e->g->map;
        static const char *xs[4] = { "EXTRAS: NONE", "EXTRAS: PICKUPS", "EXTRAS: THE HILL", "EXTRAS: PICKUPS AND THE HILL" };
        undo_push(e);
        if (!m->has_extras) { m->has_extras = 1; m->extras = 0; }
        else if (m->extras < 3) m->extras++;
        else m->has_extras = 0;
        e->dirty = 1;
        say(e, m->has_extras ? xs[m->extras & 3] : "EXTRAS: AS THE SERVER SAYS");
        break;
    }
    case SDLK_DELETE: case SDLK_BACKSPACE: {
        int t = e->tool;
        e->tool = TOOL_ERASE;
        apply(e, 1);
        e->tool = t;
        break;
    }
    default: break;
    }
    if (menu_action) return ED_NOTHING;
    if (key == SDLK_i)
        eyedropper(e);
    if (key == SDLK_MINUS || key == SDLK_EQUALS || (wheel && (SDL_GetModState() & KMOD_CTRL))) {
        zoom_step(e, key == SDLK_MINUS ? -1 : key == SDLK_EQUALS ? 1 : wheel > 0 ? 1 : -1);
        set_view(e);
        wheel = 0;
    }
    if (key == SDLK_h)
        e->grid ^= 1;
    if (wheel && !right_panel) {
        if (e->shape_stage == ED_TERRAIN_DRAFT || editor_scatter_selected(e)) {
            if (wheel > 0 && e->brush < 5) e->brush++;
            if (wheel < 0 && e->brush > 1) e->brush--;
        } else step_tool(e, wheel > 0 ? -1 : 1);
    }

    if (click && mx >= 314 && mx < 354 && my >= 155 && my < 195) {
        e->cx = (mx - 314) * e->g->map.w / 40;
        e->cy = (my - 155) * e->g->map.h / 40;
        place_camera(e);
        e->last_buttons = buttons;
        e->last_mx = mx;
        e->last_my = my;
        return ED_NOTHING;
    }
    /* the cursor on the keys: one step, then after a short pause a steady
     * walk of about 14 tiles a second, whatever the frame rate */
    {
        uint32_t now = SDL_GetTicks();
        if (!(nav & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT))) e->next_step = 0;
        else if (pressed & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT)) e->next_step = now + 280;
        else if (e->next_step && now >= e->next_step) {
            e->next_step = now + 70;
            pressed |= nav;
        }
        if (pressed & IN_LEFT) dx = -1;
        if (pressed & IN_RIGHT) dx = 1;
        if (pressed & IN_UP) dy = -1;
        if (pressed & IN_DOWN) dy = 1;
    }
    if (dx || dy) {
        e->cx += dx; e->cy += dy;
        if (e->cx < 0) e->cx = 0;
        if (e->cy < 0) e->cy = 0;
        if (e->cx >= e->g->map.w) e->cx = e->g->map.w - 1;
        if (e->cy >= e->g->map.h) e->cy = e->g->map.h - 1;
        keep_cursor_in_view(e);
    }

    /* the mouse: hold the right (or middle) button and drag to scroll, like an
     * RTS; a right click without dragging erases; the left button paints */
    {
        int pan = SDL_BUTTON(SDL_BUTTON_RIGHT) | SDL_BUTTON(SDL_BUTTON_MIDDLE);
        int down = buttons & ~e->last_buttons, up = e->last_buttons & ~buttons;
        if (down & pan) { e->drag = 1; e->drag_moved = 0; }
        if (e->drag && (buttons & pan)) {
            int ddx = mx - e->last_mx, ddy = my - e->last_my;
            if (ddx || ddy) {
                e->view_x -= ddx * TILE_SIZE / tile_size(e);
                e->view_y -= ddy * TILE_SIZE / tile_size(e);
                e->drag_moved += (ddx < 0 ? -ddx : ddx) + (ddy < 0 ? -ddy : ddy);
                set_view(e);
            }
        }
        canvas_camera(e, &cam_x, &cam_y);
        e->mouse_tile = mx >= VIEW.x && my >= VIEW.y && mx < VIEW.x + VIEW.w && my < VIEW.y + VIEW.h;
        if (e->mouse_tile && !e->drag && (mx != e->last_mx || my != e->last_my || buttons)) {
            e->cx = (mx - VIEW.x + cam_x) / tile_size(e); /* the cursor follows the mouse */
            e->cy = (my - VIEW.y + cam_y) / tile_size(e);
        }
        if (e->drag && (up & pan)) {
            if ((up & SDL_BUTTON(SDL_BUTTON_RIGHT)) && e->drag_moved < 4 && e->mouse_tile && e->shape_stage != ED_TERRAIN_DRAFT) {
                int t = e->tool;                                  /* a plain right click: erase */
                e->tool = TOOL_ERASE;
                apply(e, 1);
                e->tool = t;
            }
            if (!(buttons & pan)) e->drag = 0;
        }
        if (!e->drag && (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) && e->mouse_tile) {
            int pressed_mouse = (down & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
            int bridge = tools[e->tool].kind == K_BRIDGE_TEMPLATE;
            int move = pressed_mouse && e->shape_stage == ED_TERRAIN_DRAFT && !bridge && e->waypoint_move < 0 ?
                       waypoint_at_cursor(e) : -1;
            if (move >= 0) {
                e->waypoint_move = move;
                e->terrain_drag = TERRAIN_DRAG_POINT;
                e->shape_valid = -1;
            } else {
                int start_bridge = pressed_mouse && !e->shape_stage && bridge && !e->mark && !e->paste;
                apply(e, pressed_mouse);
                if (start_bridge && e->shape_stage == ED_TERRAIN_DRAFT) e->terrain_drag = TERRAIN_DRAG_SPAN;
            }
        }
        if (e->terrain_drag && (up & SDL_BUTTON(SDL_BUTTON_LEFT))) {
            int drag_kind = e->terrain_drag;
            e->terrain_drag = 0;
            if (e->shape_stage == ED_TERRAIN_DRAFT && drag_kind == TERRAIN_DRAG_POINT) {
                if (e->mouse_tile && e->waypoint_move >= 0) terrain_point(e);
                else { e->waypoint_move = -1; e->shape_valid = -1; }
            } else if (e->mouse_tile && e->shape_stage == ED_TERRAIN_DRAFT &&
                       (e->waypoints[0].x != e->cx || e->waypoints[0].y != e->cy)) {
                terrain_confirm(e);
            }
        }
        e->last_mx = mx; e->last_my = my; e->last_buttons = buttons;
    }
    if (!e->wait_fire && (nav & IN_FIRE)) apply(e, (pressed & IN_FIRE) != 0);
    else if (nav & IN_MINE) {                            /* B on a pad: erase (as a right click) */
        int t = e->tool;
        e->tool = TOOL_ERASE;
        apply(e, (pressed & IN_MINE) != 0);
        e->tool = t;
    }
    return ED_NOTHING;
}

static int paste_transaction(Editor *e, int commit, char error[64]) {
    if (e->paste_move && clip.layers)
        return map_selection_layers(&e->g->map, e->g->bases, e->selection, MAP_SELECTION_MOVE,
                                    e->cx, e->cy, e->g->biome, (unsigned)clip.layers, commit, error);
    if (e->paste_move && clip.terrain_only)
        return map_terrain_selection_edit(&e->g->map, e->g->bases, e->selection, MAP_SELECTION_MOVE,
                                          e->cx, e->cy, 0, 0, e->g->biome, commit, error);
    if (e->paste_move)
        return map_selection_edit(&e->g->map, e->g->bases, e->selection, MAP_SELECTION_MOVE, e->cx, e->cy, 0,
                                  0, e->g->biome, commit, error);
    return map_clip_paste(&e->g->map, e->g->bases, &clip, e->cx, e->cy, commit, e->g->biome, error);
}
static int edit_selected_layers(Editor *e, MapSelection r, int action, int from, int to, int commit,
                                char error[64])
{
    if (action == MAP_SELECTION_REPLACE && (e->layer_locks & MAP_LAYER_GROUND)) {
        snprintf(error, 64, "UNLOCK THE GROUND LAYER TO REPLACE TERRAIN");
        return -1;
    }
    if (e->terrain_only || (action == MAP_SELECTION_REPLACE && e->layer_locks != MAP_LAYER_ZONES))
        return map_terrain_selection_edit(&e->g->map, e->g->bases, r, action, 0, 0, from, to,
                                           e->g->biome, commit, error);
    if (e->layer_locks != MAP_LAYER_ZONES)
        return map_selection_layers(&e->g->map, e->g->bases, r, action, 0, 0, e->g->biome,
                                    MAP_LAYER_ALL & ~e->layer_locks, commit, error);
    return map_selection_edit(&e->g->map, e->g->bases, r, action, 0, 0, from, to, e->g->biome, commit, error);
}

static void selection_action(Editor *e, int action) {
    char error[64];
    if (!e->selected) {
        say(e, "SELECT AN AREA FIRST");
        return;
    }
    MapSelection r = e->selection;
    if (action == E_MOVE || action == E_DUPLICATE || action == E_CUT) {
        if (copy_selection(e, r, error)) {
            say(e, error);
            return;
        }
        if (action == E_CUT) {
            undo_push(e);
            if (edit_selected_layers(e, r, MAP_SELECTION_DELETE, 0, 0,
                                   1, error)) {
                say(e, error);
                return;
            }
        }
        paste(e);
        e->paste_move = action == E_MOVE;
        say(e, action == E_MOVE ? "MOVE PREVIEW; SOURCE STAYS UNTIL FIRE" : "PASTE THE COPIED SELECTION");
        return;
    }
    int op = action == E_DELETE_SELECTION ? MAP_SELECTION_DELETE : MAP_SELECTION_REPLACE;
    if (op == MAP_SELECTION_REPLACE && tools[e->tool].kind != K_TILE) {
        say(e, "SELECT THE REPLACEMENT TERRAIN TOOL");
        return;
    }
    undo_push(e);
    if (edit_selected_layers(e, r, op, e->layer_locks != MAP_LAYER_ZONES ? -1 : e->g->map.type[r.y0][r.x0],
                             tools[e->tool].v, 1, error))
        say(e, error);
    else {
        e->dirty = 1;
        say(e, "SELECTION UPDATED - UNDO TO RESTORE");
    }
}
static void shape_apply(Editor *e, int pressed) {
    if (!pressed)
        return;
    if (e->shape_stage == 1) {
        e->shape.x0 = e->cx;
        e->shape.y0 = e->cy;
        e->shape_stage = 2;
        e->wait_fire = 1;
        say(e, "MOVE TO END / RIM; FIRE TO DRAW");
        return;
    }
    char error[64];
    e->shape.x1 = e->cx;
    e->shape.y1 = e->cy;
    if (map_shape_mask(&e->g->map, &e->shape, &shape_mask, error) ||
        map_shape_paint(&e->g->map, e->g->bases, &shape_mask, e->shape_tile, e->g->biome, 0, error)) {
        say(e, error);
        return;
    }
    undo_push(e);
    map_shape_paint(&e->g->map, e->g->bases, &shape_mask, e->shape_tile, e->g->biome, 1, error);
    e->shape_stage = 0;
    e->dirty = 1;
    e->wait_fire = 1;
    e->blocked_buttons |= SDL_BUTTON(SDL_BUTTON_LEFT);
    say(e, "SHAPE DRAWN - ONE UNDO STEP");
}
static void editor_menu_draw(SDL_Renderer *r, const HudColors *c, const Editor *e)
{
    const char *const *titles = menu_titles;
    int i, n = e->menu == E_OPEN ? open_count + 1 : menu_counts[e->menu];
    int first = menu_first(e);
    ui_panel(r, MENU_X, MENU_Y, MENU_W, n >= 9 ? 181 : 166);
    if (!e->confirm && first) ui_text(r, MENU_X + MENU_W - 52, 38, 1, c->value, "^ MORE");
    if (!e->confirm && e->menu != E_OPEN && first + MENU_VISIBLE < n)
        ui_text(r, MENU_X + MENU_W - 52, MENU_TOP + MENU_VISIBLE * MENU_ROW - 2, 1, c->value, "v MORE");
    ui_text_bold(r, MENU_X + 11, 34, 1, c->value, e->confirm ? "CONFIRM" : titles[e->menu]);
    if (e->confirm) {
        if (e->confirm == E_APPLY) {
            MapResizeInfo loss;
            char error[64], line[48];
            int blocked = map_edit_resize(e->g, e->option_size, 0, &loss, error);
            SDL_Rect preview = {MENU_X + 220, 48, 68, 58};
            render_map_preview(r, e->g, &preview, 0);
            int extent = map_size_tiles[e->option_size];
            SDL_Rect crop = {preview.x, preview.y, preview.w * extent / e->g->map.w,
                             preview.h * extent / e->g->map.h};
            if (crop.w > preview.w)
                crop.w = preview.w;
            if (crop.h > preview.h)
                crop.h = preview.h;
            SDL_SetRenderDrawColor(r, 255, 100, 70, 255);
            SDL_RenderDrawRect(r, &crop);
            ui_text(r, MENU_X + 11, 52, 1, UI_WHITE, "KEEP MAP AT TOP LEFT");
            snprintf(line, sizeof line, "TILES %d / BUILDINGS %d", loss.tiles, loss.buildings);
            ui_text(r, MENU_X + 11, 65, 1, UI_WHITE, line);
            snprintf(line, sizeof line, "GARAGES %d / TARGETS %d", loss.garages, loss.objectives);
            ui_text(r, MENU_X + 11, 78, 1, UI_WHITE, line);
            snprintf(line, sizeof line, "SPAWNS %d / AREAS %d", loss.spawns, loss.areas);
            ui_text(r, MENU_X + 11, 91, 1, UI_WHITE, line);
            if (blocked) {
                snprintf(line, sizeof line, "%.35s", error);
                ui_text(r, MENU_X + 11, 144, 1, UI_WHITE, line);
            } else
                ui_text(r, MENU_X + 11, 144, 1, UI_GREY,
                        loss.players ? "PLAYER COUNT CHANGES; CHECK GARAGES"
                                     : "UNDO RESTORES THE PREVIOUS SIZE");
        } else {
            const char *msg = e->confirm == E_EXIT ? "DISCARD CHANGES AND EXIT?" : "REPLACE THE CURRENT MAP?";
            ui_text(r, MENU_X + 11, 72, 1, UI_WHITE, msg);
            if (e->dirty)
                ui_text(r, MENU_X + 11, 89, 1, UI_WHITE, "UNSAVED CHANGES WILL BE LOST.");
        }
        for (i = 0; i < 2; i++) {
            int x = MENU_X + 8 + i * (MENU_W / 2);
            ui_fill(r, x, 111, MENU_W / 2 - 16, 20, e->confirm_yes == i ? c->value : (Rgb){ 16, 16, 12 });
            ui_text_bold(r, x + 6, 117, 1, e->confirm_yes == i ? (Rgb){ 20, 18, 10 } : UI_WHITE, i ? "CONTINUE" : "CANCEL");
        }
        return;
    }
    for (i = first; i < n && i < first + menu_visible(e); i++) {
        int row = i - first, y = MENU_TOP + row * MENU_ROW;
        int enabled = menu_row_enabled(e, i), on = enabled && e->msel == i;
        const char *name, *value = NULL;
        char label[34], count[24];
        Rgb fg = on ? (Rgb){ 20, 18, 10 } : enabled ? UI_WHITE : UI_GREY;
        if (e->menu == E_OPEN) {
            snprintf(label, sizeof label, "%.33s", i == open_count ? "BACK" : open_maps[i].name);
            name = label;
        } else name = menu_rows[e->menu][i].name;
        if (e->menu == E_TEST) {
            static const char *levels[] = {"", "EASY", "NORMAL", "HARD"};
            switch (menu_rows[E_TEST][i].action) {
            case E_TEST_TEAM: value = test_opts.team == TEAM_PLAYER ? "CAMP" : "FORTRESS"; break;
            case E_TEST_ALLIES: snprintf(count, sizeof count, "%d", test_opts.allies); value = count; break;
            case E_TEST_FOES: snprintf(count, sizeof count, "%d", test_opts.foes); value = count; break;
            case E_TEST_LEVEL: value = levels[test_opts.level >= AI_EASY && test_opts.level <= AI_HARD ? test_opts.level : AI_NORMAL]; break;
            }
        }
        if (e->menu == E_RANDOM) {
            int act = menu_rows[E_RANDOM][i].action, pct = -1;
            if (act == E_GEN_SEED) { snprintf(count, sizeof count, "%u", (unsigned)(e->seed % 100000u)); value = count; }
            if (act == E_GEN_WATER) pct = gen_style.water;
            if (act == E_GEN_FOREST) pct = gen_style.forest;
            if (act == E_GEN_ROCKS) pct = gen_style.rocks;
            if (act == E_GEN_ROADS) pct = gen_style.roads;
            if (act == E_GEN_BUILDINGS) pct = gen_style.buildings;
            if (act == E_GEN_SYMMETRY) value = gen_style.symmetric ? "180 DEGREES" : "OFF";
            if (pct >= 0) { snprintf(count, sizeof count, act == E_GEN_WATER && gen_style.shores ? "%d%% + SHORES" : "%d%%", pct); value = count; }
        }
        if (e->menu == E_VIEW && menu_rows[E_VIEW][i].action == E_COVERAGE) {
            static const char *whose[] = {"OFF", "CAMP TANKS", "FORTRESS TANKS"};
            value = whose[e->coverage % 3];
        }
        if (e->menu == E_SELECTION && menu_rows[E_SELECTION][i].action >= E_LOCK_GROUND &&
            menu_rows[E_SELECTION][i].action <= E_LOCK_ZONES)
            value = (e->layer_locks & (1 << (menu_rows[E_SELECTION][i].action - E_LOCK_GROUND))) ?
                    "LOCKED" : "EDITABLE";
        if (e->menu == E_SELECTION && menu_rows[E_SELECTION][i].action == E_TERRAIN_ONLY)
            value = e->terrain_only ? "ON" : "OFF";
        if (e->menu == E_EDIT && menu_rows[E_EDIT][i].action == E_SYMMETRY) {
            static const char *modes[] = {"OFF", "LEFT/RIGHT", "TOP/BOTTOM", "180"};
            value = modes[e->symmetry];
        }
        if (e->menu == E_OPTIONS) {
            switch (menu_rows[E_OPTIONS][i].action) {
            case E_WORLD: value = biome_name((Biome)e->option_world); break;
            case E_WEATHER:
                if (enabled) value = e->option_weather ? weather_label(e->option_weather - 1) : "ANY";
                break;
            case E_TIME: value = time_name(e->option_time); break;
            case E_MUSIC: value = soundtrack_title(soundtrack_for_map(e->option_world, e->option_music)); break;
            case E_SIZE: value = map_size_name[e->option_size]; break;
            case E_MODE: value = (e->g->map.custom_bases || e->option_size != e->g->map.size) ? map_mode_names[e->option_mode] : "IMPORTED"; break;
            case E_BRIDGES:
                value = e->option_world == BIOME_MOON || e->option_world == BIOME_CLASSIC ||
                        (e->g->map.custom_bases && e->option_mode == MAP_MODE_CLASSIC) ? "NONE IN THIS WORLD"
                        : e->option_bridges_fixed ? "STAY BROKEN" : "CAN BE REBUILT";
                break;
            case E_PLAYERS:
                snprintf(count, sizeof count, "%d", e->option_players);
                value = (e->g->map.custom_bases || e->option_size != e->g->map.size) ? count : "IMPORTED";
                break;
            }
        }
        ui_fill(r, MENU_X + 7, y, MENU_W - 14, MENU_ROW - 2, on ? c->value : (Rgb){ 17, 18, 15 });
        ui_text_bold(r, MENU_X + 12, y + 3, 1, fg, name);
        if (value) ui_text(r, MENU_X + MENU_W - 12 - ui_text_width(value, 1), y + 3, 1, on ? fg : c->value, value);
    }
    if (e->menu == E_OPTIONS && e->option_auto_mode && !e->msg_t &&
        (e->g->map.custom_bases || e->option_size != e->g->map.size))
        ui_text(r, MENU_X + 11, 198, 1, c->value, mode_auto_notice);
    else
        ui_text(r, MENU_X + 11, e->menu == E_OPTIONS ? 198 : 177, 1, e->msg_t ? c->value : UI_GREY, e->msg_t ? e->msg : "FIRE SELECT   MINE / ESC BACK");
}

static void details_draw(SDL_Renderer *r, const HudColors *c, Editor *e)
{
    int branches = e->details == 2, done = branches ? 3 : DETAIL_DONE;
    const int *rows = branches ? branch_y : detail_y;
    const char *const *labels = branches ? branch_labels : detail_labels;
    ui_backdrop(r, 0, 0, 384, 216);
    ui_panel(r, 22, 8, 340, 200);
    ui_text_bold(r, 35, 20, 1, c->value, branches ? "CAMPAIGN BRANCHES" : "MAP DETAILS");
    for (int i = 0; i < done; i++) {
        size_t cap, len;
        const char *value = i == e->detail_edit ? e->detail_draft : detail_field(e, i, &cap);
        int line, lines = !branches && i == 1 ? 5 : 1;
        len = strlen(value);
        if (lines == 1 && len > 38) value += len - 38;
        ui_box(r, 32, rows[i], 320, rows[i + 1] - rows[i] - 3);
        ui_text(r, 38, rows[i] + 3, 1, i == e->detail_row ? c->value : UI_GREY, labels[i]);
        for (line = 0; line < lines && *value; line++) {
            char chunk[39];
            size_t n = strlen(value);
            if (n > sizeof chunk - 1) n = sizeof chunk - 1;
            memcpy(chunk, value, n); chunk[n] = 0;
            ui_text(r, 38, rows[i] + 12 + 8 * line, 1, UI_WHITE, chunk);
            value += n;
        }
    }
    ui_box(r, 32, rows[done], 320, 16);
    ui_text(r, 38, rows[done] + 4, 1, e->detail_row == done ? c->value : UI_WHITE,
            e->detail_edit >= 0 ? "APPLY FIELD" : "DONE");
    const char *hint = branches ? "OBJECTIVE EXAMPLE: 3 RESCUE.OFPMAP" : e->detail_row == 4 ? "USE THE NEXT MAP FILE NAME, OR LEAVE EMPTY" :
                                           "CONTACT IS PUBLIC WHEN UPLOADED";
    ui_text(r, 34, 204, 1, UI_GREY, e->detail_edit >= 0 ? "ENTER APPLY   ESC CANCEL" : hint);
}

static void editor_overview_draw(SDL_Renderer *r, const HudColors *c, const Editor *e)
{
    const Map *m = &e->g->map;
    int x = OVERVIEW.x + e->overview_x * OVERVIEW.w / m->w;
    int y = OVERVIEW.y + e->overview_y * OVERVIEW.h / m->h;
    int team;
    ui_backdrop(r, 0, 0, 384, 216);
    ui_frame(r, OVERVIEW.x - 3, OVERVIEW.y - 3, OVERVIEW.w + 6, OVERVIEW.h + 6);
    ui_text_bold(r, OVERVIEW.x, 8, 1, c->value, e->overview == 2 ? "SET TEAM AREAS" : "MAP OVERVIEW");
    if (e->overview == 2) {
        ui_box(r, 15, 28, 80, 15); ui_box(r, 15, 44, 80, 15);
        ui_text(r, 22, 32, 1, e->area_team == 0 ? c->value : UI_WHITE, "TEAM 1");
        ui_text(r, 22, 48, 1, e->area_team == 1 ? c->value : UI_WHITE, "TEAM 2");
        ui_text(r, 15, 71, 1, UI_GREY, "DRAG TO DRAW");
        ui_text(r, 15, 84, 1, UI_GREY, "DRAG TO MOVE");
        ui_text(r, 15, 97, 1, UI_GREY, "EDGES RESIZE");
    }
    render_map_preview(r, e->g, &OVERVIEW, e->frame);
    for (team = 0; team < 2 && m->custom_bases; team++) {
        const Base *b = e->area.active && e->area.team == team ? &e->area.bounds : &e->g->bases[team];
        SDL_Rect zone = { OVERVIEW.x + b->x0 * OVERVIEW.w / m->w, OVERVIEW.y + b->y0 * OVERVIEW.h / m->h,
                          (b->x1 - b->x0 + 1) * OVERVIEW.w / m->w, (b->y1 - b->y0 + 1) * OVERVIEW.h / m->h };
        Rgb color = render_side_rgb(team);
        SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
        SDL_RenderDrawRect(r, &zone);
        if (e->overview == 2) {
            int right = zone.x + zone.w - 1, bottom = zone.y + zone.h - 1;
            ui_fill(r, zone.x - 1, zone.y - 1, 4, 4, color);
            ui_fill(r, right - 2, zone.y - 1, 4, 4, color);
            ui_fill(r, zone.x - 1, bottom - 2, 4, 4, color);
            ui_fill(r, right - 2, bottom - 2, 4, 4, color);
        }
    }
    if (e->overview == 1 || e->area_keyboard || !e->area.active) {
        ui_fill(r, x - 4, y - 1, 9, 3, (Rgb){0, 0, 0});
        ui_fill(r, x - 1, y - 4, 3, 9, (Rgb){0, 0, 0});
        ui_fill(r, x - 3, y, 7, 1, UI_WHITE);
        ui_fill(r, x, y - 3, 1, 7, UI_WHITE);
    }
    ui_text(r, 15, 202, 1, UI_WHITE, e->overview == 1 ? "CLICK OR FIRE TO JUMP    ESC BACK" :
            e->msg_t ? e->msg : "TAB TEAM   FIRE START / APPLY   ESC BACK");
}

static void editor_check_draw(SDL_Renderer *r, const HudColors *c, const Editor *e)
{
    const SDL_Rect preview = { 142, 31, 100, 100 };
    const Map *m = &e->g->map;
    Rgb bad = {255, 110, 90};
    int x, y, i;
    ui_backdrop(r, 0, 0, 384, 216);
    ui_panel(r, 8, 7, 368, 203);
    ui_text_bold(r, 16, 15, 1, c->value, "VALIDATE MAP");
    ui_text(r, 16, 39, 1, render_side_rgb(0), "TEAM 1 ROUTE");
    ui_text(r, 16, 52, 1, render_side_rgb(1), "TEAM 2 ROUTE");
    ui_text(r, 16, 67, 1, UI_GREY, "DOTTED: BREACH");
    render_map_preview(r, e->g, &preview, 0);
    for (y = 0; y < m->h; y++)
        for (x = 0; x < m->w; x++) {
            unsigned mask = e->check.route[y][x];
            int px = preview.x + x * preview.w / m->w, py = preview.y + y * preview.h / m->h;
            if (!mask || (!(mask & 3) && ((px + py) & 1))) continue;
            ui_fill(r, px, py, 1, 1, (mask & 5) && (mask & 10) ? UI_WHITE : render_side_rgb((mask & 10) != 0));
        }
    for (i = 0; i < e->check.count; i++) {
        const MapIssue *p = &e->check.issues[i];
        if (map_issue_has_location(m, p)) {
            x = preview.x + p->x * preview.w / m->w;
            y = preview.y + p->y * preview.h / m->h;
            ui_fill(r, x - 1, y - 1, 3, 3, i < e->check.errors ? bad : c->value);
            if (i == e->check_row) ui_frame(r, x - 3, y - 3, 7, 7);
        }
    }
    ui_text(r, 251, 39, 1, e->check.errors ? bad : c->value,
            e->check.errors ? "BLOCKED ROUTES" : e->check.count ? "HAS WARNINGS" : "ROUTES CLEAR");
    if (!e->validation_pending) {                        /* fairness: the guns and the water on each side's way */
        static MapRouteExposure ex[2];
        static unsigned seen_frame;
        char fire[48], water[48];
        if (seen_frame != e->frame / 30 || !ex[0].tiles) { seen_frame = e->frame / 30; map_route_exposure(m, &e->check, ex); }
        if (ex[0].tiles || ex[1].tiles) {
            map_exposure_lines(ex, fire, water);
            ui_text(r, 16, 124, 1, UI_GREY, fire);
        }
    }
    for (int side = 0; side < 2; side++) {
        for (int route = 0; route < e->check.metric_count[side] && route < 3; route++) {
            const MapRouteMetric *metric = &e->check.metrics[side][route]; char distance[24];
            if (metric->distance < 0) snprintf(distance, sizeof distance, "NO ROUTE");
            else snprintf(distance, sizeof distance, "%d TILES%s", metric->distance, metric->breach ? " B" : "");
            ui_text(r, side ? 251 : 16, 89 + route * 11, 1, render_side_rgb(side), distance);
        }
    }
    for (i = e->check_scroll; i < e->check.count && i < e->check_scroll + MAP_CHECK_ROWS; i++) {
        int top = CHECK_TOP + (i - e->check_scroll) * CHECK_ROW_H;
        if (i == e->check_row) ui_fill(r, 13, top, 358, CHECK_ROW_H, c->frame_dark);
        ui_text(r, 16, top + 2, 1, i < e->check.errors ? bad : UI_WHITE, e->check.issues[i].text);
    }
    ui_box(r, CHECK_JUMP.x, CHECK_JUMP.y, CHECK_JUMP.w, CHECK_JUMP.h);
    ui_text(r, CHECK_JUMP.x + 5, CHECK_JUMP.y + 3, 1, check_jump_available(e) ? c->value : UI_GREY, "JUMP TO ISSUE");
    ui_box(r, CHECK_BACK.x, CHECK_BACK.y, CHECK_BACK.w, CHECK_BACK.h);
    ui_text(r, CHECK_BACK.x + 5, CHECK_BACK.y + 3, 1, UI_WHITE, "BACK");
    ui_box(r, CHECK_ROUTES.x, CHECK_ROUTES.y, CHECK_ROUTES.w, CHECK_ROUTES.h);
    ui_text(r, CHECK_ROUTES.x + 5, CHECK_ROUTES.y + 3, 1, c->value,
            e->check_overlay ? "< ROUTES ON >" : "< ROUTES OFF >");
}

static void bridge_draw(SDL_Renderer *r, const HudColors *c, const Editor *e)
{
    const SDL_Rect preview = {19, 34, 96, 96};
    const Map *m = &e->g->map;
    Rgb orange = {255, 155, 75};
    char line[64];
    ui_backdrop(r, 0, 0, 384, 216);
    ui_panel(r, 8, 7, 368, 203);
    ui_text_bold(r, 16, 15, 1, c->value, "BRIDGE-OUT ROUTE PREVIEW");
    render_map_preview(r, e->g, &preview, 0);
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            if (bridge_report.deck[y][x])
                ui_fill(r, preview.x + x * preview.w / m->w, preview.y + y * preview.h / m->h, 2, 2, orange);
    snprintf(line, sizeof line, "%d DECK TILES REMOVED", bridge_report.tiles);
    ui_text(r, 129, 35, 1, orange, line);
    if (e->bridge_pending) ui_text(r, 129, 55, 1, UI_WHITE, "COMPARING ROUTES...");
    else {
        for (int team = 0; team < 2; team++) {
            snprintf(line, sizeof line, "TEAM %d REPAIR %s", team + 1,
                     !bridge_report.repairable ? "DISABLED" :
                         bridge_report.repair_reached[team] ? "REACHABLE" : "UNREACHABLE");
            ui_text(r, 129, 54 + team * 12, 1, render_side_rgb(team), line);
        }
        snprintf(line, sizeof line, "%d ROUTES LOST OR NOW NEED A BREACH", bridge_report.count);
        ui_text(r, 123, 86, 1, UI_WHITE, line);
        int start = e->bridge_row >= 7 ? e->bridge_row - 6 : 0;
        for (int i = start; i < bridge_report.count && i < start + 7; i++) {
            const BridgeRouteLoss *loss = &bridge_report.losses[i];
            int y = 104 + (i - start) * 11;
            if (i == e->bridge_row) ui_fill(r, 123, y - 2, 241, 11, c->frame_dark);
            snprintf(line, sizeof line, "T%d START %d %s %d,%d %s", loss->team + 1,
                     loss->route.source, loss->route.kind, loss->route.x, loss->route.y,
                     loss->breach_only ? "BREACH" : "LOST");
            ui_text(r, 126, y, 1, render_side_rgb(loss->team), line);
        }
    }
    ui_text(r, 17, 194, 1, UI_GREY, "ESC/B: BACK   ENTER/FIRE: JUMP TO ROUTE START");
}

/* Draw only visible route tiles. Validation is invalidated by any undoable map edit. */
/* Changes since a named version: amber ground, green buildings added, red removed, blue changed side or kind */
static void reach_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y)
{
    if (!e->reach_overlay) return;
    int ts = tile_size(e);
    const Map *m = &e->g->map;
    SDL_RenderSetClipRect(r, &VIEW);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (int y = cam_y / ts < 0 ? 0 : cam_y / ts; y < m->h && y * ts < cam_y + VIEW.h; y++)
        for (int x = cam_x / ts < 0 ? 0 : cam_x / ts; x < m->w && x * ts < cam_x + VIEW.w; x++) {
            int tile = reach.tiles[y][x];
            if (!tile) continue;
            SDL_Rect box = {VIEW.x + x * ts - cam_x, VIEW.y + y * ts - cam_y, ts, ts};
            SDL_SetRenderDrawColor(r, tile == 1 ? 35 : 255, tile == 1 ? 225 : 170, 105, 100);
            SDL_RenderFillRect(r, &box);
        }
    SDL_Rect start = {VIEW.x + reach.x * ts - cam_x, VIEW.y + reach.y * ts - cam_y, ts, ts};
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderDrawRect(r, &start);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    char line[64];
    snprintf(line, sizeof line, "START %d,%d   %s", reach.x, reach.y, reach_job ? "CHECKING..." : "ESC HIDES");
    ui_text_shadow(r, VIEW.x + 3, VIEW.y + 3, 1, UI_WHITE, line);
    snprintf(line, sizeof line, "%d OPEN (GREEN)  %d BREACH (AMBER)", reach.open, reach.breach);
    ui_text_shadow(r, VIEW.x + 3, VIEW.y + 13, 1, UI_WHITE, line);
    SDL_RenderSetClipRect(r, NULL);
}

static void layer_refs_draw(SDL_Renderer *r, const Editor *e)
{
    if (!e->selected || (e->layer_locks & MAP_LAYER_ZONES)) return;
    uint32_t refs = map_zone_references(&e->g->map, e->selection);
    if (!refs) return;
    for (int row = 0; row < 3 && refs; row++) {
        char line[42] = "";
        if (!row) strcpy(line, "ZONE TRIGGERS");
        size_t n = strlen(line);
        for (int i = 0; i < MAP_TRIGGERS && n + 4 < sizeof line; i++) {
            if (!(refs & (UINT32_C(1) << i))) continue;
            n += (size_t)snprintf(line + n, sizeof line - n, " %d", i + 1);
            refs &= ~(UINT32_C(1) << i);
        }
        ui_text_shadow(r, VIEW.x + 3, VIEW.y + VIEW.h - 32 + row * 10, 1, UI_WHITE, line);
    }
}

static void diff_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y)
{
    int ts = tile_size(e), x, y;
    const Map *m = &e->g->map;
    char line[80];
    if (!e->diff) return;
    SDL_RenderSetClipRect(r, &VIEW);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (y = cam_y / ts < 0 ? 0 : cam_y / ts; y < m->h && y * ts < cam_y + VIEW.h; y++)
        for (x = cam_x / ts < 0 ? 0 : cam_x / ts; x < m->w && x * ts < cam_x + VIEW.w; x++) {
            int f = diff_mask[y][x];
            SDL_Rect tile = {VIEW.x + x * ts - cam_x, VIEW.y + y * ts - cam_y, ts, ts};
            if (!f) continue;
            if (f & MAP_DIFF_ADDED) SDL_SetRenderDrawColor(r, 60, 230, 90, 120);
            else if (f & MAP_DIFF_REMOVED) SDL_SetRenderDrawColor(r, 255, 60, 50, 130);
            else if (f & MAP_DIFF_CHANGED) SDL_SetRenderDrawColor(r, 80, 140, 255, 120);
            else SDL_SetRenderDrawColor(r, 255, 200, 40, 90);
            SDL_RenderFillRect(r, &tile);
            SDL_RenderDrawRect(r, &tile);
        }
    SDL_RenderSetClipRect(r, NULL);
    snprintf(line, sizeof line, "SINCE %.20s: %d TILES +%d -%d", diff_name, diff_info.tiles, diff_info.added, diff_info.removed);
    ui_text_shadow(r, VIEW.x + 3, VIEW.y + 3, 1, UI_WHITE, line);
    if (diff_info.zones || diff_info.triggers || diff_info.settings || diff_info.resized) {
        snprintf(line, sizeof line, "%s%d ZONES %d TRIGGERS %d SETTINGS", diff_info.resized ? "RESIZED  " : "",
                 diff_info.zones, diff_info.triggers, diff_info.settings);
        ui_text_shadow(r, VIEW.x + 3, VIEW.y + 13, 1, UI_GREY, line);
    }
}

/* Turret coverage: red where a gun has a tank on one of its firing lanes (it fires), amber where guns
 * see it but are off their lanes; deeper for more guns. */
static void coverage_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y)
{
    int ts = tile_size(e), x, y;
    const Map *m = &e->g->map;
    if (!e->coverage || e->coverage_stale) return;
    SDL_RenderSetClipRect(r, &VIEW);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (y = cam_y / ts < 0 ? 0 : cam_y / ts; y < m->h && y * ts < cam_y + VIEW.h; y++)
        for (x = cam_x / ts < 0 ? 0 : cam_x / ts; x < m->w && x * ts < cam_x + VIEW.w; x++) {
            int guns = coverage_map.guns[y][x], lanes = coverage_map.lanes[y][x];
            SDL_Rect tile = {VIEW.x + x * ts - cam_x, VIEW.y + y * ts - cam_y, ts, ts};
            if (!guns) continue;
            if (lanes) SDL_SetRenderDrawColor(r, 255, 50, 40, (Uint8)(50 + 30 * (lanes > 4 ? 4 : lanes)));
            else SDL_SetRenderDrawColor(r, 255, 190, 40, (Uint8)(30 + 15 * (guns > 4 ? 4 : guns)));
            SDL_RenderFillRect(r, &tile);
        }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_RenderSetClipRect(r, NULL);
}

static void editor_routes_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y)
{
    int ts = tile_size(e);
    const Map *m = &e->g->map;
    int x, y, start_x = cam_x / ts, start_y = cam_y / ts;
    if (!e->check_overlay) return;
    SDL_RenderSetClipRect(r, &VIEW);
    for (int i = 0; i < e->check.count; i++)
        if (map_issue_has_location(&e->g->map, &e->check.issues[i])) {
            int px = VIEW.x + e->check.issues[i].x * ts - cam_x + 8,
                py = VIEW.y + e->check.issues[i].y * ts - cam_y + 8;
            Rgb color = i < e->check.errors ? (Rgb){255, 85, 70} : (Rgb){255, 210, 70};
            ui_fill(r, px - 3, py, 7, 1, color);
            ui_fill(r, px, py - 3, 1, 7, color);
        }
    SDL_RenderSetClipRect(r, &VIEW);
    for (y = start_y < 0 ? 0 : start_y; y < m->h && y * ts < cam_y + VIEW.h; y++)
        for (x = start_x < 0 ? 0 : start_x; x < m->w && x * ts < cam_x + VIEW.w; x++) {
            unsigned mask = e->check.route[y][x];
            int px = VIEW.x + x * ts - cam_x, py = VIEW.y + y * ts - cam_y;
            Rgb color = (mask & 5) && (mask & 10) ? UI_WHITE : render_side_rgb((mask & 10) != 0);
            if (!mask) continue;
            /* Two dots per tile: a continuous route is easy to follow without hiding objects. */
            ui_fill(r, px + ts / 2 - 1, py + ts / 2 - 1, 3, 3, color);
            if (mask & 3)
                ui_fill(r, px + ts / 2 - 1, py + 1, 3, 2, color);
        }
    if (check_jump_available(e)) {
        const MapIssue *issue = &e->check.issues[e->check_row];
        int px = VIEW.x + issue->x * ts - cam_x, py = VIEW.y + issue->y * ts - cam_y;
        ui_fill(r, px - 2, py - 2, ts + 4, 2, UI_WHITE);
        ui_fill(r, px - 2, py + ts, ts + 4, 2, UI_WHITE);
        ui_fill(r, px - 2, py, 2, ts, UI_WHITE);
        ui_fill(r, px + ts, py, 2, ts, UI_WHITE);
    }
    SDL_RenderSetClipRect(r, NULL);
}

static void canvas_draw(SDL_Renderer *r, const Style *st, const Editor *e, int cam_x, int cam_y) {
    int ts = tile_size(e);
    const Map *m = &e->g->map;
    SDL_RenderSetClipRect(r, &VIEW);
    for (int y = cam_y / ts; y < m->h && y * ts < cam_y + VIEW.h; y++)
        for (int x = cam_x / ts; x < m->w && x * ts < cam_x + VIEW.w; x++) {
            SDL_Rect q = {VIEW.x + x * ts - cam_x, VIEW.y + y * ts - cam_y, ts, ts};
            render_editor_art(r, st, m->sid[y][x] ? TILE_SAND : m->type[y][x], 0, &q, 255);
        }
    for (int i = 0; i < m->num_st; i++) {
        const Structure *b = &m->st[i];
        if (!b->type || (!b->hp && !(struct_info[b->type].flags & SF_INDESTRUCTIBLE)))
            continue;
        SDL_Rect q = {VIEW.x + b->x * ts - cam_x, VIEW.y + b->y * ts - cam_y, struct_info[b->type].w * ts,
                      struct_info[b->type].h * ts};
        if (SDL_HasIntersection(&q, &VIEW))
            render_editor_art(r, st, TILE_SAND, b->type, &q, 255);
    }
    if (e->grid) {
        SDL_SetRenderDrawColor(r, 40, 40, 35, 130);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (int x = VIEW.x - cam_x % ts; x < VIEW.x + VIEW.w; x += ts)
            SDL_RenderDrawLine(r, x, VIEW.y, x, VIEW.y + VIEW.h);
        for (int grid_y = VIEW.y - cam_y % ts; grid_y < VIEW.y + VIEW.h; grid_y += ts)
            SDL_RenderDrawLine(r, VIEW.x, grid_y, VIEW.x + VIEW.w, grid_y);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    }
    SDL_RenderSetClipRect(r, NULL);
}
static void editor_draw_impl(SDL_Renderer *r, const Theme *t, const Style *st, Editor *e);
void editor_draw(SDL_Renderer *r, const Theme *t, const Style *st, Editor *e)
{
    editor_draw_impl(r, t, st, e);
    if (e->palette && !e->recovery_pending) palette_draw(r, &t->hud, e);
}

static void editor_draw_impl(SDL_Renderer *r, const Theme *t, const Style *st, Editor *e)
{
    if (e->recovery_pending) {
        ui_fill(r, 0, 0, 384, 216, (Rgb){16,16,32});
        ui_text(r, 28, 62, 1, (Rgb){255,220,64}, "RECOVER EDITOR DRAFT?");
        ui_text(r, 28, 87, 1, (Rgb){220,220,210}, "YOUR SAVED MAP IS UNCHANGED.");
        ui_fill(r, e->recovery_choice ? 200 : 24, 122, 156, 24, (Rgb){100,80,35});
        ui_text(r, 32, 130, 1, (Rgb){255,220,64}, "RESTORE DRAFT");
        ui_text(r, 208, 130, 1, (Rgb){255,220,64}, "DISCARD DRAFT");
        return;
    }
    const HudColors *c = &t->hud;
    int ts = tile_size(e);
    int cam_x, cam_y, k = tools[e->tool].kind, v = tools[e->tool].v, w = 1, h = 1, i, y, blink = ui_blink(800);
    char buf[64];
    SDL_Rect q;
    if (e->library || e->naming) {
        library_draw(r, st, e);
        return;
    }
    if (e->bot_open) {
        bot_draw(r, e);
        return;
    }
    if (e->bridge_report) { bridge_draw(r, c, e); return; }
    if (e->checking) { editor_check_draw(r, c, e); return; }
    if (e->details) { details_draw(r, c, e); return; }
    if (e->trig_open) { trig_draw(r, c, e); return; }
    if (e->overview) { editor_overview_draw(r, c, e); return; }
    ui_backdrop(r, 0, 0, 384, 216);
    ui_frame(r, VIEW.x - 2, VIEW.y - 2, VIEW.w + 4, VIEW.h + 4);
    canvas_camera(e, &cam_x, &cam_y);
    if (!e->zoom) {
        render_set_night(!e->show_time);
        render_view(r, t, st, e->g, &VIEW, 0, 256, -1);
        render_set_night(0);
    } else {
        render_set_night(!e->show_time);
        if (render_editor_zoom(r, t, st, e->g, &VIEW, ts))
            canvas_draw(r, st, e, cam_x, cam_y);
        render_set_night(0);
    }
    if (e->grid) {
        SDL_RenderSetClipRect(r, &VIEW);
        SDL_SetRenderDrawColor(r, 60, 60, 50, 255);
        for (int x = VIEW.x - cam_x % ts; x < VIEW.x + VIEW.w; x += ts)
            SDL_RenderDrawLine(r, x, VIEW.y, x, VIEW.y + VIEW.h);
        for (int grid_y = VIEW.y - cam_y % ts; grid_y < VIEW.y + VIEW.h; grid_y += ts)
            SDL_RenderDrawLine(r, VIEW.x, grid_y, VIEW.x + VIEW.w, grid_y);
        SDL_RenderSetClipRect(r, NULL);
    }
    if (e->show_weather && e->g->map.has_weather && editor_weather_allowed(e) &&
        weather_allowed((Biome)e->g->biome, e->g->map.weather)) {
        uint32_t now = SDL_GetTicks();
        render_weather(r, &VIEW, now / 20, weather_preview((Biome)e->g->biome, e->g->map.weather, now),
                       e->show_time ? e->g->map.time : TIME_DAY, 1);
    }
    canvas_camera(e, &cam_x, &cam_y);
    coverage_draw(r, e, cam_x, cam_y);
    diff_draw(r, e, cam_x, cam_y);
    reach_draw(r, e, cam_x, cam_y);
    zones_draw(r, e, cam_x, cam_y);
    editor_routes_draw(r, e, cam_x, cam_y);
    bot_heat_draw(r, e, cam_x, cam_y);
    {   /* conquest's points (A B C) and an arena's spawn points, on the map */
        const Map *mm2 = &e->g->map;
        int k2;
        for (k2 = 0; k2 < mm2->num_points; k2++) {
            int px = VIEW.x + mm2->point_tx[k2] * ts - cam_x, py = VIEW.y + mm2->point_ty[k2] * ts - cam_y;
            char lb[2] = { (char)('A' + k2), 0 };
            SDL_Rect pr = {px - CP_RADIUS * ts + ts / 2, py - CP_RADIUS * ts + ts / 2, CP_RADIUS * ts * 2,
                           CP_RADIUS * ts * 2};
            SDL_SetRenderDrawColor(r, 240, 230, 200, 200);
            SDL_RenderDrawRect(r, &pr);
            ui_text_shadow(r, px + 5, py + 4, 1, (Rgb){ 240, 230, 200 }, lb);
        }
        for (k2 = 0; k2 < mm2->num_spawns; k2++) {
            int px = VIEW.x + mm2->spawn_tx[k2] * ts - cam_x, py = VIEW.y + mm2->spawn_ty[k2] * ts - cam_y;
            int camp_side = (mm2->spawn_tx[k2] + mm2->spawn_ty[k2]) < e->g->map.w;   /* (team modes: the half it's in) */
            Rgb sc = render_side_rgb(camp_side ? TEAM_PLAYER : TEAM_ENEMY);
            char lb[4];
            snprintf(lb, sizeof lb, "%d", k2 + 1);
            ui_fill(r, px + 2, py + 2, ts - 4, ts - 4, sc);
            ui_text_shadow(r, px + 5, py + 4, 1, UI_WHITE, lb);
        }
    }

    if (!e->inspector) {
        if (k == K_TILE || k == K_SHORE || k == K_PATH)
            w = h = e->brush;
        if (k == K_SMOOTH || k == K_SCATTER)
            w = h = 2 * e->brush + 1;
        if (k == K_STRUCT) {
            w = struct_info[v].w;
            h = struct_info[v].h;
        }
        q.x = VIEW.x + (k == K_TILE || k == K_SHORE || k == K_PATH || k == K_SMOOTH || k == K_SCATTER ? e->cx - (w - 1) / 2 - ((w - 1) & 1) : e->cx) * ts - cam_x;
        q.y = VIEW.y + (k == K_TILE || k == K_SHORE || k == K_PATH || k == K_SMOOTH || k == K_SCATTER ? e->cy - (h - 1) / 2 - ((h - 1) & 1) : e->cy) * ts - cam_y;
        q.w = w * ts;
        q.h = h * ts;
        SDL_RenderSetClipRect(r, &VIEW);
        if (e->g->map.custom_bases && e->category == CAT_BASE) {
            int team;
            for (team = 0; team < 2; team++) {
                const Base *b = &e->g->bases[team];
                Rgb color = render_side_rgb(team);
                SDL_Rect zone = {VIEW.x + b->x0 * ts - cam_x, VIEW.y + b->y0 * ts - cam_y,
                                 (b->x1 - b->x0 + 1) * ts, (b->y1 - b->y0 + 1) * ts};
                SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
                SDL_RenderDrawRect(r, &zone);
            }
        }
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        {
            SDL_Rect o = {q.x - 1, q.y - 1, q.w + 2, q.h + 2};
            SDL_RenderDrawRect(r, &o);
        }
        SDL_SetRenderDrawColor(r, blink ? 255 : 255, blink ? 230 : 120, 40, 255);
        SDL_RenderDrawRect(r, &q);
        if (k == K_STRUCT) { /* whose it will be */
            int owner = map_editor_owner(&e->g->map, e->g->bases, v, e->cx, e->cy);
            Rgb color = owner < 0 ? (Rgb){255, 230, 40} : render_side_rgb(owner);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 90);
            SDL_RenderFillRect(r, &q);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        }
        if (e->paste && clip.w) {
            SDL_Rect area = {VIEW.x + e->cx * ts - cam_x, VIEW.y + e->cy * ts - cam_y, clip.w * ts,
                             clip.h * ts};
            for (int yy = 0; yy < clip.h; yy++)
                for (int xx = 0; xx < clip.w; xx++) {
                    SDL_Rect tile = {area.x + xx * ts, area.y + yy * ts, ts, ts};
                    int type = clip.terrain_only ?
                        map_clip_terrain_tile(&e->g->map, e->g->bases, &clip, xx, yy, e->cx + xx, e->cy + yy) :
                        clip.tiles[yy][xx];
                    if (type >= 0 && type < TILE_COUNT && SDL_HasIntersection(&tile, &VIEW))
                        render_editor_art(r, st, type, 0, &tile, 170);
                }
            if (clip.layers & MAP_LAYER_ZONES)
                for (int zone = 0; zone < clip.nzones; zone++) {
                    const MapZone *z = &clip.zones[zone];
                    SDL_Rect box = {area.x + z->x * ts, area.y + z->y * ts, z->w * ts, z->h * ts};
                    SDL_SetRenderDrawColor(r, 90, 215, 255, 255);
                    SDL_RenderDrawRect(r, &box);
                }
            for (int st_index = 0; st_index < clip.n; st_index++) {
                const MapClipStructure *b = &clip.st[st_index];
                SDL_Rect dst = {area.x + b->x * ts, area.y + b->y * ts, struct_info[b->type].w * ts,
                                struct_info[b->type].h * ts};
                if (SDL_HasIntersection(&dst, &VIEW))
                    render_editor_art(r, st, TILE_SAND, b->type, &dst, 185);
            }
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, e->paste_valid ? 50 : 235, e->paste_valid ? 200 : 65, 100, 80);
            SDL_RenderFillRect(r, &area);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(r, e->paste_valid ? 80 : 255, e->paste_valid ? 255 : 70, 100, 255);
            SDL_RenderDrawRect(r, &area);
            for (int n = 0; n < clip.n; n++) {
                const MapClipStructure *b = &clip.st[n];
                SDL_Rect box = {area.x + b->x * ts, area.y + b->y * ts, struct_info[b->type].w * ts,
                                struct_info[b->type].h * ts};
                SDL_RenderDrawRect(r, &box);
            }
        }
        if (e->selected && !e->mark) {
            MapSelection a = e->selection;
            SDL_Rect sel = {VIEW.x + a.x0 * ts - cam_x, VIEW.y + a.y0 * ts - cam_y, (a.x1 - a.x0 + 1) * ts,
                            (a.y1 - a.y0 + 1) * ts};
            SDL_SetRenderDrawColor(r, 100, 210, 255, 255);
            SDL_RenderDrawRect(r, &sel);
        }
        int scatter = editor_scatter_selected(e);
        int planned = scatter || e->shape_stage == ED_TERRAIN_DRAFT;
        if (e->shape_stage >= 2 || scatter) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            for (int yy = cam_y / ts; yy < e->g->map.h && yy * ts < cam_y + VIEW.h; yy++)
                for (int xx = cam_x / ts; xx < e->g->map.w && xx * ts < cam_x + VIEW.w; xx++) {
                    int preview = -1;
                    if (planned) preview = terrain_plan.tiles[yy][xx] - 1;
                    else if (map_shape_has(&shape_mask, xx, yy)) preview = e->shape_tile;
                    if (preview < 0) continue;
                    SDL_Rect tile = {VIEW.x + xx * ts - cam_x, VIEW.y + yy * ts - cam_y, ts, ts};
                    render_editor_art(r, st, preview, 0, &tile, 170);
                    int valid = scatter || e->shape_valid;
                    SDL_SetRenderDrawColor(r, valid ? 90 : 255, valid ? 230 : 70, 100, 100);
                    SDL_RenderFillRect(r, &tile);
                    int group = river_crossings.group[yy][xx];
                    int blocked = group && (river_warning.responsible_gaps & (UINT64_C(1) << (group - 1)));
                    if (e->shape_stage == ED_TERRAIN_DRAFT && k == K_RIVER && group &&
                        (blocked || group == e->river_crossing + 1)) {
                        SDL_SetRenderDrawColor(r, 255, blocked ? 70 : 215, 70, 255);
                        SDL_RenderDrawRect(r, &tile);
                    }
                }
            if (e->shape_stage == ED_TERRAIN_DRAFT && k == K_RIVER && e->river_check_state != RIVER_CHECK_IDLE) {
                char warning[96];
                if (e->river_check_state != RIVER_CHECK_DONE) snprintf(warning, sizeof warning, "CHECKING CROSSING ROUTES...");
                else if (river_warning.unavailable) snprintf(warning, sizeof warning, "ROUTE CHECK UNAVAILABLE");
                else if (river_warning.lost)
                    snprintf(warning, sizeof warning, "LOST %d ROUTES - T%d START %d TO %s", river_warning.lost,
                             river_warning.first_team + 1, river_warning.first_lost.source, river_warning.first_lost.kind);
                else snprintf(warning, sizeof warning, "NO ROUTES LOST");
                ui_box(r, VIEW.x + 3, VIEW.y + VIEW.h - 18, VIEW.w - 6, 14);
                ui_text(r, VIEW.x + 7, VIEW.y + VIEW.h - 14, 1, UI_WHITE, warning);
            }
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
            if (e->shape_stage == ED_TERRAIN_DRAFT)
                for (int point = 0; point < e->waypoint_count; point++) {
                    int point_x = point == e->waypoint_move ? e->cx : e->waypoints[point].x;
                    int point_y = point == e->waypoint_move ? e->cy : e->waypoints[point].y;
                    ui_fill(r, VIEW.x + point_x * ts + ts / 2 - cam_x - 2,
                            VIEW.y + point_y * ts + ts / 2 - cam_y - 2, 4, 4, UI_WHITE);
                }
        }
        if (e->mark) {
            int x0 = e->cx < e->mark_x ? e->cx : e->mark_x, y0 = e->cy < e->mark_y ? e->cy : e->mark_y;
            SDL_Rect area = {VIEW.x + x0 * ts - cam_x, VIEW.y + y0 * ts - cam_y,
                             (abs(e->cx - e->mark_x) + 1) * ts, (abs(e->cy - e->mark_y) + 1) * ts};
            SDL_SetRenderDrawColor(r, 100, 220, 255, 255);
            SDL_RenderDrawRect(r, &area);
        }
        SDL_RenderSetClipRect(r, NULL);
    } else
        inspector_draw(r, e, cam_x, cam_y);
    layer_refs_draw(r, e);
    if (e->msg_t) {
        const char *message = e->msg;
        for (int row = 0; *message; row++) {
            char line[36];
            size_t length = strlen(message);
            if (length > 35) {
                length = 35;
                while (length > 0 && message[length] != ' ')
                    length--;
                if (!length)
                    length = 35;
            }
            memcpy(line, message, length);
            line[length] = 0;
            ui_text_shadow(r, VIEW.x + (VIEW.w - ui_text_width(line, 1)) / 2, VIEW.y + 6 + row * 10, 1,
                           UI_WHITE, line);
            message += length;
            while (*message == ' ')
                message++;
        }
    }

    if (bot_test && !bot_done)
        ui_text_shadow(r, 10, 159, 1, UI_WHITE, "BOT TEST RUNNING - OPEN BOT MENU");
    if (e->heatmap) {
        static const char *names[] = {"OFF", "DEATHS", "EARLY DEATHS", "STATIONARY EPISODES"};
        snprintf(buf, sizeof buf, "HEAT %c: %s", e->heat_baseline ? 'A' : 'B', names[e->heatmap]);
        ui_text_shadow(r, 10, 182, 1, UI_WHITE, e->heat_stale ? "HEAT HIDDEN - MAP SNAPSHOT CHANGED" : buf);
    } else if (e->validation_pending)
        ui_text_shadow(r, 10, 182, 1, UI_WHITE, "CHECKING ALL SPAWN ROUTES...");
    if (e->paste)
        ui_text_shadow(r, 10, 171, 1, UI_WHITE, "FIRE:PASTE MINE:CANCEL START:TOOLS");
    /* the panel */
    ui_panel(r, 289, 3, 88, 193);
    if (e->inspector)
        inspector_panel(r, e);
    else {
        ui_box(r, 294, 10, 78, 12);
        ui_text_bold(r, 294 + (78 - ui_text_width("EDITOR", 1)) / 2, 12, 1, c->label, "EDITOR");
        snprintf(buf, sizeof buf, "%.10s", e->name);
        ui_text(r, 294 + (78 - ui_text_width(buf, 1)) / 2, 26, 1, e->dirty ? UI_WHITE : UI_GREY, buf);
        ui_box(r, 294, 32, 78, 12);
        ui_text(r, 297, 35, 1, c->value, "<");
        ui_text(r, 366, 35, 1, c->value, ">");
        ui_text(r, 333 - ui_text_width(categories[e->category].name, 1) / 2, 35, 1, UI_WHITE,
                categories[e->category].name);
        {
            uint8_t list[sizeof base];
            int n = category_tools(e, list);
            ui_box(r, 294, 45, 78, 94);
            if (e->first_tool)
                ui_text(r, 364, 44, 1, c->value, "^");
            for (i = e->first_tool, y = TOOL_TOP + 2; i < n && i < e->first_tool + TOOLS_VISIBLE;
                 i++, y += TOOL_ROW) {
                int ti = list[i];
                if (ti == e->tool)
                    ui_fill(r, 296, y - 1, 74, 17, (Rgb){60, 50, 30});
                SDL_Rect icon = {297, y, 16, 16};
                int type = tools[ti].v;
                render_editor_art(r, st, tools[ti].kind == K_TILE ? type : tools[ti].kind == K_SHORE ? TILE_SHALLOW :
                                  tools[ti].kind == K_RIVER ? TILE_WATER : tools[ti].kind == K_BRIDGE_TEMPLATE ? TILE_BRIDGE :
                                  tools[ti].kind == K_SCATTER ? scatter_tiles[e->scatter_tile] : tools[ti].kind == K_PATH ? TILE_ROAD : tools[ti].kind == K_SMOOTH ? TILE_TREE : TILE_SAND,
                                  tools[ti].kind == K_STRUCT ? type : 0, &icon, 255);
                snprintf(buf, sizeof buf, "%.7s", ti == TOOL_SHALLOW && e->g->biome == BIOME_VOLCANIC ? "CRUST" : tools[ti].name);
                ui_text(r, 315, y + 4, 1, ti == e->tool ? c->value : UI_WHITE, buf);
            }
            if (i < n)
                ui_text(r, 335, 140, 1, c->value, "MORE v");
        }
        if (k == K_TILE) {
            snprintf(buf, sizeof buf, "BRUSH %d", e->brush);
            ui_text(r, 296, 140, 1, c->value, buf);
        } else if (k == K_SHORE) {
            snprintf(buf, sizeof buf, "B%d SHORE %d", e->brush, editor_shore_width(e->brush));
            ui_text(r, 296, 140, 1, c->value, buf);
        } else if (k == K_BRIDGE_TEMPLATE) {
            snprintf(buf, sizeof buf, "%dW %s", e->brush > 1 ? 2 : 1, e->bridge_wreck ? "WRECK" : "DECK");
            ui_text(r, 296, 140, 1, c->value, buf);
        } else if (k == K_SCATTER) {
            snprintf(buf, sizeof buf, "%s %d", scatter_names[e->scatter_tile], e->brush);
            ui_text(r, 296, 140, 1, c->value, buf);
        } else if (k == K_RIVER) {
            snprintf(buf, sizeof buf, "RIVER %d", e->brush);
            ui_text(r, 296, 140, 1, c->value, buf);
        } else if (k == K_PATH || k == K_SMOOTH) {
            snprintf(buf, sizeof buf, k == K_PATH ? "PATH %d WIDE" : "SMOOTH %d", e->brush);
            ui_text(r, 296, 140, 1, c->value, buf);
        }
    }
    if (!e->inspector && !e->overview && editor_scatter_selected(e)) {
        char help[64];
        snprintf(help, sizeof help, "M: %s   B: %d%%   T: SPACING %d", scatter_names[e->scatter_tile],
                 e->scatter_density, e->scatter_spacing);
        ui_box(r, 8, 181, 275, 14);
        ui_text(r, 13, 185, 1, UI_WHITE, help);
    }
    if (e->inspector) {
        ui_box(r, 8, BAR_Y, 369, 14);
        ui_text(r, 19, BAR_Y + 4, 1, UI_WHITE, "INSPECT OBJECTS   FIRE:SELECT   MINE:DONE");
    } else if (e->shape_stage == ED_TERRAIN_DRAFT) {
        const char *help = k == K_PATH ? "CLICK/FIRE: ADD  M: MOVE  ENTER/START: LAY" :
                           k == K_BRIDGE_TEMPLATE ?
                           (e->bridge_approaches ? "B/X: DECK TYPE  T/Y: APPROACHES ON" : "B/X: DECK TYPE  T/Y: APPROACHES OFF") :
                           (e->river_banks ? "ENTER/START: LAY   M: MOVE   B/X: BANKS ON" :
                                             "ENTER/START: LAY   M: MOVE   B/X: BANKS OFF");
        ui_box(r, 8, BAR_Y, 369, 14);
        if (k == K_RIVER) {
            if (river_crossings.count)
                snprintf(buf, sizeof buf, "C: %d/%d %s  %sP: DEFAULT %s  ENTER: APPLY",
                         e->river_crossing + 1, river_crossings.count,
                         river_crossing_names[river_crossings.sites[e->river_crossing].kind],
                         river_crossings.available ? "T: CHANGE  " : "",
                         river_crossing_names[river_crossings.available ? e->river_preset : RIVER_GAP]);
            else
                snprintf(buf, sizeof buf, "P: DEFAULT %s  B: BANKS %s  ENTER: APPLY",
                         river_crossing_names[e->river_preset], e->river_banks ? "ON" : "OFF");
            help = buf;
        }
        ui_text(r, 13, BAR_Y + 4, 1, UI_WHITE, help);
    } else {
        {
            int allow_weather = editor_weather_allowed(e);
            const char *const labels[] = {"MAP", "SET AREA", e->show_time ? "TIME ON" : "TIME OFF",
                                          !allow_weather    ? "WEATHER"
                                          : e->show_weather ? "WEATHER ON"
                                                            : "WEATHER OFF",
                                          "DETAILS"};
            for (i = 0; i < BAR_COUNT; i++) {
                ui_box(r, bar[i].x, bar[i].y, bar[i].w, bar[i].h);
                ui_text(r, bar[i].x + (bar[i].w - ui_text_width(labels[i], 1)) / 2, bar[i].y + 4, 1,
                        (i == BAR_AREA && !e->g->map.custom_bases) || (i == BAR_WEATHER && !allow_weather)
                            ? UI_GREY
                            : c->value,
                        labels[i]);
            }
        }
    }
    {
        SDL_Rect mini = {314, 155, 40, 40};
        render_map_preview(r, e->g, &mini, e->frame);
        int ww = e->g->map.w * ts, hh = e->g->map.h * ts;
        SDL_Rect window = {mini.x + cam_x * mini.w / ww, mini.y + cam_y * mini.h / hh,
                           (VIEW.w * mini.w + ww - 1) / ww, (VIEW.h * mini.h + hh - 1) / hh};
        SDL_SetRenderDrawColor(r, 255, 240, 80, 255);
        SDL_RenderDrawRect(r, &window);
        snprintf(buf, sizeof buf, "%d%% %s", ts * 100 / 16, e->grid ? "GRID" : "");
        ui_text(r, 296, 148, 1, c->value, buf);
    }
    if (e->help) {                                       /* F1: every key, over the map */
        static const char *keys[] = {
            "ARROWS/MOUSE      MOVE CURSOR",
            "FIRE/LEFT PAINT   RIGHT CLICK ERASE",
            "Q/E TOOL         TAB CATEGORY",
            "SET AREA         MOVE/RESIZE TEAM AREAS",
            "1 TO 5           BRUSH WIDTH",
            "CTRL 1/2/3       LINE / RECT / CIRCLE",
            "I PICK  F3 INSPECT  +/- ZOOM H GRID",
            "CTRL X/M/D       CUT / MOVE / DUPLICATE",
            "F                FILL CONNECTED TERRAIN",
            "U/R OR CTRL Z/Y  UNDO / REDO",
            "M ... M          COPY/SELECT CORNERS",
            "V                PREVIEW PASTE",
            "G/C              RANDOM / CLEAR MAP",
            "B/T              WORLD / TIME",
            "K/X              WEATHER / EXTRAS",
            "P                ADD/REMOVE CAPTURE POINT",
            "O/N              ARENA SPAWN / TOGGLE ARENA",
            "L                SUPPORTED MODES",
            "F2/F9/F10        SAVE / TEST / TEST HERE",
            "F8 / SHIFT F8    PUBLISH REVISION / NEW MAP",
            "F7               CHECK ROUTES",
            "F6               OVERVIEW / JUMP",
            "ESC MENU         F1 CLOSE HELP",
        };
        int kk, n = (int)(sizeof keys / sizeof keys[0]);   /* (the whole width: the lines are long) */
        ui_fill(r, 6, 6, 372, 10 + n * 9, (Rgb){ 14, 14, 10 });   /* (9 apart: they all fit) */
        ui_frame(r, 6, 6, 372, 10 + n * 9);
        for (kk = 0; kk < n; kk++) ui_text(r, 14, 11 + kk * 9, 1, kk == n - 1 ? UI_GREY : UI_WHITE, keys[kk]);
    }
    if (e->menu) editor_menu_draw(r, c, e);
}

int editor_update(Editor *e, InputBits nav, int key, int mx, int my, int buttons, int wheel) {
    int held = (nav & (IN_FIRE | IN_MINE)) || (buttons & SDL_BUTTON(SDL_BUTTON_LEFT));
    unsigned before = history.current, generation = history_generation;
    if (history.active && !held)
        map_history_commit(&history, e->g, e->name, e->modes);
    int result = editor_update_impl(e, nav, key, mx, my, buttons, wheel);
    if (!held) {
        int changed = map_history_commit(&history, e->g, e->name, e->modes);
        if (changed < 0)
            say(e, "EDIT KEPT; UNDO MEMORY LIMIT REACHED");
    }
    if (history_generation == generation && history.current != before) {
        map_reach_cancel(reach_job);
        reach_job = NULL;
        e->reach_overlay = 0;
        e->dirty = map_history_dirty(&history);
        map_check_cancel(check_job);
        check_job =
            map_check_begin(e->g, &e->check, e->g->map.num_points ? MAP_MODE_CONQUEST : MAP_MODE_CLASSIC);
        e->validation_pending = check_job != NULL;
        e->check_overlay = 0;
    }
    if (reach_job && map_reach_step(reach_job, 4096)) {
        map_reach_cancel(reach_job);
        reach_job = NULL;
    }
    if (bridge_job && map_bridge_check_step(bridge_job, 4096)) {
        map_bridge_check_cancel(bridge_job);
        bridge_job = NULL;
        e->bridge_pending = 0;
    }
    if (check_job && map_check_step(check_job, 1024)) {
        map_check_cancel(check_job);
        check_job = NULL;
        e->validation_pending = 0;
        e->check_overlay = 1;
    }
    if (e->paste && (e->paste_x != e->cx || e->paste_y != e->cy)) {
        char error[64];
        e->paste_valid = !paste_transaction(e, 0, error);
        e->paste_x = e->cx;
        e->paste_y = e->cy;
        say(e, e->paste_valid ? "READY TO PASTE" : error);
    }
    if (e->shape_stage == ED_TERRAIN_DRAFT &&
        (e->preview_x != e->cx || e->preview_y != e->cy || e->preview_width != e->brush ||
         e->shape_valid < 0 || history.current != before)) {
        char error[64];
        e->preview_x = e->cx;
        e->preview_y = e->cy;
        e->preview_width = e->brush;
        e->shape_valid = terrain_preview(e, error) > 0;
        if (tools[e->tool].kind == K_RIVER)
            river_check_reset(e, e->shape_valid && river_gaps());
        if (!e->shape_valid && tools[e->tool].kind == K_BRIDGE_TEMPLATE && error[0]) say(e, error);
    }
    river_check_update(e, e->shape_stage == ED_TERRAIN_DRAFT && tools[e->tool].kind == K_RIVER);
    if (editor_scatter_selected(e)) scatter_preview(e);
    if (e->shape_stage == 3 &&
        (e->shape.x1 != e->cx || e->shape.y1 != e->cy || e->shape_valid < 0 || history.current != before)) {
        char error[64];                                  /* Fill Area: the region under the cursor, live */
        e->shape.x1 = e->cx;
        e->shape.y1 = e->cy;
        e->shape_valid = !map_fill_mask(&e->g->map, e->g->bases, e->cx, e->cy, e->shape_tile, e->symmetry,
                                        &shape_mask, error) &&
                         !map_shape_paint(&e->g->map, e->g->bases, &shape_mask, e->shape_tile, e->g->biome, 0, error);
        if (!e->shape_valid && error[0]) say(e, error);
    }
    if (e->shape_stage == 2 &&
        (e->shape.x1 != e->cx || e->shape.y1 != e->cy || e->shape_valid < 0 || history.current != before)) {
        char error[64];
        e->shape.x1 = e->cx;
        e->shape.y1 = e->cy;
        e->shape_valid = !map_shape_mask(&e->g->map, &e->shape, &shape_mask, error);
        if (e->shape_valid)
            e->shape_valid =
                !map_shape_paint(&e->g->map, e->g->bases, &shape_mask, e->shape_tile, e->g->biome, 0, error);
    }
    if (e->diff && (history.current != before || history_generation != generation))
        map_diff(&diff_base, &e->g->map, diff_mask, &diff_info);   /* (live: the changes as you make them) */
    if (e->coverage && (e->coverage_stale || history.current != before || history_generation != generation)) {
        int team = e->coverage == 1 ? TEAM_PLAYER : TEAM_ENEMY;   /* whose tanks are under fire */
        char line[64];
        int toggled = e->coverage_stale;
        e->coverage_stale = 0;
        map_coverage(&e->g->map, team, &coverage_map);
        snprintf(line, sizeof line, "%d GUNS REACH %s TANKS - RED: ON A FIRING LANE", coverage_map.turrets,
                 team == TEAM_PLAYER ? "CAMP" : "FORTRESS");
        if (toggled) say(e, line);
    }
    if (e->heatmap && (history.current != before || e->heat_refresh)) {
        e->heat_refresh = 0;
        MapPlaytest *heat = e->heat_baseline ? bot_baseline : bot_test;
        const char *snapshot = map_text(e, text_buf, sizeof text_buf) ? text_buf : NULL;
        e->heat_stale = !map_playtest_matches(heat, snapshot);
    }
    if (bot_test && !bot_done) {
        Uint32 began = SDL_GetTicks();
        for (int work = 0; work < 64 && SDL_GetTicks() - began < 4; work++)
            if (editor_playtest_step(e, 1)) break;
    }
    if (result == ED_QUIT)
        bot_clear();
    return result;
}

int editor_playtest_step(Editor *e, unsigned ticks)
{
    MapPlaytestStats stats;
    if (!bot_test || bot_done) return 1;
    if (!map_playtest_step(bot_test, ticks)) return 0;
    bot_done = 1;
    map_playtest_stats(bot_test, &stats);
    say(e, stats.failed ? stats.error : "BOT TEST COMPLETE - EXPORT THE REPORT");
    return 1;
}

static void bot_start(Editor *e, unsigned pairs) {
    const char *snapshot = editor_test_map(e);
    if (!snapshot)
        return;
    bot_clear_current();
    bot_saved_snapshot = !e->dirty && e->user && e->path[0];
    bot_snapshot = malloc(strlen(snapshot) + 1);
    if (!bot_snapshot) {
        say(e, "NOT ENOUGH MEMORY FOR BOT TEST");
        return;
    }
    strcpy(bot_snapshot, snapshot);
    bot_test = map_playtest_begin(bot_snapshot, pairs, 90);
    e->heat_refresh = 1;
    if (!bot_test) {
        free(bot_snapshot);
        bot_snapshot = NULL;
        say(e, "BOT TEST COULD NOT START - CHECK THE MAP");
    } else
        say(e, "TESTING A SNAPSHOT - YOU CAN KEEP EDITING");
}
static void bot_export(Editor *e) {
    if (!bot_test) {
        say(e, "RUN A BOT TEST FIRST");
        return;
    }
    MapPlaytestStats stats;
    map_playtest_stats(bot_test, &stats);
    char dir[1200], stem[1240], path[1280];
    snprintf(dir, sizeof dir, "%splaytests", maps_user_dir());
#ifdef _WIN32
    _mkdir(dir);
#else
    mkdir(dir, 0700);
#endif
    if (!bot_report[0]) {
        snprintf(stem, sizeof stem, "%s/test-%llu", dir, (unsigned long long)SDL_GetPerformanceCounter());
        snprintf(bot_report, sizeof bot_report, "%.1228s.html", stem);
        snprintf(path, sizeof path, "%.1230s.ofpmap", stem);
        FILE *f = fopen(path, "wb");
        if (!f || fputs(bot_snapshot, f) == EOF) {
            if (f)
                fclose(f);
            bot_report[0] = 0;
            say(e, "COULD NOT EXPORT THE MAP SNAPSHOT");
            return;
        }
        if (fclose(f)) {
            bot_report[0] = 0;
            return;
        }
        snprintf(path, sizeof path, "%.1230s.json", stem);
        f = fopen(path, "wb");
        if (!f) {
            bot_report[0] = 0;
            return;
        }
        int failed = map_playtest_json(bot_test, f);
        if (fclose(f))
            failed = 1;
        if (failed) {
            bot_report[0] = 0;
            say(e, "COULD NOT WRITE THE BOT REPORT");
            return;
        }
        f = fopen(bot_report, "wb");
        if (!f) {
            bot_report[0] = 0;
            return;
        }
        failed = map_playtest_html(bot_test, f);
        if (fclose(f))
            failed = 1;
        if (failed) {
            bot_report[0] = 0;
            say(e, "COULD NOT WRITE THE BOT REPORT");
            return;
        }
    }
    char url[3800];
    size_t n = 0;
    const char *prefix = bot_report[0] == '/' ? "file://" : "file:///";
    strcpy(url, prefix);
    n = strlen(url);
    for (const unsigned char *c = (const unsigned char *)bot_report; *c && n + 4 < sizeof url; c++) {
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
            strchr("/-_.:", *c))
            url[n++] = *c;
        else if (*c == '\\')
            url[n++] = '/';
        else {
            snprintf(url + n, 4, "%%%02X", *c);
            n += 3;
        }
    }
    url[n] = 0;
    say(e, SDL_OpenURL(url) ? "REPORT SAVED IN MAPS / PLAYTESTS" : "OPENED THE SNAPSHOT FAIRNESS REPORT");
}

static void bot_keep(Editor *e) {
    MapPlaytestStats stats;
    map_playtest_stats(bot_test, &stats);
    if (!bot_saved_snapshot || !stats.done || stats.cancelled || stats.failed ||
        stats.completed != stats.total) {
        say(e, "KEEP A COMPLETED TEST OF A SAVED MAP");
        return;
    }
    map_playtest_free(bot_baseline);
    bot_baseline = bot_test;
    bot_test = NULL;
    free(bot_snapshot);
    bot_snapshot = NULL;
    bot_report[0] = 0;
    bot_done = 0;
    e->heat_baseline = 1;
    e->heat_refresh = 1;
    say(e, "BASELINE A KEPT - EDIT, SAVE AND TEST B");
}
static void bot_input(Editor *e, InputBits pressed, int key, int mx, int my, int click) {
    if (key == SDLK_ESCAPE || key == ED_KEY_MENU || (pressed & IN_MINE)) {
        if (e->bot_page) {
            e->bot_page = 0;
            e->bot_row = 0;
        } else {
            e->bot_open = 0;
            e->wait_fire = 1;
        }
        return;
    }
    int rows = e->bot_page ? 5 : 6;
    int top = 110, step = 13;
    if (pressed & IN_UP)
        e->bot_row = (e->bot_row + rows - 1) % rows;
    if (pressed & IN_DOWN)
        e->bot_row = (e->bot_row + 1) % rows;
    int hit = click && mx >= 28 && mx < 356 && my >= top && my < top + rows * step;
    if (hit)
        e->bot_row = (my - top) / step;
    if (!((pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER || hit))
        return;
    if (e->bot_page) {
        switch (e->bot_row) {
        case 0:
            e->heatmap = (e->heatmap + 1) % MAP_HEAT_COUNT;
            e->heat_refresh = 1;
            break;
        case 1:
            e->heat_baseline ^= 1;
            e->heat_refresh = 1;
            break;
        case 2:
            bot_keep(e);
            break;
        case 3:
            bot_compare_export(e);
            break;
        default:
            e->bot_page = 0;
            e->bot_row = 0;
            break;
        }
        return;
    }
    if (e->bot_row < 2) {
        if (bot_test && !bot_done)
            say(e, "CANCEL THE CURRENT RUN BEFORE STARTING ANOTHER");
        else
            bot_start(e, e->bot_row ? 20 : 10);
    } else if (e->bot_row == 2) {
        if (bot_test && !bot_done)
            say(e, "FINISH OR CANCEL THE RUN BEFORE EXPORT");
        else
            bot_export(e);
    } else if (e->bot_row == 3) {
        map_playtest_cancel(bot_test);
        bot_done = 1;
        say(e, "BOT TEST CANCELLED - PARTIAL REPORT AVAILABLE");
    } else if (e->bot_row == 4) {
        e->bot_page = 1;
        e->bot_row = 0;
    } else {
        e->bot_open = 0;
        e->wait_fire = 1;
    }
}
static void bot_draw(SDL_Renderer *r, const Editor *e) {
    ui_panel(r, 16, 14, 352, 190);
    MapPlaytestStats a, b;
    map_playtest_stats(bot_baseline, &a);
    map_playtest_stats(bot_test, &b);
    char line[80];
    ui_text(r, 28, 24, 1, UI_WHITE, e->bot_page ? "MAP HEATMAPS AND A / B COMPARISON" : "MAP BOT PLAYTEST");
    if (e->bot_page) {
        snprintf(line, sizeof line, "A WINS %u / %u  DRAWS %u", a.wins[0], a.wins[1], a.draws);
        ui_text(r, 28, 42, 1, UI_WHITE, line);
        snprintf(line, sizeof line, "B WINS %u / %u  DRAWS %u", b.wins[0], b.wins[1], b.draws);
        ui_text(r, 28, 56, 1, UI_WHITE, line);
        snprintf(line, sizeof line, "EARLY A %u/%u  B %u/%u", a.early[0], a.early[1], b.early[0], b.early[1]);
        ui_text(r, 28, 70, 1, UI_GREY, line);
        ui_text(r, 28, 84, 1, UI_GREY,
                map_playtest_comparable(bot_baseline, bot_test) ? "SAME SEEDS, MODE, ROSTERS AND DURATION"
                                                                : "KEEP A; SAVE EDITS; RUN MATCHING B");
        ui_text(r, 28, 98, 1, UI_GREY, "OLDER SNAPSHOTS HIDE AFTER MAP EDITS");
    } else {
        snprintf(line, sizeof line, "%u / %u MATCHES - PAIRED ROSTERS", b.completed, b.total);
        ui_text(r, 28, 42, 1, UI_WHITE, line);
        snprintf(line, sizeof line, "WINS %u / %u  DRAWS %u", b.wins[0], b.wins[1], b.draws);
        ui_text(r, 28, 56, 1, UI_WHITE, line);
        snprintf(line, sizeof line, "EARLY %u/%u  CAPS %u/%u  STILL %u/%u", b.early[0], b.early[1], b.captures[0],
                 b.captures[1], b.stationary[0], b.stationary[1]);
        ui_text(r, 28, 70, 1, UI_GREY, line);
        if (bot_test) {                                  /* the verdict, and the validation's routes */
            char verdict[48], routes[48];
            map_balance_lines(&b, e->validation_pending ? NULL : &e->check, verdict, routes);
            ui_text(r, 28, 84, 1, UI_WHITE, verdict);
            ui_text(r, 28, 98, 1, UI_GREY, routes[0] ? routes : "ROUTES: VALIDATING THE MAP");
            if (!e->validation_pending) {                /* guns and water on each side's way */
                MapRouteExposure ex[2];
                char fire[48], water[48];
                if (map_route_exposure(&e->g->map, &e->check, ex)) {
                    map_exposure_lines(ex, fire, water);
                    ui_text(r, 28, 112, 1, UI_GREY, fire);
                    ui_text(r, 28, 126, 1, UI_GREY, water);
                }
            }
        } else
            ui_text(r, 28, 84, 1, UI_GREY, "NO RUN YET - USES A MAP SNAPSHOT");
    }
    const char *main[] = {"START 20 SHORT MATCHES",        "START 40 SHORT MATCHES",
                          "EXPORT / OPEN FAIRNESS REPORT", "CANCEL CURRENT RUN",
                          "HEATMAPS / COMPARE  >",         "BACK TO EDITOR - KEEP TEST RUNNING"};
    const char *analysis[] = {"HEATMAP", "HEAT SOURCE", "KEEP COMPLETED RUN AS BASELINE A",
                              "EXPORT A / B COMPARISON", "BACK"};
    const char *heat[] = {"OFF", "DEATHS", "EARLY DEATHS", "STATIONARY"};
    for (int i = 0; i < (e->bot_page ? 5 : 6); i++) {
        Rgb c = ui_focus(r, 25, 110 + i * 13, 334, 12, e->bot_row == i, 1);
        ui_text(r, 29, 112 + i * 13, 1, c, e->bot_page ? analysis[i] : main[i]);
        if (e->bot_page && i < 2) {
            const char *v = i ? (e->heat_baseline ? "BASELINE A" : "CURRENT B") : heat[e->heatmap];
            ui_text(r, 351 - ui_text_width(v, 1), 112 + i * 13, 1, c, v);
        }
    }
    if (b.failed || e->msg_t) {
        snprintf(line, sizeof line, "%.41s", b.failed ? b.error : e->msg);
        ui_text(r, 28, 191, 1, UI_GREY, line);
    }
}
static void bot_heat_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y) {
    int ts = tile_size(e);
    MapPlaytest *test = e->heat_baseline ? bot_baseline : bot_test;
    if (!e->heatmap || e->heat_stale || !test)
        return;
    SDL_RenderSetClipRect(r, &VIEW);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (int y = cam_y / ts; y < e->g->map.h && y * ts < cam_y + VIEW.h; y++)
        for (int x = cam_x / ts; x < e->g->map.w && x * ts < cam_x + VIEW.w; x++) {
            unsigned n = map_playtest_heat(test, e->heatmap, x, y);
            if (n) {
                int px = VIEW.x + x * ts - cam_x, py = VIEW.y + y * ts - cam_y;
                SDL_SetRenderDrawColor(r, e->heatmap == MAP_HEAT_STATIONARY ? 195 : 255,
                                       e->heatmap == MAP_HEAT_EARLY ? 140 : 65,
                                       e->heatmap == MAP_HEAT_STATIONARY ? 255 : 50,
                                       (Uint8)(n > 5   ? 210
                                               : n > 1 ? 165
                                                       : 110));
                SDL_Rect tile = {px, py, ts, ts};
                SDL_RenderFillRect(r, &tile);
                if (n > 1) {
                    char count[12];
                    if (n > 99)
                        strcpy(count, "++");
                    else
                        snprintf(count, sizeof count, "%u", n);
                    ui_text(r, px, py + 4, 1, UI_WHITE, count);
                }
            }
        }
    SDL_RenderSetClipRect(r, NULL);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}
static void bot_compare_export(Editor *e) {
    if (!bot_saved_snapshot || !map_playtest_comparable(bot_baseline, bot_test)) {
        say(e, "TEST TWO SAVED MAPS WITH MATCHING SETTINGS");
        return;
    }
    char dir[1200], path[1300];
    snprintf(dir, sizeof dir, "%splaytests", maps_user_dir());
#ifdef _WIN32
    _mkdir(dir);
#else
    mkdir(dir, 0700);
#endif
    snprintf(path, sizeof path, "%s/compare-%llu.html", dir, (unsigned long long)SDL_GetPerformanceCounter());
    FILE *f = fopen(path, "wb");
    if (!f) {
        say(e, "COULD NOT SAVE COMPARISON");
        return;
    }
    int failed = map_playtest_compare_html(bot_baseline, bot_test, f);
    if (fclose(f))
        failed = 1;
    if (failed) {
        remove(path);
        say(e, "COULD NOT SAVE COMPARISON");
        return;
    }
    say(e, "A / B REPORT SAVED IN MAPS / PLAYTESTS");
}

static void library_refresh(Editor *e) {
    e->library_count = e->library == 3 ? editor_recent_read(maps_editor_dir(), recent_paths)
                                       : editor_library_list(maps_editor_dir(), e->library, library_entries);
    if (e->library_row >= e->library_count)
        e->library_row = e->library_count ? e->library_count - 1 : 0;
    library_preview_valid = 0;
    memset(&library_clip, 0, sizeof library_clip);
    if (e->library_row >= e->library_count)
        return;
    char error[64], *text = NULL;
    if (e->library == EDITOR_PREFAB) {
        library_preview_valid = !editor_library_read(maps_editor_dir(), &library_entries[e->library_row],
                                                     &library_clip, NULL, 0, error);
        return;
    }
    if (e->library == 3)
        text = maps_read(recent_paths[e->library_row]);
    else {
        text = malloc(MAPFILE_MAX);
        if (text && editor_library_read(maps_editor_dir(), &library_entries[e->library_row], NULL, text,
                                        MAPFILE_MAX, error)) {
            free(text);
            text = NULL;
        }
    }
    if (!library_preview)
        library_preview = calloc(1, sizeof *library_preview);
    if (text && library_preview) {
        Biome biome = BIOME_CLASSIC;
        map_set_next_size(SIZE_LARGE);
        library_preview_valid = !mapfile_load_draft(&library_preview->map, library_preview->bases, &biome,
                                                    NULL, 0, text, e->seed);
        library_preview->biome = (uint8_t)biome;
    }
    free(text);
}
static void diff_refresh(Editor *e)
{
    char line[64];
    map_diff(&diff_base, &e->g->map, diff_mask, &diff_info);
    snprintf(line, sizeof line, "%d TILES, +%d -%d BUILDINGS%s", diff_info.tiles, diff_info.added, diff_info.removed,
             diff_info.zones || diff_info.triggers ? ", TRIGGERS" : "");
    say(e, line);
}

static void diff_begin(Editor *e)                        /* the chosen named version: what's changed since */
{
    if (e->library != EDITOR_VERSION || !library_preview_valid || e->library_row >= e->library_count) {
        say(e, "CHOOSE A NAMED VERSION TO COMPARE");
        return;
    }
    diff_base = library_preview->map;
    snprintf(diff_name, sizeof diff_name, "%.40s", library_entries[e->library_row].name);
    e->library = 0;
    e->diff = 1;
    e->wait_fire = 1;
    diff_refresh(e);
}

static void library_open(Editor *e, int kind) {
    e->menu = 0;
    e->library = kind;
    e->library_row = 0;
    e->library_confirm = 0;
    e->wait_fire = 1;
    library_refresh(e);
}
static void name_begin(Editor *e, int action) {
    if (action == 1) {
        if (e->layer_locks != MAP_LAYER_ZONES) {
            say(e, "RESET SELECTION LAYERS TO SAVE A PREFAB");
            return;
        }
        if (e->selected) {
            char error[64];
            MapSelection a = e->selection;
            if (map_clip_copy(&clip, &e->g->map, a.x0, a.y0, a.x1, a.y1, error)) {
                say(e, error);
                return;
            }
        }
        if (!clip.w || clip.terrain_only || clip.layers) {
            say(e, "SELECT AND COPY A FULL PREFAB FIRST");
            return;
        }
    }
    e->menu = 0;
    e->naming = action;
    e->library_confirm = 0;
    e->wait_fire = 1;
    snprintf(e->library_name, sizeof e->library_name, action == 1 ? "Prefab %d" : "Version %d",
             e->library_count + 1);
    if (action == 3)
        snprintf(e->library_name, sizeof e->library_name, "%.35s copy", e->name);
    SDL_StartTextInput();
}
static void name_save(Editor *e) {
    char error[64];
    int ok = 0;
    if (e->naming == 3) {
        char path[1024];
        if (!e->library_name[0]) {
            say(e, "ENTER A NAME");
            return;
        }
        if (editor_copy_path(maps_user_dir(), e->library_name, path)) {
            say(e, "NO FREE COPY FILENAME");
            return;
        }
        char old_name[64];
        snprintf(old_name, sizeof old_name, "%s", e->name);
        snprintf(e->name, sizeof e->name, "%s", e->library_name);
        if (!map_text(e, text_buf, sizeof text_buf) || maps_write(path, text_buf)) {
            snprintf(e->name, sizeof e->name, "%s", old_name);
            say(e, "COULD NOT SAVE COPY");
            return;
        }
        snprintf(e->path, sizeof e->path, "%s", path);
        e->user = 1;
        e->dirty = 0;
        map_history_commit(&history, e->g, e->name, e->modes);
        map_history_saved(&history);
        recovery_clear(draft_prefix());
        editor_recent_add(maps_editor_dir(), path);
        ok = 1;
    } else {
        if (e->naming == 2 && !map_text(e, text_buf, sizeof text_buf)) {
            say(e, "COULD NOT SNAPSHOT MAP");
            return;
        }
        ok = !editor_library_save(maps_editor_dir(), e->naming, e->library_name, e->g->biome, &clip, text_buf,
                                  error);
        if (!ok) {
            say(e, error);
            return;
        }
    }
    int action = e->naming;
    e->naming = 0;
    SDL_StopTextInput();
    if (e->library)
        library_refresh(e);
    say(e, action == 3 ? "SEPARATE COPY SAVED" : action == 1 ? "PREFAB SAVED" : "NAMED VERSION SAVED");
}
static void library_load(Editor *e) {
    char error[64];
    if (e->library_row >= e->library_count)
        return;
    if (e->library == EDITOR_PREFAB) {
        if (editor_library_read(maps_editor_dir(), &library_entries[e->library_row], &clip, NULL, 0, error)) {
            say(e, error);
            return;
        }
        e->library = 0;
        e->paste_move = 0;
        paste(e);
        return;
    }
    char *text = NULL, path[1024] = "";
    int recent = e->library == 3;
    if (recent) {
        snprintf(path, sizeof path, "%s", recent_paths[e->library_row]);
        text = maps_read(path);
    } else {
        text = malloc(MAPFILE_MAX);
        if (text && editor_library_read(maps_editor_dir(), &library_entries[e->library_row], NULL, text,
                                        MAPFILE_MAX, error)) {
            free(text);
            text = NULL;
        }
    }
    if (!text) {
        say(e, "COULD NOT OPEN LIBRARY MAP");
        return;
    }
    Map *map = malloc(sizeof *map);
    Base bases[2];
    if (!map || mapfile_load_draft(map, bases, NULL, NULL, 0, text, e->seed)) {
        free(map);
        free(text);
        say(e, "INVALID MAP IN LIBRARY");
        return;
    }
    free(map);
    editor_open_impl(e, e->g, text, recent ? path : NULL,
                     recent && !strncmp(path, maps_user_dir(), strlen(maps_user_dir())), e->seed,
                     BIOME_CLASSIC, 1);
    if (recent) {
        e->dirty = 0;
        map_history_saved(&history);
        editor_recent_add(maps_editor_dir(), path);
    } else {
        e->dirty = 1;
        history.saved = ~0u;
        say(e, "VERSION RESTORED AS A SEPARATE DRAFT");
    }
    free(text);
}
static void library_input(Editor *e, InputBits pressed, int key, int mx, int my, int click) {
    int ok = (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER;
    int back = (pressed & IN_MINE) || key == SDLK_ESCAPE || key == ED_KEY_MENU;
    if (e->naming) {
        size_t n = strlen(e->library_name);
        if (key == SDLK_BACKSPACE && n)
            e->library_name[n - 1] = 0;
        if (click && my >= 132 && my < 156) {
            if (mx >= 45 && mx < 182)
                ok = 1;
            if (mx >= 202 && mx < 339)
                back = 1;
        }
        if (back) {
            e->naming = 0;
            SDL_StopTextInput();
        } else if (ok)
            name_save(e);
        return;
    }
    if (e->library_confirm) {
        if (pressed & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT))
            e->library_yes ^= 1;
        if (click && my >= 120 && my < 145) {
            e->library_yes = mx < 192;
            ok = 1;
        }
        if (back) {
            e->library_confirm = 0;
            return;
        }
        if (ok) {
            int action = e->library_confirm;
            e->library_confirm = 0;
            if (e->library_yes) {
                if (action == 1) {
                    if (editor_library_delete(maps_editor_dir(), &library_entries[e->library_row]))
                        say(e, "COULD NOT DELETE ENTRY");
                    library_refresh(e);
                } else
                    library_load(e);
            }
        }
        return;
    }
    if (back || (click && my >= 185 && mx >= 268)) {
        e->library = 0;
        return;
    }
    if (e->library == EDITOR_VERSION && (key == SDLK_d || (click && my >= 165 && my < 180 && mx >= 150 && mx < 268))) {
        diff_begin(e);
        return;
    }
    if ((pressed & IN_LEFT) || (key == SDLK_s) || (click && my >= 185 && mx < 136)) {
        if (e->library != 3)
            name_begin(e, e->library);
        return;
    }
    if ((pressed & IN_RIGHT) || key == SDLK_DELETE || (click && my >= 185 && mx >= 136 && mx < 268)) {
        if (e->library != 3 && e->library_count) {
            e->library_confirm = 1;
            e->library_yes = 0;
        }
        return;
    }
    int dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP), old = e->library_row;
    if (dy && e->library_count)
        e->library_row = (e->library_row + e->library_count + dy) % e->library_count;
    int first = e->library_row / 6 * 6;
    if (click && my >= 43 && my < 163 && mx >= 16 && mx < 218) {
        int row = first + (my - 43) / 20;
        if (row < e->library_count) {
            e->library_row = row;
            ok = 1;
        }
    }
    if (old != e->library_row)
        library_refresh(e);
    if (ok && e->library_count) {
        if (e->dirty && e->library != EDITOR_PREFAB) {
            e->library_confirm = 2;
            e->library_yes = 0;
        } else
            library_load(e);
    }
}
static void library_draw(SDL_Renderer *r, const Style *st, Editor *e) {
    ui_backdrop(r, 0, 0, 384, 216);
    ui_panel(r, 8, 8, 368, 201);
    if (e->naming) {
        ui_text_bold(r, 24, 30, 1, ((Rgb){255, 220, 64}),
                     e->naming == 1   ? "NAME THIS PREFAB"
                     : e->naming == 2 ? "NAME THIS VERSION"
                                      : "SAVE AS / SEPARATE COPY");
        ui_box(r, 24, 68, 336, 30);
        ui_text(r, 31, 79, 1, UI_WHITE, e->library_name);
        ui_text(r, 24, 111, 1, UI_GREY, "TYPE A NAME OR KEEP THE SUGGESTION");
        ui_box(r, 45, 132, 137, 24);
        ui_text(r, 74, 140, 1, ((Rgb){255, 220, 64}), "FIRE: SAVE");
        ui_box(r, 202, 132, 137, 24);
        ui_text(r, 224, 140, 1, UI_WHITE, "MINE: CANCEL");
    } else if (e->library_confirm) {
        ui_text(r, 24, 65, 1, UI_WHITE,
                e->library_confirm == 1 ? "REMOVE THIS LIBRARY ENTRY?" : "DISCARD UNSAVED CHANGES AND OPEN?");
        ui_fill(r, e->library_yes ? 38 : 203, 120, 142, 24, (Rgb){90, 65, 30});
        ui_text(r, 50, 128, 1, ((Rgb){255, 220, 64}), "YES, CONTINUE");
        ui_text(r, 222, 128, 1, UI_WHITE, "CANCEL");
    } else {
        ui_text_bold(r, 18, 22, 1, ((Rgb){255, 220, 64}),
                     e->library == 1   ? "PREFAB LIBRARY"
                     : e->library == 2 ? "NAMED LOCAL VERSIONS"
                                       : "RECENT MAPS");
        int first = e->library_row / 6 * 6;
        for (int i = first; i < e->library_count && i < first + 6; i++) {
            char name[34];
            if (e->library == 3) {
                const char *filename = strrchr(recent_paths[i], '/');
                snprintf(name, sizeof name, "%.32s", filename ? filename + 1 : recent_paths[i]);
            } else
                snprintf(name, sizeof name, "%.32s", library_entries[i].name);
            int y = 43 + (i - first) * 20;
            if (i == e->library_row)
                ui_fill(r, 16, y, 202, 19, (Rgb){85, 63, 30});
            ui_text(r, 21, y + 6, 1, i == e->library_row ? ((Rgb){255, 220, 64}) : UI_WHITE, name);
        }
        if (!e->library_count)
            ui_text(r, 22, 58, 1, UI_GREY, "NO ENTRIES YET");
        SDL_Rect preview = {228, 44, 135, 116};
        ui_fill(r, preview.x, preview.y, preview.w, preview.h, (Rgb){25, 25, 25});
        if (library_preview_valid) {
            if (e->library != EDITOR_PREFAB)
                render_map_preview(r, library_preview, &preview, e->frame);
            else {
                int ts = preview.w / library_clip.w;
                if (ts > preview.h / library_clip.h)
                    ts = preview.h / library_clip.h;
                if (ts > 16)
                    ts = 16;
                int ox = preview.x + (preview.w - library_clip.w * ts) / 2,
                    oy = preview.y + (preview.h - library_clip.h * ts) / 2;
                for (int y = 0; y < library_clip.h; y++)
                    for (int x = 0; x < library_clip.w; x++) {
                        SDL_Rect q = {ox + x * ts, oy + y * ts, ts, ts};
                        render_editor_art(r, st, library_clip.tiles[y][x], 0, &q, 255);
                    }
                for (int i = 0; i < library_clip.n; i++) {
                    MapClipStructure *b = &library_clip.st[i];
                    SDL_Rect q = {ox + b->x * ts, oy + b->y * ts, struct_info[b->type].w * ts,
                                  struct_info[b->type].h * ts};
                    render_editor_art(r, st, TILE_SAND, b->type, &q, 255);
                }
            }
        }
        char page[40];
        snprintf(page, sizeof page, "%d / %d", e->library_count ? e->library_row + 1 : 0, e->library_count);
        ui_text(r, 235, 167, 1, UI_GREY, page);
        if (e->library == EDITOR_VERSION && e->library_count)
            ui_text(r, 150, 170, 1, ((Rgb){255, 220, 64}), "D: SHOW CHANGES");
        ui_text(r, 19, 170, 1, UI_WHITE,
                e->library == 1   ? "FIRE: PLACE PREVIEW"
                : e->library == 3 ? "FIRE: OPEN MAP"
                                  : "FIRE: OPEN SEPARATE DRAFT");
        if (e->library != 3) {
            ui_text(r, 18, 190, 1, ((Rgb){255, 220, 64}), "< SAVE NEW");
            ui_text(r, 145, 190, 1, UI_WHITE, "> REMOVE");
        }
        ui_text(r, 282, 190, 1, UI_WHITE, "BACK");
    }
    if (e->msg_t)
        ui_text_shadow(r, 18, 201, 1, UI_WHITE, e->msg);
}

static void inspector_input(Editor *e, InputBits nav, InputBits pressed, int key, int mx, int my, int buttons,
                            int wheel, int click) {
    if ((pressed & IN_MINE) || key == SDLK_ESCAPE || key == SDLK_F3 || key == ED_KEY_MENU ||
        (click && mx >= 294 && mx < 372 && my >= 138 && my < 148)) {
        e->inspector = 0;
        e->drag = 0;
        e->wait_fire = 1;
        e->blocked_nav |= nav;
        e->blocked_buttons |= buttons;
        if (key == ED_KEY_MENU)
            editor_page(e, E_MAIN);
        return;
    }
    if (key == SDLK_MINUS || key == SDLK_EQUALS || (wheel && (SDL_GetModState() & KMOD_CTRL))) {
        zoom_step(e, key == SDLK_MINUS ? -1 : key == SDLK_EQUALS ? 1 : wheel > 0 ? 1 : -1);
        set_view(e);
    }
    if (key == SDLK_h)
        e->grid ^= 1;
    if (click && mx >= 314 && mx < 354 && my >= 155 && my < 195) {
        e->cx = (mx - 314) * e->g->map.w / 40;
        e->cy = (my - 155) * e->g->map.h / 40;
        place_camera(e);
        return;
    }
    uint32_t now = SDL_GetTicks();
    if (!(nav & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT)))
        e->next_step = 0;
    else if (pressed & (IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT))
        e->next_step = now + 280;
    else if (e->next_step && now >= e->next_step) {
        pressed |= nav;
        e->next_step = now + 70;
    }
    int dx = !!(pressed & IN_RIGHT) - !!(pressed & IN_LEFT), dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP);
    if (dx || dy) {
        e->cx += dx;
        e->cy += dy;
        if (e->cx < 0)
            e->cx = 0;
        if (e->cy < 0)
            e->cy = 0;
        if (e->cx >= e->g->map.w)
            e->cx = e->g->map.w - 1;
        if (e->cy >= e->g->map.h)
            e->cy = e->g->map.h - 1;
        keep_cursor_in_view(e);
    }
    int pan = SDL_BUTTON(SDL_BUTTON_RIGHT) | SDL_BUTTON(SDL_BUTTON_MIDDLE), down = buttons & ~e->last_buttons;
    if ((down & pan) && mx >= VIEW.x && mx < VIEW.x + VIEW.w && my >= VIEW.y && my < VIEW.y + VIEW.h)
        e->drag = 1;
    if (e->drag && (buttons & pan)) {
        e->view_x -= (mx - e->last_mx) * 16 / tile_size(e);
        e->view_y -= (my - e->last_my) * 16 / tile_size(e);
        set_view(e);
    }
    if (!(buttons & pan))
        e->drag = 0;
    int cx, cy;
    canvas_camera(e, &cx, &cy);
    int on = mx >= VIEW.x && mx < VIEW.x + VIEW.w && my >= VIEW.y && my < VIEW.y + VIEW.h;
    if (on && !e->drag && (mx != e->last_mx || my != e->last_my || buttons)) {
        e->cx = (mx - VIEW.x + cx) / tile_size(e);
        e->cy = (my - VIEW.y + cy) / tile_size(e);
    }
    if ((click && on && !e->drag) || (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER)
        e->inspect_index = map_object_at(&e->g->map, e->cx, e->cy);
}
static void inspector_draw(SDL_Renderer *r, Editor *e, int cam_x, int cam_y) {
    MapObjectInfo info;
    int ts = tile_size(e);
    SDL_RenderSetClipRect(r, &VIEW);
    if (map_object_inspect(&e->g->map, e->inspect_index, &info)) {
        for (int i = 0; i < info.count; i++) {
            const MapObjectCell *c = &info.cells[i];
            if (!(c->flags & (MAP_OBJECT_SPACE | MAP_OBJECT_EXIT)))
                continue;
            SDL_Rect q = {VIEW.x + c->x * ts - cam_x, VIEW.y + c->y * ts - cam_y, ts, ts};
            int exit = !!(c->flags & MAP_OBJECT_EXIT),
                blocked = !!(c->flags & (exit ? MAP_OBJECT_EXIT_BLOCKED : MAP_OBJECT_BLOCKED));
            Rgb color = blocked ? (Rgb){255, 80, 65} : exit ? (Rgb){70, 210, 255} : (Rgb){80, 230, 120};
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
            q.x += 2;
            q.y += 2;
            q.w -= 4;
            q.h -= 4;
            SDL_RenderDrawRect(r, &q);
            if (blocked) {
                SDL_RenderDrawLine(r, q.x, q.y, q.x + q.w - 1, q.y + q.h - 1);
                SDL_RenderDrawLine(r, q.x + q.w - 1, q.y, q.x, q.y + q.h - 1);
            } else if (exit) {
                SDL_RenderDrawLine(r, q.x + q.w / 2, q.y, q.x + q.w / 2, q.y + q.h - 1);
                SDL_RenderDrawLine(r, q.x + q.w / 2, q.y + q.h - 1, q.x + q.w / 2 - 2, q.y + q.h - 3);
                SDL_RenderDrawLine(r, q.x + q.w / 2, q.y + q.h - 1, q.x + q.w / 2 + 2, q.y + q.h - 3);
            }
        }
        SDL_Rect box = {VIEW.x + info.x * ts - cam_x, VIEW.y + info.y * ts - cam_y, info.w * ts, info.h * ts};
        SDL_SetRenderDrawColor(r, 255, 230, 70, 255);
        SDL_RenderDrawRect(r, &box);
    }
    SDL_Rect cursor = {VIEW.x + e->cx * ts - cam_x, VIEW.y + e->cy * ts - cam_y, ts, ts};
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderDrawRect(r, &cursor);
    SDL_RenderSetClipRect(r, NULL);
    ui_text_shadow(r, 10, 171, 1, UI_WHITE, "GREEN:FREE RED:BLOCKED BLUE:EXIT");
    ui_text_shadow(r, 10, 182, 1, UI_WHITE, "FIRE:SELECT  MINE/F3:DONE");
}
static void inspector_panel(SDL_Renderer *r, Editor *e) {
    MapObjectInfo info;
    int valid = map_object_inspect(&e->g->map, e->inspect_index, &info);
    ui_text_bold(r, 299, 12, 1, UI_WHITE, "INSPECTOR");
    if (valid) {
        for (int row = 0; row < 12; row++) {
            char line[16];
            map_object_line(&info, row, line);
            Rgb color = row == 1 ? (info.team < 2 ? render_side_rgb(info.team) : UI_GREY)
                        : row == 11 && info.exit_blocked ? (Rgb){255, 80, 65}
                                                         : UI_WHITE;
            ui_text(r, 297, 26 + row * 9, 1, color, line);
        }
    } else {
        ui_text(r, 297, 44, 1, UI_WHITE, "SELECT A");
        ui_text(r, 297, 56, 1, UI_WHITE, "BUILDING");
    }
    ui_box(r, 294, 138, 78, 10);
    ui_text(r, 317, 140, 1, UI_WHITE, "DONE");
}

/* ---- TRIGGERS: the map's scripted events (zone= and trigger= lines) ------------------------------
 * Three pages: the list (1), one trigger's fields (2) and the zones (3). Places on the map are picked
 * with the cursor and Fire, the panel out of the way meanwhile (trig_pick). Every change is one undo step. */
enum { TF_WHEN, TF_C1, TF_C2, TF_REPEAT, TF_DO, TF_A1, TF_A2, TF_A3, TF_DELETE, TF_DONE, TF_FIELDS };
enum { TRIG_VISIBLE = 8, TRIG_LIST_Y = 38, TRIG_ACTION_Y = 136, TRIG_FIELD_Y = 36, TRIG_FIELD_H = 14 };
static const char *const side_words[TRIG_SIDES] = {"CAMP", "FORTRESS", "ANY"};

static void upper_copy(char *out, size_t cap, const char *in)
{
    size_t n = 0;
    for (; in && *in && n + 1 < cap; in++) out[n++] = (char)(*in >= 'a' && *in <= 'z' ? *in - 32 : *in);
    out[n] = 0;
}

static void trig_summary(const Map *m, int i, char *out, size_t cap)
{
    const MapTrigger *t = &m->triggers[i];
    char when[40], what[48], name[24];
    switch (t->cond) {
    case TRIG_TIME: snprintf(when, sizeof when, "AT %uS", t->cval); break;
    case TRIG_ENTER: snprintf(when, sizeof when, "%s IN Z%u", side_words[t->cond_side % TRIG_SIDES], t->cval); break;
    case TRIG_DESTROYED: snprintf(when, sizeof when, "%u,%u FALLS", t->cx, t->cy); break;
    case TRIG_RESCUED: snprintf(when, sizeof when, "%s SAVES %u", side_words[t->cond_side % TRIG_SIDES], t->cval); break;
    case TRIG_KILLS: snprintf(when, sizeof when, "%s KILLS %u", side_words[t->cond_side % TRIG_SIDES], t->cval); break;
    default: snprintf(when, sizeof when, "%uS AFTER %u", t->cdelay, t->cval); break;
    }
    switch (t->act) {
    case TRIGA_MESSAGE: upper_copy(name, 16, t->text); snprintf(what, sizeof what, "SAY %s", name); break;
    case TRIGA_DESTROY: snprintf(what, sizeof what, "BLAST %u,%u", t->ax, t->ay); break;
    case TRIGA_DESTROY_ZONE: snprintf(what, sizeof what, "BLAST Z%u", t->aval); break;
    case TRIGA_BUILD:
        upper_copy(name, sizeof name, struct_info[trigger_buildable(t->aval) ? t->aval : ST_TOWER].name);
        snprintf(what, sizeof what, "BUILD %s %u,%u", name, t->ax, t->ay);
        break;
    case TRIGA_WEATHER: snprintf(what, sizeof what, "%s", weather_label(t->aval)); break;
    case TRIGA_ATTACK: case TRIGA_DEFEND: case TRIGA_PATROL:
        upper_copy(name, sizeof name, trigger_action_names[t->act]);
        if (t->act == TRIGA_PATROL) snprintf(what, sizeof what, "%s Z%u TO Z%u", name, t->aval, t->ax);
        else snprintf(what, sizeof what, "%s Z%u", name, t->aval);
        break;
    case TRIGA_WIN: snprintf(what, sizeof what, "%s WINS", side_words[t->act_side & 1]); break;
    default: snprintf(what, sizeof what, "A DRAW"); break;
    }
    {
        char full[112];
        snprintf(full, sizeof full, "%d %s%s: %s", i + 1, when, t->repeat ? " (R)" : "", what);
        snprintf(out, cap, "%.54s", full);               /* (what the panel's row holds) */
    }
}

/* a field's label and value; 0: the field isn't used by this trigger */
static int trig_field(const Editor *e, int f, char *label, char *value)
{
    const Map *m = &e->g->map;
    const MapTrigger *t = &m->triggers[e->trig_edit];
    label[0] = value[0] = 0;
    switch (f) {
    case TF_WHEN: {
        static const char *const conds[TRIG_CONDITIONS] = {"TIME", "A SIDE ENTERS A ZONE", "A BUILDING FALLS",
                                                           "MEN RESCUED", "TANKS DESTROYED", "AFTER A TRIGGER"};
        strcpy(label, "WHEN"); strcpy(value, conds[t->cond % TRIG_CONDITIONS]);
        return 1;
    }
    case TF_C1:
        switch (t->cond) {
        case TRIG_TIME: strcpy(label, "SECONDS IN"); sprintf(value, "%u", t->cval); return 1;
        case TRIG_ENTER: strcpy(label, "ZONE"); sprintf(value, "%u%s", t->cval, t->cval >= 1 && t->cval <= MAP_ZONES && m->zones[t->cval - 1].used ? "" : " (NOT SET)"); return 1;
        case TRIG_DESTROYED: strcpy(label, "BUILDING AT"); sprintf(value, "%u,%u  FIRE: PICK", t->cx, t->cy); return 1;
        case TRIG_AFTER: strcpy(label, "TRIGGER"); sprintf(value, "%u", t->cval); return 1;
        default: strcpy(label, "BY SIDE"); strcpy(value, side_words[t->cond_side % TRIG_SIDES]); return 1;
        }
    case TF_C2:
        switch (t->cond) {
        case TRIG_ENTER: strcpy(label, "SIDE"); strcpy(value, side_words[t->cond_side % TRIG_SIDES]); return 1;
        case TRIG_RESCUED: case TRIG_KILLS: strcpy(label, "AT LEAST"); sprintf(value, "%u", t->cval); return 1;
        case TRIG_AFTER: strcpy(label, "SECONDS LATER"); sprintf(value, "%u", t->cdelay); return 1;
        default: return 0;
        }
    case TF_REPEAT: strcpy(label, "REPEAT"); strcpy(value, t->repeat ? "EACH TIME" : "ONCE"); return 1;
    case TF_DO: {
        static const char *const acts[TRIG_ACTIONS] = {"SHOW A MESSAGE", "DESTROY AT A TILE", "DESTROY A ZONE",
                                                       "BUILD", "CHANGE THE WEATHER", "A SIDE WINS", "A DRAW",
                                                       "BOTS ATTACK", "BOTS DEFEND", "BOTS PATROL"};
        strcpy(label, "DO"); strcpy(value, acts[t->act % TRIG_ACTIONS]);
        return 1;
    }
    case TF_A1:
        switch (t->act) {
        case TRIGA_MESSAGE: strcpy(label, "FOR"); strcpy(value, side_words[t->act_side % TRIG_SIDES]); return 1;
        case TRIGA_DESTROY: strcpy(label, "AT"); sprintf(value, "%u,%u  FIRE: PICK", t->ax, t->ay); return 1;
        case TRIGA_DESTROY_ZONE: case TRIGA_ATTACK: case TRIGA_DEFEND: case TRIGA_PATROL:
            strcpy(label, t->act == TRIGA_PATROL ? "FIRST ZONE" : "ZONE"); sprintf(value, "%u%s", t->aval, t->aval >= 1 && t->aval <= MAP_ZONES && m->zones[t->aval - 1].used ? "" : " (NOT SET)"); return 1;
        case TRIGA_BUILD: strcpy(label, "BUILDING"); upper_copy(value, 24, struct_info[trigger_buildable(t->aval) ? t->aval : ST_TOWER].name); return 1;
        case TRIGA_WEATHER: strcpy(label, "WEATHER"); strcpy(value, weather_label(t->aval)); return 1;
        case TRIGA_WIN: strcpy(label, "WINNER"); strcpy(value, side_words[t->act_side & 1]); return 1;
        default: return 0;
        }
    case TF_A2:
        if (t->act == TRIGA_MESSAGE) {
            char text[MAP_TRIGGER_TEXT + 2];
            strcpy(label, "TEXT");
            snprintf(text, sizeof text, "%s%s", e->trig_text_edit ? e->trig_draft : t->text, e->trig_text_edit ? "_" : "");
            upper_copy(value, 40, text);
            return 1;
        }
        if (t->act >= TRIGA_ATTACK && t->act < TRIG_ACTIONS) {
            strcpy(label, "BOTS"); strcpy(value, side_words[t->act_side % TRIG_SIDES]); return 1;
        }
        if (t->act == TRIGA_BUILD) { strcpy(label, "FOR"); strcpy(value, t->act_side == TRIG_SIDE_ANY ? "INDEPENDENT" : side_words[t->act_side]); return 1; }
        return 0;
    case TF_A3:
        if (t->act == TRIGA_PATROL) {
            strcpy(label, "SECOND ZONE");
            sprintf(value, "%u%s", t->ax, t->ax >= 1 && t->ax <= MAP_ZONES && m->zones[t->ax - 1].used ? "" : " (NOT SET)");
            return 1;
        }
        if (t->act != TRIGA_BUILD) return 0;
        strcpy(label, "AT"); sprintf(value, "%u,%u  FIRE: PICK", t->ax, t->ay);
        return 1;
    case TF_DELETE: strcpy(label, "DELETE THIS TRIGGER"); return 1;
    case TF_DONE: strcpy(label, "DONE"); return 1;
    }
    return 0;
}

static int first_zone(const Map *m)
{
    for (int z = 0; z < MAP_ZONES; z++) if (m->zones[z].used) return z + 1;
    return 1;
}

static void trig_defaults(Editor *e, MapTrigger *t, int condition_changed)
{
    const Map *m = &e->g->map;
    if (condition_changed) {
        t->cval = t->cdelay = 0;
        t->cond_side = TRIG_SIDE_ANY;
        switch (t->cond) {
        case TRIG_TIME: t->cval = 60; break;
        case TRIG_ENTER: t->cval = (uint16_t)first_zone(m); break;
        case TRIG_DESTROYED: t->cx = (uint8_t)e->cx; t->cy = (uint8_t)e->cy; break;
        case TRIG_RESCUED: t->cval = 3; t->cond_side = TRIG_SIDE_CAMP; break;
        case TRIG_KILLS: t->cval = 1; t->cond_side = TRIG_SIDE_CAMP; break;
        case TRIG_AFTER: t->cval = (uint16_t)(e->trig_edit ? 1 : 2); break;
        }
        return;
    }
    t->act_side = TRIG_SIDE_ANY;
    switch (t->act) {
    case TRIGA_MESSAGE: if (!t->text[0]) snprintf(t->text, sizeof t->text, "Something happens"); break;
    case TRIGA_DESTROY: t->ax = (uint8_t)e->cx; t->ay = (uint8_t)e->cy; break;
    case TRIGA_DESTROY_ZONE: case TRIGA_ATTACK: case TRIGA_DEFEND: case TRIGA_PATROL:
        t->aval = (uint8_t)first_zone(m);
        if (t->act == TRIGA_PATROL) {
            t->ax = t->aval == 1 ? 2 : 1;
            for (int z = 1; z <= MAP_ZONES; z++)
                if (z != t->aval && m->zones[z - 1].used) { t->ax = (uint8_t)z; break; }
        }
        break;
    case TRIGA_BUILD: t->aval = ST_T_CANNON; t->act_side = TRIG_SIDE_FORTRESS; t->ax = (uint8_t)e->cx; t->ay = (uint8_t)e->cy; break;
    case TRIGA_WEATHER: t->aval = (uint8_t)weather_step((Biome)e->g->biome, WEATHER_CLEAR, 1, 0); break;
    case TRIGA_WIN: t->act_side = TRIG_SIDE_CAMP; break;
    }
}

static int cycle(int v, int lo, int hi, int d) { int n = hi - lo + 1; return lo + ((v - lo + d) % n + n) % n; }

static void trig_delete(Editor *e, int index)
{
    Map *m = &e->g->map;
    int i;
    undo_push(e);
    memmove(&m->triggers[index], &m->triggers[index + 1], (size_t)(m->num_triggers - index - 1) * sizeof m->triggers[0]);
    m->num_triggers--;
    map_campaign_trigger_removed(&m->details, index + 1);
    memset(&m->triggers[m->num_triggers], 0, sizeof m->triggers[0]);
    for (i = 0; i < m->num_triggers; i++)                /* "after": the numbers after it move up one */
        if (m->triggers[i].cond == TRIG_AFTER) {
            if (m->triggers[i].cval == index + 1) m->triggers[i].cval = 0;   /* (now waits for nothing: flagged) */
            else if (m->triggers[i].cval > index + 1) m->triggers[i].cval--;
        }
    e->dirty = 1;
    say(e, "TRIGGER DELETED - UNDO RESTORES IT");
}

/* d: -1 left, +1 right, 0 Fire */
static void trig_change(Editor *e, int f, int d)
{
    Map *m = &e->g->map;
    MapTrigger *t = &m->triggers[e->trig_edit];
    int step = d ? d : 1;
    if (f == TF_DONE) { e->trig_open = 1; e->trig_row = e->trig_edit; return; }
    if (f == TF_DELETE) {
        if (d) return;
        trig_delete(e, e->trig_edit);
        e->trig_open = 1; e->trig_row = 0; e->trig_top = 0;
        return;
    }
    if (!d && ((f == TF_C1 && t->cond == TRIG_DESTROYED) || (f == TF_A1 && t->act == TRIGA_DESTROY) ||
               (f == TF_A3 && t->act == TRIGA_BUILD))) {   /* a place on the map: pick it */
        e->trig_pick = 1; e->trig_pick_field = f; e->trig_open = 0;
        say(e, "MOVE TO THE PLACE AND FIRE   ESC CANCELS");
        return;
    }
    if (!d && f == TF_A2 && t->act == TRIGA_MESSAGE) {
        e->trig_text_edit = 1;
        snprintf(e->trig_draft, sizeof e->trig_draft, "%s", t->text);
        SDL_StartTextInput();
        return;
    }
    undo_push(e);
    switch (f) {
    case TF_WHEN: t->cond = (uint8_t)cycle(t->cond, 0, TRIG_CONDITIONS - 1, step); trig_defaults(e, t, 1); break;
    case TF_C1:
        if (t->cond == TRIG_TIME) t->cval = (uint16_t)(d ? (t->cval + 3600 + 5 * d) % 3600 : (t->cval / 60 + 1) * 60 % 3600);
        else if (t->cond == TRIG_ENTER) t->cval = (uint16_t)cycle(t->cval, 1, MAP_ZONES, step);
        else if (t->cond == TRIG_AFTER) t->cval = (uint16_t)cycle(t->cval, 1, m->num_triggers > 1 ? m->num_triggers : 1, step);
        else if (t->cond != TRIG_DESTROYED) t->cond_side = (uint8_t)cycle(t->cond_side, 0, TRIG_SIDES - 1, step);
        break;
    case TF_C2:
        if (t->cond == TRIG_ENTER) t->cond_side = (uint8_t)cycle(t->cond_side, 0, TRIG_SIDES - 1, step);
        else if (t->cond == TRIG_AFTER) t->cdelay = (uint16_t)(d ? (t->cdelay + 3600 + d) % 3600 : (t->cdelay / 5 + 1) * 5 % 3600);
        else t->cval = (uint16_t)cycle(t->cval, 1, 99, step);
        break;
    case TF_REPEAT: t->repeat ^= 1; break;
    case TF_DO: t->act = (uint8_t)cycle(t->act, 0, TRIG_ACTIONS - 1, step); trig_defaults(e, t, 0); break;
    case TF_A1:
        if (t->act == TRIGA_MESSAGE) t->act_side = (uint8_t)cycle(t->act_side, 0, TRIG_SIDES - 1, step);
        else if (t->act == TRIGA_DESTROY_ZONE || t->act >= TRIGA_ATTACK) {
            t->aval = (uint8_t)cycle(t->aval, 1, MAP_ZONES, step);
            if (t->act == TRIGA_PATROL && t->aval == t->ax)
                t->aval = (uint8_t)cycle(t->aval, 1, MAP_ZONES, step);
        }
        else if (t->act == TRIGA_WIN) t->act_side ^= 1;
        else if (t->act == TRIGA_WEATHER) t->aval = (uint8_t)weather_step((Biome)e->g->biome, t->aval, step, 0);
        else if (t->act == TRIGA_BUILD) {
            int type = t->aval;
            do type = cycle(type, 1, ST_TYPE_COUNT - 1, step); while (!trigger_buildable(type));
            t->aval = (uint8_t)type;
        }
        break;
    case TF_A2:
        if (t->act == TRIGA_BUILD || t->act >= TRIGA_ATTACK) t->act_side = (uint8_t)cycle(t->act_side, 0, TRIG_SIDES - 1, step);
        break;
    case TF_A3:
        if (t->act == TRIGA_PATROL) {
            t->ax = (uint8_t)cycle(t->ax, 1, MAP_ZONES, step);
            if (t->ax == t->aval) t->ax = (uint8_t)cycle(t->ax, 1, MAP_ZONES, step);
        }
        break;
    }
    e->dirty = 1;
}

static void trig_pick_apply(Editor *e)
{
    Map *m = &e->g->map;
    char line[48];
    if (e->trig_pick == 1) {
        MapTrigger *t = &m->triggers[e->trig_edit];
        undo_push(e);
        if (e->trig_pick_field == TF_C1) { t->cx = (uint8_t)e->cx; t->cy = (uint8_t)e->cy; }
        else { t->ax = (uint8_t)e->cx; t->ay = (uint8_t)e->cy; }
        e->dirty = 1;
        e->trig_pick = 0; e->trig_open = 2;
        snprintf(line, sizeof line, "TRIGGER %d: %d,%d", e->trig_edit + 1, e->cx, e->cy);
        say(e, line);
    } else if (e->trig_pick == 2) {
        e->trig_pick_x = e->cx; e->trig_pick_y = e->cy; e->trig_pick = 3;
        say(e, "FIRE AT THE OTHER CORNER   ESC CANCELS");
    } else if (e->trig_pick == 3) {
        int x0 = e->trig_pick_x < e->cx ? e->trig_pick_x : e->cx, x1 = e->trig_pick_x < e->cx ? e->cx : e->trig_pick_x;
        int y0 = e->trig_pick_y < e->cy ? e->trig_pick_y : e->cy, y1 = e->trig_pick_y < e->cy ? e->cy : e->trig_pick_y;
        MapZone *z = &m->zones[e->trig_pick_field];
        undo_push(e);
        z->used = 1; z->x = (uint8_t)x0; z->y = (uint8_t)y0; z->w = (uint8_t)(x1 - x0 + 1); z->h = (uint8_t)(y1 - y0 + 1);
        e->dirty = 1;
        e->trig_pick = 0; e->trig_open = 3;
        snprintf(line, sizeof line, "ZONE %d: %d,%d, %d X %d", e->trig_pick_field + 1, x0, y0, z->w, z->h);
        say(e, line);
    }
}

static void trig_pick_cancel(Editor *e)
{
    e->trig_open = e->trig_pick == 1 ? 2 : 3;
    e->trig_pick = 0;
    say(e, "PICK CANCELLED");
}

static void trig_open_panel(Editor *e)
{
    e->trig_open = 1; e->trig_row = 0; e->trig_top = 0; e->trig_edit = 0; e->trig_text_edit = 0; e->trig_pick = 0;
    e->msg_t = 0;
}

static void trig_input(Editor *e, InputBits pressed, int key, int mx, int my, int click)
{
    Map *m = &e->g->map;
    int ok = (pressed & IN_FIRE) || key == SDLK_RETURN || key == SDLK_KP_ENTER, back = (pressed & IN_MINE) || key == SDLK_ESCAPE || key == ED_KEY_MENU;
    int dx = !!(pressed & IN_RIGHT) - !!(pressed & IN_LEFT), dy = !!(pressed & IN_DOWN) - !!(pressed & IN_UP);
    (void)mx;                                            /* (rows span the panel: only y matters) */
    if (e->trig_text_edit) {                             /* typing a message */
        size_t len = strlen(e->trig_draft);
        if (key == SDLK_BACKSPACE && len) e->trig_draft[len - 1] = 0;
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            MapTrigger *t = &m->triggers[e->trig_edit];
            if (e->trig_draft[0] && strcmp(t->text, e->trig_draft)) {
                undo_push(e);
                snprintf(t->text, sizeof t->text, "%s", e->trig_draft);
                e->dirty = 1;
            }
        } else if (key != SDLK_ESCAPE) return;
        SDL_StopTextInput();
        e->trig_text_edit = 0;
        return;
    }
    if (e->trig_open == 1) {                             /* the list: triggers, then ADD, ZONES, DONE */
        int n = m->num_triggers + 3, add = m->num_triggers, zones = add + 1, done = add + 2, row = -1;
        if (back) { e->trig_open = 0; return; }
        if (dy) e->trig_row = (e->trig_row + n + dy) % n;
        if (click) {
            if (my >= TRIG_LIST_Y && my < TRIG_LIST_Y + TRIG_VISIBLE * 12 && (my - TRIG_LIST_Y) / 12 + e->trig_top < m->num_triggers)
                row = (my - TRIG_LIST_Y) / 12 + e->trig_top;
            else if (my >= TRIG_ACTION_Y && my < TRIG_ACTION_Y + 36) row = add + (my - TRIG_ACTION_Y) / 12;
            if (row >= 0) { e->trig_row = row; ok = 1; }
        }
        if (e->trig_row < add) {
            if (e->trig_row < e->trig_top) e->trig_top = e->trig_row;
            if (e->trig_row >= e->trig_top + TRIG_VISIBLE) e->trig_top = e->trig_row - TRIG_VISIBLE + 1;
            if (key == SDLK_DELETE) { trig_delete(e, e->trig_row); if (e->trig_row >= m->num_triggers + 3) e->trig_row = 0; return; }
        }
        if (!ok) return;
        if (e->trig_row < add) { e->trig_edit = e->trig_row; e->trig_open = 2; e->trig_row = TF_WHEN; return; }
        if (e->trig_row == add) {
            MapTrigger *t;
            if (m->num_triggers >= MAP_TRIGGERS) { say(e, "32 TRIGGERS AT MOST"); return; }
            undo_push(e);
            t = &m->triggers[m->num_triggers];
            memset(t, 0, sizeof *t);
            t->cond = TRIG_TIME; t->cval = 10; t->act = TRIGA_MESSAGE; t->act_side = TRIG_SIDE_ANY;
            snprintf(t->text, sizeof t->text, "Something happens");
            e->trig_edit = m->num_triggers++;
            e->dirty = 1;
            e->trig_open = 2; e->trig_row = TF_WHEN;
            return;
        }
        if (e->trig_row == zones) { e->trig_open = 3; e->trig_row = 0; e->trig_top = 0; return; }
        if (e->trig_row == done) e->trig_open = 0;
        return;
    }
    if (e->trig_open == 2) {                             /* one trigger's fields */
        char label[40], value[48];
        if (back) { e->trig_open = 1; e->trig_row = e->trig_edit; return; }
        if (dy) do e->trig_row = (e->trig_row + TF_FIELDS + dy) % TF_FIELDS; while (!trig_field(e, e->trig_row, label, value));
        if (click && my >= TRIG_FIELD_Y && my < TRIG_FIELD_Y + TF_FIELDS * TRIG_FIELD_H) {
            int f = (my - TRIG_FIELD_Y) / TRIG_FIELD_H;
            if (trig_field(e, f, label, value)) { e->trig_row = f; ok = 1; }
        }
        if (dx) trig_change(e, e->trig_row, dx);
        else if (ok) trig_change(e, e->trig_row, 0);
        return;
    }
    if (e->trig_open == 3) {                             /* the zones, then BACK */
        int n = MAP_ZONES + 1;
        if (back) { e->trig_open = 1; e->trig_row = 0; return; }
        if (dy) e->trig_row = (e->trig_row + n + dy) % n;
        if (click && my >= TRIG_LIST_Y && my < TRIG_LIST_Y + TRIG_VISIBLE * 12) { e->trig_row = (my - TRIG_LIST_Y) / 12 + e->trig_top; ok = 1; }
        else if (click && my >= TRIG_ACTION_Y && my < TRIG_ACTION_Y + 12) { e->trig_row = MAP_ZONES; ok = 1; }
        if (e->trig_row < MAP_ZONES) {
            if (e->trig_row < e->trig_top) e->trig_top = e->trig_row;
            if (e->trig_row >= e->trig_top + TRIG_VISIBLE) e->trig_top = e->trig_row - TRIG_VISIBLE + 1;
        }
        if (e->trig_row == MAP_ZONES) { if (ok) { e->trig_open = 1; e->trig_row = 0; } return; }
        if ((pressed & IN_LEFT) && m->zones[e->trig_row].used) {
            undo_push(e);
            m->zones[e->trig_row].used = 0;
            e->dirty = 1;
            say(e, "ZONE CLEARED - UNDO RESTORES IT");
            return;
        }
        if (ok) {
            e->trig_pick = 2; e->trig_pick_field = e->trig_row; e->trig_open = 0;
            say(e, "FIRE AT ONE CORNER OF THE ZONE   ESC CANCELS");
        }
    }
}

static void trig_draw(SDL_Renderer *r, const HudColors *c, Editor *e)
{
    const Map *m = &e->g->map;
    char line[80], label[40], value[48];
    int i, tx, ty;
    ui_backdrop(r, 0, 0, 384, 216);
    ui_panel(r, 16, 14, 352, 190);
    if (e->trig_open == 1) {
        int add = m->num_triggers;
        static const char *const actions[3] = {"ADD A TRIGGER", "ZONES  >", "DONE"};
        snprintf(line, sizeof line, "SCRIPTED EVENTS - %d TRIGGER%s", m->num_triggers, m->num_triggers == 1 ? "" : "S");
        ui_text_bold(r, 28, 23, 1, c->value, line);
        if (!m->num_triggers) ui_text(r, 29, TRIG_LIST_Y + 2, 1, UI_GREY, "NONE YET: ADD ONE");
        for (i = 0; i < TRIG_VISIBLE && e->trig_top + i < m->num_triggers; i++) {
            int index = e->trig_top + i, bad = map_trigger_problem(m, e->g->biome, index, label, &tx, &ty);
            Rgb fg = ui_focus(r, 25, TRIG_LIST_Y + i * 12, 334, 11, e->trig_row == index, 1);
            trig_summary(m, index, line, 56);
            ui_text(r, 29, TRIG_LIST_Y + 2 + i * 12, 1, fg, line);
            if (bad) ui_text(r, 351, TRIG_LIST_Y + 2 + i * 12, 1, (Rgb){255, 110, 80}, "!");
        }
        for (i = 0; i < 3; i++) {
            Rgb fg = ui_focus(r, 25, TRIG_ACTION_Y + i * 12, 334, 11, e->trig_row == add + i, 1);
            ui_text(r, 29, TRIG_ACTION_Y + 2 + i * 12, 1, fg, actions[i]);
        }
        if (e->trig_row < add && map_trigger_problem(m, e->g->biome, e->trig_row, label, &tx, &ty))
            ui_text(r, 28, 178, 1, (Rgb){255, 140, 100}, label);
        else if (e->msg_t) ui_text(r, 28, 178, 1, c->value, e->msg);
        ui_text(r, 28, 191, 1, UI_GREY, "FIRE EDIT   DEL REMOVES   ESC BACK");
    } else if (e->trig_open == 2) {
        snprintf(line, sizeof line, "TRIGGER %d", e->trig_edit + 1);
        ui_text_bold(r, 28, 23, 1, c->value, line);
        for (i = 0; i < TF_FIELDS; i++) {
            int used = trig_field(e, i, label, value);
            Rgb fg = ui_focus(r, 25, TRIG_FIELD_Y + i * TRIG_FIELD_H, 334, TRIG_FIELD_H - 2, used && e->trig_row == i, used);
            if (!used) continue;
            ui_text_bold(r, 29, TRIG_FIELD_Y + 3 + i * TRIG_FIELD_H, 1, fg, label);
            if (value[0]) ui_text(r, 351 - ui_text_width(value, 1), TRIG_FIELD_Y + 3 + i * TRIG_FIELD_H, 1, fg, value);
        }
        if (map_trigger_problem(m, e->g->biome, e->trig_edit, label, &tx, &ty)) ui_text(r, 28, 178, 1, (Rgb){255, 140, 100}, label);
        ui_text(r, 28, 191, 1, UI_GREY, e->trig_text_edit ? "TYPE   ENTER KEEPS   ESC CANCELS" : "LEFT / RIGHT / FIRE CHANGE   ESC BACK");
    } else {
        ui_text_bold(r, 28, 23, 1, c->value, "ZONES - AREAS TRIGGERS WATCH OR BLAST");
        for (i = 0; i < TRIG_VISIBLE; i++) {
            int z = e->trig_top + i;
            const MapZone *zone = &m->zones[z];
            Rgb fg = ui_focus(r, 25, TRIG_LIST_Y + i * 12, 334, 11, e->trig_row == z, 1);
            if (zone->used) snprintf(line, sizeof line, "ZONE %d   %d,%d   %d X %d", z + 1, zone->x, zone->y, zone->w, zone->h);
            else snprintf(line, sizeof line, "ZONE %d   NOT SET", z + 1);
            ui_text(r, 29, TRIG_LIST_Y + 2 + i * 12, 1, fg, line);
        }
        {
            Rgb fg = ui_focus(r, 25, TRIG_ACTION_Y, 334, 11, e->trig_row == MAP_ZONES, 1);
            ui_text(r, 29, TRIG_ACTION_Y + 2, 1, fg, "BACK");
        }
        if (e->msg_t) ui_text(r, 28, 178, 1, c->value, e->msg);
        ui_text(r, 28, 191, 1, UI_GREY, "FIRE DRAWS   LEFT CLEARS   ESC BACK");
    }
}

/* the zones on the map (always: they're part of the design), and the one being drawn */
static void zones_draw(SDL_Renderer *r, const Editor *e, int cam_x, int cam_y)
{
    int ts = tile_size(e);
    const Map *m = &e->g->map;
    SDL_RenderSetClipRect(r, &VIEW);
    for (int z = 0; z < MAP_ZONES; z++) {
        const MapZone *zone = &m->zones[z];
        char label[12];
        if (!zone->used) continue;
        SDL_Rect box = {VIEW.x + zone->x * ts - cam_x, VIEW.y + zone->y * ts - cam_y, zone->w * ts, zone->h * ts};
        SDL_SetRenderDrawColor(r, 120, 200, 255, 255);
        SDL_RenderDrawRect(r, &box);
        snprintf(label, sizeof label, "Z%d", (z + 1) % 100);
        ui_fill(r, box.x, box.y, ui_text_width(label, 1) + 3, 8, (Rgb){20, 40, 60});
        ui_text(r, box.x + 2, box.y + 1, 1, (Rgb){170, 225, 255}, label);
    }
    if (e->trig_pick == 3) {
        int x0 = e->trig_pick_x < e->cx ? e->trig_pick_x : e->cx, y0 = e->trig_pick_y < e->cy ? e->trig_pick_y : e->cy;
        int w = abs(e->cx - e->trig_pick_x) + 1, h = abs(e->cy - e->trig_pick_y) + 1;
        SDL_Rect box = {VIEW.x + x0 * ts - cam_x, VIEW.y + y0 * ts - cam_y, w * ts, h * ts};
        SDL_SetRenderDrawColor(r, 255, 220, 80, 255);
        SDL_RenderDrawRect(r, &box);
    }
    SDL_RenderSetClipRect(r, NULL);
}
