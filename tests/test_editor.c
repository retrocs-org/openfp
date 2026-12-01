/* SPDX-License-Identifier: MIT
 * The map editor: conquest's capture points (P), an arena's spawn points (O), an arena (N), the
 * modes it's made for (L): placed, taken away, saved and opened again (the real editor code). */
#include "common/editor_library.h"
#include "common/recovery.h"
#include "common/soundtrack.h"
#include "core/match.h"
#include "platform/sdl2/editor.h"
#include "platform/sdl2/maps.h"
#include "platform/sdl2/render.h"
#include "platform/sdl2/ui.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Game g; static Editor e; static char buf[400000];
static void key(int k) { editor_update(&e, 0, k, -1, -1, 0, 0); }
static void at(int x, int y, int k) { e.cx = x; e.cy = y; key(k); }
static void press(InputBits input)
{
    editor_update(&e, input, 0, -1, -1, 0, 0);
    editor_update(&e, 0, 0, -1, -1, 0, 0);
}
static int click(int x, int y)
{
    int result = editor_update(&e, 0, 0, x, y, SDL_BUTTON(SDL_BUTTON_LEFT), 0);
    editor_update(&e, 0, 0, x, y, 0, 0);
    return result;
}
static void drag_zone(int x0, int y0, int x1, int y1)
{
    const int left = SDL_BUTTON(SDL_BUTTON_LEFT);
    editor_update(&e, 0, 0, 106 + x0, 22 + y0, left, 0);
    editor_update(&e, 0, 0, 106 + x1, 22 + y1, left, 0);
    editor_update(&e, 0, 0, 106 + x1, 22 + y1, 0, 0);
}

static void terrain_mouse(int x, int y, int buttons)
{
    int camera_x, camera_y;
    game_camera(&g, 0, 280, 193, 256, &camera_x, &camera_y);
    editor_update(&e, 0, 0, 5 + x * 16 + 8 - camera_x, 3 + y * 16 + 8 - camera_y, buttons, 0);
}

static void detail(int y, const char *value)
{
    click(50, y);
    while (e.detail_draft[0]) key(SDLK_BACKSPACE);
    editor_text(&e, value);
    key(SDLK_RETURN);
}

static int check_trackpad(void)
{
    const int x = 89, y = 81;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
    int vx = e.view_x, vy = e.view_y, tool = e.tool, brush = e.brush;
    int ok = editor_trackpad(&e, x, y, -16.5, -24.5, 0, 0, 1, 0, 0);
    ok &= editor_trackpad(&e, x, y, -0.5, -0.5, 0, 0, 0, 0, 0);
    ok &= e.view_x == vx + 17 && e.view_y == vy + 25;
    int tx = e.cx, ty = e.cy;
    ok &= editor_trackpad(&e, x, y, 0, 0, 0.1, 1, 1, 0, 0) && e.zoom == 0;
    ok &= editor_trackpad(&e, x, y, 0, 0, 0.1, 1, 0, 0, 0) && e.zoom == 2;
    ok &= e.cx == tx && e.cy == ty;
    ok &= editor_trackpad(&e, x, y, 0, 0, -0.2, 1, 1, 0, 0) && e.zoom == 0;
    ok &= e.tool == tool && e.brush == brush && !e.dirty;

    vx = e.view_x;
    ok &= !editor_trackpad(&e, 300, y, 10, 0, 0, 0, 1, 0, 0);
    e.menu = 1;
    ok &= !editor_trackpad(&e, x, y, 10, 0, 0, 0, 1, 0, 0);
    e.menu = 0;
    ok &= editor_trackpad(&e, x, y, 10, 0, 0, 0, 1, 0, 1) && e.view_x == vx;
    printf("editor trackpad pan and anchored zoom: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_weather(void)
{
    int i, ok;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
    key(SDLK_k);
    click(247, 206);
    ok = !g.map.has_weather && e.show_weather;
    key(SDLK_ESCAPE);
    click(62, 70);                          /* Options */
    press(IN_DOWN);                         /* World -> Time of Day, skipping Weather */
    click(62, 70);                          /* Disabled Weather ignores a mouse click. */
    ok &= e.msel == 2 && e.option_weather == 0;
    for (i = 0; i < 4; i++) click(62, 55);   /* Classic -> Moon -> Winter -> Desert -> Jungle */
    ok &= e.option_world == BIOME_JUNGLE && e.option_mode == MAP_MODE_FLAG && e.option_auto_mode;
    click(62, 70); click(62, 70);           /* Any -> Clear -> Thunderstorm */
    click(62, 175);
    ok &= strstr(e.msg, "MODE SET TO CAPTURE THE FLAG") != NULL;
    key(SDLK_ESCAPE);
    ok &= g.biome == BIOME_JUNGLE && g.map.mode == MAP_MODE_FLAG && g.map.has_weather && g.map.weather == WEATHER_STORM;
    key(SDLK_ESCAPE);
    click(62, 70);                          /* Options */
    for (i = 0; i < 4; i++) click(62, 55);   /* Jungle -> Swamp -> Volcano -> Wasteland -> Classic */
    ok &= e.option_world == BIOME_CLASSIC && e.option_mode == MAP_MODE_FLAG && e.option_weather == 0;
    click(62, 70);
    ok &= e.msel == 0 && e.option_weather == 0;
    click(62, 175);
    key(SDLK_ESCAPE);
    ok &= g.biome == BIOME_CLASSIC && !g.map.has_weather && g.map.weather == WEATHER_CLEAR;
    printf("editor world and weather controls: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_soundtrack(void)
{
    int ok;
    game_init(&g, 77, BIOME_WINTER);
    mapfile_save(&g.map, g.bases, BIOME_WINTER, "Winter music", buf, sizeof buf);
    editor_open(&e, &g, buf, NULL, 0, 77, BIOME_WINTER);
    key(SDLK_ESCAPE); click(62, 70); click(62, 100);
    ok = e.option_music == 1 && g.map.music == 0;
    press(IN_MINE); click(62, 70);
    ok &= e.option_music == 0; /* Cancel leaves the map untouched. */
    click(62, 100); click(62, 175); key(SDLK_ESCAPE);
    ok &= g.map.music == 1;
    key(SDLK_c); /* Erasing terrain keeps the chosen soundtrack. */
    ok &= g.map.music == 1;
    key(SDLK_ESCAPE); click(62, 70); click(62, 115); click(62, 175);
    click(242, 119); key(SDLK_ESCAPE); /* Resize also keeps the choice. */
    ok &= g.map.music == 1;
    key(SDLK_ESCAPE); click(62, 70); click(62, 55);
    ok &= e.option_world == BIOME_DESERT && e.option_music == 0;
    click(62, 175); key(SDLK_ESCAPE);
    ok &= g.biome == BIOME_DESERT && g.map.music == 0;
    printf("editor soundtrack choices: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_return_and_jump(void)
{
    int ok, tool, x, y, view_x, view_y, left = SDL_BUTTON(SDL_BUTTON_LEFT);
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
    key(SDLK_TAB);                         /* Roads, so an accidental paint would change the draft. */
    tool = e.tool;
    key(SDLK_F7);
    ok = e.checking && e.check.errors == 2 && e.check_overlay;
    press(IN_DOWN);
    ok &= e.check_row == 1 && map_issue_has_location(&g.map, &e.check.issues[1]);
    x = e.check.issues[1].x;
    y = e.check.issues[1].y;
    press(IN_LEFT);                        /* Toggle route overlay without leaving the report. */
    ok &= e.checking && !e.check_overlay;
    press(IN_RIGHT);
    ok &= e.checking && e.check_overlay;
    click(60, 199);
    ok &= e.check_overlay && !e.checking && e.cx == x && e.cy == y && e.tool == tool;
    view_x = e.view_x;
    view_y = e.view_y;
    editor_resume_test(&e, IN_DOWN | IN_FIRE | IN_MINE, 100, 100, left);
    editor_update(&e, IN_DOWN | IN_FIRE | IN_MINE, 0, 100, 100, left, 0);
    ok &= e.cx == x && e.cy == y && e.view_x == view_x && e.view_y == view_y && e.tool == tool && !e.dirty;
    editor_update(&e, 0, 0, 100, 100, 0, 0);
    press(IN_FIRE);
    ok &= e.dirty &&
          (!e.check_overlay ||
           e.check.errors == 2); /* Old routes are discarded; a fresh empty check may complete immediately. */
    g.map.arena = 1;
    key(SDLK_F7);
    ok &= e.checking && e.check.count && !map_issue_has_location(&g.map, &e.check.issues[0]);
    press(IN_FIRE);
    ok &= e.checking;
    key(SDLK_ESCAPE);
    printf("editor validation jump and test return: %s\n", ok && !e.checking ? "ok" : "FAILED");
    return ok && !e.checking;
}

static int check_custom(void)
{
    static Game battle;
    MatchSetup setup = {0};
    int i, ok, x0, y0;
    Base preserved[2];
    const char *saved;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
    ok = g.map.size == SIZE_LARGE && g.biome == BIOME_CLASSIC && g.map.custom_bases && g.map.num_st == 0 && g.map.players == 4;
    ok &= map_custom_players(SIZE_SMALL, 2, 1) == 2 &&
          map_custom_players(SIZE_MEDIUM, 2, 1) == 4 && map_custom_players(SIZE_MEDIUM, 4, 1) == 2 &&
          map_custom_players(SIZE_LARGE, 4, 1) == 6 && map_custom_players(SIZE_LARGE, 6, 1) == 4 &&
          map_custom_players(SIZE_HUGE, 8, 1) == 8;
    ok &= editor_test_map(&e) == NULL;
    key(SDLK_F7);
    ok &= e.checking && e.check.errors == 2;
    key(SDLK_ESCAPE);
    ok &= !e.checking;
    key(SDLK_ESCAPE);
    click(62, 70);                          /* Options */
    click(62, 130);                         /* Classic -> Capture the Flag */
    memcpy(preserved, g.bases, sizeof preserved);
    click(62, 115);                         /* Large -> Huge */
    click(62, 145);                         /* Huge stays at 8 */
    click(62, 175);                         /* Apply, then confirm resize */
    click(242, 119);
    key(SDLK_ESCAPE);
    ok &= g.map.size == SIZE_HUGE && g.map.players == 8 && g.map.mode == MAP_MODE_FLAG;
    ok &= !memcmp(preserved, g.bases, sizeof preserved);
    for (i = 0; i < 3; i++) key(SDLK_TAB);
    x0 = e.cx; y0 = e.cy;
    key(SDLK_F6);
    press(IN_RIGHT);
    press(IN_FIRE);
    ok &= e.cx == x0 + 4 && e.cy == y0 && !e.overview && g.map.num_st == 0;
    click(30, 206);
    click(140, 64);
    ok &= e.cx < x0 && e.cy < y0 && !e.overview && g.map.num_st == 0;
    click(90, 206);
    drag_zone(55, 55, 39, 39);          /* Resize Team 1's lower corner. */
    drag_zone(21, 21, 27, 27);          /* Move the whole area. */
    ok &= g.bases[TEAM_PLAYER].x0 == 9 && g.bases[TEAM_PLAYER].x1 < 55;
    click(20, 52);
    drag_zone(85, 85, 110, 110); /* Move preserved Team 2 into the expanded space. */
    key(SDLK_ESCAPE);
    click(327, 206);
    detail(42, "River Watch");
    detail(75, "Control the crossings.");
    detail(130, "Editor Test");
    detail(157, "maps@example.org");
    detail(172, "river-watch-next.ofpmap");
    click(52, 193);
    ok &= !e.details && !strcmp(g.map.details.contact, "maps@example.org");
    click(164, 206); click(247, 206);
    ok &= !e.show_time && e.show_weather && g.map.time == TIME_DAY;
    key(SDLK_e); key(SDLK_e); key(SDLK_e);    /* Garage */
    e.cx = 75; e.cy = 77; press(IN_FIRE);    /* Outside both areas */
    ok &= g.map.num_st == 0;
    for (i = 0; i < 4; i++) { e.cx = 10 + 7 * i; e.cy = 13; press(IN_FIRE); }
    e.cx = 40; e.cy = 32; press(IN_FIRE);    /* Already at the team's limit */
    ok &= map_custom_count(&g.map, TEAM_PLAYER, ST_GARAGE) == 4 && editor_test_map(&e) == NULL;
    for (i = 0; i < 4; i++) { e.cx = 112 + 7 * i; e.cy = 121; press(IN_FIRE); }
    key(SDLK_e);                            /* Flag base */
    e.cx = 123; e.cy = 130; press(IN_FIRE);
    ok &= map_custom_count(&g.map, TEAM_ENEMY, ST_FLAGHOUSE) == 1;
    key(SDLK_ESCAPE);
    click(62, 70);
    click(62, 130);                         /* Flag -> Conquest */
    click(62, 175);
    ok &= g.map.mode == MAP_MODE_FLAG;      /* Existing flag blocks the mode change */
    key(SDLK_ESCAPE); key(SDLK_ESCAPE);
    key(SDLK_DELETE);
    key(SDLK_ESCAPE);
    click(62, 70); click(62, 130); click(62, 175); key(SDLK_ESCAPE);
    ok &= g.map.mode == MAP_MODE_CONQUEST;
    for (i = 0; i < 16; i++) key(SDLK_e);    /* MG nest (no flag tool in Conquest) */
    e.cx = 76; e.cy = 76; press(IN_FIRE);
    ok &= map_custom_count(&g.map, TEAM_INDEPENDENT, ST_T_MG) == 1;
    saved = editor_test_map(&e);
    if (!saved) return 0;
    snprintf(buf, sizeof buf, "%s", saved);
    setup.seed = 77;
    setup.versus = 1;
    setup.players = 8;
    setup.weather = WEATHER_STORM;           /* Classic artwork stays clear with a host override. */
    for (i = 0; i < 8; i++) setup.team[i] = i / 4;
    ok &= match_start(&battle, &setup, buf) == 0;
    ok &= battle.num_tanks == 8 && (battle.extras & EXTRA_CONQUEST) && battle.weather == WEATHER_CLEAR &&
          battle.bases[0].num_garages == 4 && battle.bases[1].num_garages == 4;
    ok &= map_custom_count(&battle.map, TEAM_INDEPENDENT, ST_T_MG) == 1 &&
          !strcmp(battle.map.details.description, "Control the crossings.") &&
          !strcmp(battle.map.details.author, "Editor Test") &&
          !strcmp(battle.map.details.contact, "maps@example.org") &&
          strstr(buf, "\nname=River Watch\n") != NULL;
    for (i = TEAM_PLAYER; i <= TEAM_ENEMY; i++) {
        const InputBits inputs[MAX_TANKS] = {0};
        int j, tick, target = i == TEAM_PLAYER ? 0 : 4;
        int turret, armor;
        if (match_start(&battle, &setup, buf) != 0) return 0;
        turret = battle.map.sid[76][76] - 1;
        if (turret < 0 || battle.map.st[turret].team != TEAM_INDEPENDENT) return 0;
        for (j = 0; j < battle.num_tanks; j++) battle.tanks[j].active = j == target;
        battle.tanks[target].x = FX(76 * TILE_SIZE + TILE_SIZE / 2);
        battle.tanks[target].y = FX(76 * TILE_SIZE + TILE_SIZE / 2 - 48);
        battle.tanks[target].respawn = 0;
        armor = battle.tanks[target].armor;
        for (tick = 0; tick < 60; tick++) game_tick(&battle, inputs);
        ok &= battle.tanks[target].armor < armor;
    }
    if (editor_save(&e) == 0) {
        char *file = maps_read(e.path);
        ok &= file && strstr(file, "\nsize=huge\n") && strstr(file, "\nplayers=8\n") && strstr(file, "\nmodes=conquest\n");
        free(file);
    } else ok = 0;
    {
        char *garage = strstr(buf, "struct=garage player 10 13");
        if (!garage) return 0;
        memcpy(garage + strlen("struct=garage "), "enemy ", 6);
        ok &= match_start(&battle, &setup, buf) != 0;
    }
    printf("custom areas, overview, flags, and 8-player garages: %s\n", ok ? "ok" : "FAILED");
    return ok;
}
static int garages(void) { int k, n = 0; for (k = 0; k < g.map.num_st; k++) n += g.map.st[k].type == ST_GARAGE; return n; }
static int check_surfaces(void)
{
    int ok=1;
    editor_open(&e,&g,NULL,NULL,0,77,BIOME_CLASSIC);
    g.biome=BIOME_WINTER;g.map.mode=MAP_MODE_FLAG;
    click(366,35);click(366,35);click(366,35);click(366,35); /* return to Ground */
    key(SDLK_PAGEDOWN);e.cx=40;e.cy=40;press(IN_FIRE);ok &= g.map.type[40][40]==TILE_WATER;
    key(SDLK_PAGEDOWN);e.cx=44;e.cy=44;press(IN_FIRE);ok &= g.map.type[44][44]==TILE_SHALLOW;
    key(SDLK_PAGEDOWN);key(SDLK_PAGEDOWN);   /* (past the Shore brush) */
    e.cx=41;e.cy=40;press(IN_FIRE);ok &= g.map.type[40][41]==TILE_ICE;
    g.biome=BIOME_MOON;
    click(366,35);click(366,35);click(366,35);click(366,35);
    key(SDLK_PAGEDOWN);e.cx=42;e.cy=40;press(IN_FIRE);ok &= g.map.type[40][42]==TILE_CRATER;
    g.biome=BIOME_DESERT;
    click(366,35); /* Roads */
    key(SDLK_PAGEDOWN);key(SDLK_PAGEDOWN);e.cx=43;e.cy=40;press(IN_FIRE);ok &= g.map.type[40][43]==TILE_OIL;
    printf("World-filtered editor surfaces: %s\n",ok?"ok":"FAILED");return ok;
}

static void editor_shot(const char *name) {
    const char *directory = getenv("OFP_EDITOR_SHOTS");
    if (!directory)
        return;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO))
        exit(2);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 384, 216, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *renderer = surface ? SDL_CreateSoftwareRenderer(surface) : NULL;
    if (!renderer)
        exit(2);
    Theme theme = {0};
    Style styles[STYLE_MAX] = {{0}};
    if (theme_load(renderer, &theme, "default"))
        exit(2);
    int n = styles_load(renderer, styles, STYLE_MAX), selected = 0;
    if (!n)
        exit(2);
    for (int i = 0; i < n; i++)
        if (styles[i].biome == g.biome) {
            selected = i;
            break;
        }
    if (render_init(renderer) || ui_init(renderer))
        exit(2);
    ui_set_theme(&theme);
    ui_set_logical(renderer, 384, 216, 0);
    Tank saved_camera = g.tanks[0];
    g.tanks[0].x = g.tanks[0].prev_x = FX(e.cx * TILE_SIZE + 8);
    g.tanks[0].y = g.tanks[0].prev_y = FX(e.cy * TILE_SIZE + 8);
    editor_draw(renderer, &theme, &styles[selected], &e);
    g.tanks[0] = saved_camera;
    SDL_RenderPresent(renderer);
    char path[1200];
    snprintf(path, sizeof path, "%s/%s.bmp", directory, name);
    if (SDL_SaveBMP(surface, path))
        exit(2);
    ui_shutdown();
    render_shutdown();
    styles_free(styles, n);
    theme_free(&theme);
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
}

static int check_editing_tools(void) {
    int ok = 1;
    static Map before;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_DESERT);
    key(SDLK_ESCAPE);
    click(62, 130);
    click(62, 145);
    click(62, 55);
    click(242, 119);
    ok &= !e.menu && g.map.custom_bases && g.map.mode == MAP_MODE_FLAG &&
          map_custom_count(&g.map, 0, ST_GARAGE) == 2 && map_custom_count(&g.map, 1, ST_GARAGE) == 2;
    key(SDLK_u);
    ok &= !g.map.num_st && !e.dirty;
    key(SDLK_r);
    ok &= map_custom_count(&g.map, 0, ST_GARAGE) == 2;
    key(SDLK_TAB);
    e.cx = 60;
    e.cy = 45;
    editor_update(&e, IN_FIRE, 0, -1, -1, 0, 0);
    e.cx = 61;
    editor_update(&e, IN_FIRE, 0, -1, -1, 0, 0);
    editor_update(&e, 0, 0, -1, -1, 0, 0);
    ok &= g.map.type[45][60] == TILE_ROAD && g.map.type[45][61] == TILE_ROAD;
    key(SDLK_u);
    ok &= g.map.type[45][60] == TILE_SAND && g.map.type[45][61] == TILE_SAND;
    key(SDLK_r);
    at(60, 45, SDLK_m);
    at(61, 46, SDLK_m);
    key(SDLK_v);
    ok &= e.paste;
    e.cx = 0;
    e.cy = 40;
    key(0);
    before = g.map;
    key(SDLK_RETURN);
    ok &= e.paste && !memcmp(&before, &g.map, sizeof before);
    e.cx = 70;
    e.cy = 50;
    key(0);
    editor_shot("paste-preview");
    key(SDLK_RETURN);
    ok &= !e.paste && g.map.type[50][70] == TILE_ROAD;
    key(SDLK_u);
    ok &= g.map.type[50][70] == TILE_SAND;
    key(SDLK_ESCAPE);
    click(62, 130);
    click(62, 130);
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    ok &= e.symmetry == 1 && !e.menu;
    e.cx = 20;
    e.cy = 45;
    press(IN_FIRE);
    ok &= g.map.type[45][20] == TILE_ROAD && g.map.type[45][g.map.w - 21] == TILE_ROAD;
    key(SDLK_u);
    ok &= g.map.type[45][20] == TILE_SAND && g.map.type[45][g.map.w - 21] == TILE_SAND;
    key(SDLK_ESCAPE);
    click(62, 145);
    editor_shot("bot-tests");
    ok &= e.bot_open;
    before = g.map;
    press(IN_FIRE);
    key(0);
    key(0);
    press(IN_DOWN);
    press(IN_DOWN);
    press(IN_DOWN);
    press(IN_FIRE);
    key(SDLK_ESCAPE);
    ok &= !e.bot_open && !memcmp(&before, &g.map, sizeof before);
    printf(
        "editing tools: template, stroke undo, atomic preview, symmetry and cancellable snapshot test: %s\n",
        ok ? "ok" : "FAILED");
    return ok;
}

static void more_tools(int row) {
    key(SDLK_ESCAPE);
    click(62, 130);
    click(62, 160);
    click(62, 55 + row * 15);
}
static void start_shape(int kind) {
    key(SDLK_ESCAPE);
    click(62, 130);
    click(62, 160);
    click(62, 145);
    click(62, 55 + kind * 15);
}
static int new_tools_test(void) {
    int ok = 1;
    char error[64];
    static Map before;
    g.biome = BIOME_DESERT;
    ok &= !map_edit_template(&g, MAP_MODE_CONQUEST, 4, SIZE_LARGE, error);
    map_place_structure(&g.map, ST_BUNKER, 55, 55, TEAM_ENEMY);
    ok &= mapfile_save(&g.map, g.bases, BIOME_DESERT, "Editor Tools", buf, sizeof buf) > 0;
    editor_open(&e, &g, buf, NULL, 0, 77, BIOME_DESERT);
    key(SDLK_TAB);
    e.cx = 45;
    e.cy = 45;
    start_shape(0);
    ok &= e.shape_stage == 1;
    e.cx = 45;
    e.cy = 45;
    press(IN_FIRE);
    e.cx = 50;
    key(0);
    editor_shot("shape-line");
    press(IN_FIRE);
    ok &= !e.shape_stage && g.map.type[45][48] == TILE_ROAD;
    key(SDLK_u);
    ok &= g.map.type[45][48] == TILE_SAND;
    key(SDLK_r);
    e.cx = 45;
    e.cy = 50;
    start_shape(1);
    e.cx = 45;
    e.cy = 50;
    press(IN_FIRE);
    e.cx = 50;
    e.cy = 54;
    key(0);
    press(IN_FIRE);
    ok &= g.map.type[50][48] == TILE_ROAD && g.map.type[52][48] == TILE_SAND;
    key(SDLK_u);
    ok &= g.map.type[50][48] == TILE_SAND;
    e.cx = 70;
    e.cy = 50;
    start_shape(2);
    e.cx = 70;
    e.cy = 50;
    press(IN_FIRE);
    e.cx = 74;
    key(0);
    press(IN_FIRE);
    ok &= g.map.type[50][74] == TILE_ROAD && g.map.type[46][70] == TILE_ROAD;
    key(SDLK_u);
    at(55, 55, SDLK_m);
    at(56, 56, SDLK_m);
    more_tools(2);
    ok &= e.paste && e.paste_move;
    e.cx = 60;
    e.cy = 55;
    key(0);
    before = g.map;
    editor_shot("building-move-preview");
    key(SDLK_ESCAPE);
    ok &= !e.paste && !memcmp(&before, &g.map, sizeof before);
    more_tools(2);
    e.cx = 60;
    e.cy = 55;
    key(0);
    press(IN_FIRE);
    ok &= !g.map.sid[55][55] && g.map.sid[55][60];
    key(SDLK_u);
    ok &= g.map.sid[55][55] && !g.map.sid[55][60];
    at(55, 55, SDLK_m);
    at(56, 56, SDLK_m);
    more_tools(3);
    e.cx = 60;
    e.cy = 55;
    key(0);
    press(IN_FIRE);
    ok &= g.map.sid[55][55] && g.map.sid[55][60];
    key(SDLK_u);
    at(55, 55, SDLK_m);
    at(56, 56, SDLK_m);
    more_tools(1);
    ok &= e.paste && !g.map.sid[55][55];
    press(IN_MINE);
    key(SDLK_u);
    ok &= g.map.sid[55][55];
    at(55, 55, SDLK_m);
    at(56, 56, SDLK_m);
    more_tools(4);
    ok &= !g.map.sid[55][55];
    key(SDLK_u);
    at(45, 45, SDLK_m);
    at(50, 45, SDLK_m);
    key(SDLK_e);
    more_tools(5);
    ok &= g.map.type[45][48] == TILE_RUBBLE;
    key(SDLK_u);
    ok &= g.map.type[45][48] == TILE_ROAD;
    key(SDLK_ESCAPE);
    click(62, 70);
    click(62, 115);
    click(62, 175);
    editor_shot("resize-expand");
    click(242, 119);
    key(SDLK_ESCAPE);
    ok &= g.map.size == SIZE_HUGE && g.map.sid[55][55] && g.map.type[45][48] == TILE_ROAD;
    key(SDLK_ESCAPE);
    click(62, 70);
    click(62, 115);
    click(62, 175);
    editor_shot("resize-crop");
    before = g.map;
    click(242, 119);
    ok &= e.confirm && !memcmp(&before, &g.map, sizeof before);
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    key(SDLK_u);
    ok &= g.map.size == SIZE_LARGE;
    ok &= !editor_save(&e);
    key(SDLK_ESCAPE);
    click(62, 145);
    press(IN_FIRE);
    for (int i = 0; i < 5000 && !editor_playtest_step(&e, 64); i++) {}
    for (int i = 0; i < 4; i++)
        press(IN_DOWN);
    press(IN_FIRE);
    press(IN_DOWN);
    press(IN_DOWN);
    press(IN_FIRE);
    ok &= strstr(e.msg, "BASELINE A KEPT") != NULL;
    e.bot_row = 0;
    press(IN_FIRE);
    ok &= e.heatmap && !e.heat_stale;
    editor_shot("compare-baseline");
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    key(SDLK_TAB);
    e.cx = 70;
    e.cy = 50;
    press(IN_FIRE);
    ok &= e.dirty && e.heat_stale;
    ok &= !editor_save(&e);
    key(SDLK_ESCAPE);
    click(62, 145);
    press(IN_FIRE);
    for (int i = 0; i < 5000 && !editor_playtest_step(&e, 64); i++) {}
    for (int i = 0; i < 4; i++)
        press(IN_DOWN);
    press(IN_FIRE);
    editor_shot("compare-results");
    e.bot_row = 3;
    press(IN_FIRE);
    ok &= strstr(e.msg, "REPORT SAVED") != NULL;
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    printf("new editor tools: visual shapes, atomic selection operations, resize preservation and paired "
           "saved comparisons: %s\n",
           ok ? "ok" : "FAILED");
    return ok;
}
static void file_choice(int row) {
    key(SDLK_ESCAPE);
    click(62, 55);
    click(62, 55 + 15 * row);
}
static void library_name(const char *name) {
    while (e.library_name[0])
        key(SDLK_BACKSPACE);
    editor_text(&e, name);
    press(IN_FIRE);
}
#define EDITOR_CHECK(expr)                                                                                   \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            fprintf(stderr, "editor library check failed at line %d: %s\n", __LINE__, #expr);                \
            ok = 0;                                                                                          \
        }                                                                                                    \
    } while (0)
static int library_and_navigation_test(void) {
    int ok = 1;
    EditorLibraryEntry entries[EDITOR_LIBRARY_MAX];
    for (int kind = 1; kind <= 2; kind++) {
        int n = editor_library_list(maps_editor_dir(), kind, entries);
        for (int i = 0; i < n; i++)
            editor_library_delete(maps_editor_dir(), &entries[i]);
    }
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_DESERT);
    key(SDLK_TAB);
    start_shape(3);
    e.cx = 70;
    e.cy = 60;
    press(IN_FIRE);
    e.cx = 74;
    e.cy = 64;
    key(0);
    editor_shot("filled-rectangle");
    press(IN_FIRE);
    EDITOR_CHECK(g.map.type[62][72] == TILE_ROAD);
    key(SDLK_u);
    EDITOR_CHECK(g.map.type[62][72] == TILE_SAND);
    key(SDLK_r);
    e.cx = 72;
    e.cy = 62;
    key(SDLK_i);
    EDITOR_CHECK(e.tool == 1);
    map_place_structure(&g.map, ST_BUNKER, 55, 55, TEAM_ENEMY);
    e.cx = 55;
    e.cy = 55;
    key(SDLK_i);
    EDITOR_CHECK(e.tool != 1 && e.category == 3);
    at(55, 55, SDLK_m);
    at(56, 56, SDLK_m);
    file_choice(5);
    EDITOR_CHECK(e.library == EDITOR_PREFAB);
    press(IN_LEFT);
    EDITOR_CHECK(e.naming == 1);
    library_name("Bridge guard");
    EDITOR_CHECK(!e.naming && e.library_count == 1);
    editor_shot("prefab-library");
    key(SDLK_ESCAPE);
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_DESERT);
    file_choice(5);
    press(IN_FIRE);
    EDITOR_CHECK(e.paste && !e.library);
    e.cx = 70;
    e.cy = 70;
    press(IN_FIRE);
    EDITOR_CHECK(g.map.sid[70][70] != 0);
    key(SDLK_u);
    EDITOR_CHECK(!g.map.sid[70][70]);

    g.map.type[80][80] = TILE_ROAD;
    file_choice(4);
    EDITOR_CHECK(e.library == EDITOR_VERSION);
    press(IN_LEFT);
    library_name("Before river");
    EDITOR_CHECK(e.library_count == 1);
    editor_shot("named-versions");
    key(SDLK_ESCAPE);
    map_set(&g.map, 80, 80, TILE_WATER);
    map_set(&g.map, 81, 80, TILE_RUBBLE);
    file_choice(4);
    key(SDLK_d);
    EDITOR_CHECK(e.diff && !e.library);
    at(80, 80, SDLK_m); at(80, 80, SDLK_m);
    key(SDLK_SLASH); editor_text(&e, "restore version area"); key(SDLK_RETURN);
    EDITOR_CHECK(g.map.type[80][80] == TILE_ROAD && g.map.type[80][81] == TILE_RUBBLE);
    key(SDLK_u);
    EDITOR_CHECK(g.map.type[80][80] == TILE_WATER && g.map.type[80][81] == TILE_RUBBLE);
    at(80, 80, SDLK_DELETE);
    file_choice(4);
    press(IN_FIRE);
    EDITOR_CHECK(e.library_confirm == 2);
    press(IN_LEFT);
    press(IN_FIRE);
    EDITOR_CHECK(!e.library && e.dirty && !e.path[0] && g.map.type[80][80] == TILE_ROAD);
    file_choice(2);
    EDITOR_CHECK(e.naming == 3);
    library_name("Independent map");
    char original[1024], copy[1024], sidecar[1100];
    snprintf(original, sizeof original, "%s", e.path);
    EDITOR_CHECK(e.user && !e.dirty);
    snprintf(sidecar, sizeof sidecar, "%s.origin", original);
    maps_write(sidecar, "original identity");
    snprintf(sidecar, sizeof sidecar, "%s.private", original);
    maps_write(sidecar, "private identity");
    file_choice(2);
    library_name("Independent map");
    snprintf(copy, sizeof copy, "%s", e.path);
    EDITOR_CHECK(strcmp(copy, original) != 0);
    snprintf(sidecar, sizeof sidecar, "%s.origin", copy);
    FILE *f = fopen(sidecar, "rb");
    EDITOR_CHECK(!f);
    if (f)
        fclose(f);
    snprintf(sidecar, sizeof sidecar, "%s.private", copy);
    f = fopen(sidecar, "rb");
    EDITOR_CHECK(!f);
    if (f)
        fclose(f);
    snprintf(sidecar, sizeof sidecar, "%s.origin", original);
    char *identity = maps_read(sidecar);
    EDITOR_CHECK(identity && !strcmp(identity, "original identity"));
    free(identity);
    remove(sidecar);
    snprintf(sidecar, sizeof sidecar, "%s.private", original);
    remove(sidecar);
    file_choice(2);
    while (e.library_name[0])
        key(SDLK_BACKSPACE);
    press(IN_FIRE);
    EDITOR_CHECK(e.naming == 3 && !strcmp(e.path, copy));
    key(SDLK_ESCAPE);
    file_choice(3);
    EDITOR_CHECK(e.library == 3 && e.library_count >= 2);
    editor_shot("recent-maps");
    key(SDLK_ESCAPE);
    /* Same centre tile must be hit at every zoom; navigation must not paint. */
    key(SDLK_EQUALS);
    EDITOR_CHECK(e.zoom == 2);
    key(SDLK_h);
    EDITOR_CHECK(e.grid);
    editor_update(&e, 0, 0, 145, 99, 0, 0);
    int x = e.cx, y = e.cy;
    editor_shot("zoom-200-grid");
    key(SDLK_MINUS);
    EDITOR_CHECK(e.zoom == 0);
    editor_update(&e, 0, 0, 144, 99, 0, 0);
    EDITOR_CHECK(abs(e.cx - x) <= 1 && abs(e.cy - y) <= 1);
    key(SDLK_MINUS);
    EDITOR_CHECK(e.zoom == 1);
    editor_shot("zoom-50-grid");
    int count = g.map.num_st, tool = e.tool;
    click(330, 177);
    EDITOR_CHECK(g.map.num_st == count && e.tool == tool && e.cx == (330 - 314) * g.map.w / 40 &&
                 e.cy == (177 - 155) * g.map.h / 40);
    key(SDLK_EQUALS);
    EDITOR_CHECK(e.zoom == 0);
    remove(copy);
    remove(original);
    for (int kind = 1; kind <= 2; kind++) {
        int n = editor_library_list(maps_editor_dir(), kind, entries);
        for (int i = 0; i < n; i++)
            editor_library_delete(maps_editor_dir(), &entries[i]);
    }
    printf("editor prefabs, versions, separate copies, recent maps, filled tools and zoom: %s\n",
           ok ? "ok" : "FAILED");
    return ok;
}

#undef EDITOR_CHECK

static int inspector_test(void) {
    int ok = 1;
    char error[64];
    static Map before;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_DESERT);
    ok &= !map_edit_template(&g, MAP_MODE_FLAG, 4, SIZE_LARGE, error);
    MapObjectInfo info;
    int garage = map_object_at(&g.map, 7, 8);
    e.cx = 8;
    e.cy = 9;
    before = g.map;
    key(SDLK_F3);
    ok &= e.inspector && e.inspect_index == garage;
    editor_shot("inspector-garage");
    /* All edit shortcuts and painting gestures are read-only in this view. */
    key(SDLK_DELETE);
    key(SDLK_g);
    key(SDLK_c);
    key(SDLK_b);
    key(SDLK_k);
    key(SDLK_p);
    key(SDLK_u);
    press(IN_FIRE);
    press(IN_RIGHT);
    press(IN_FIRE);
    editor_update(&e, 0, 0, 145, 99, SDL_BUTTON(SDL_BUTTON_LEFT), 0);
    editor_update(&e, 0, 0, 150, 105, SDL_BUTTON(SDL_BUTTON_LEFT), 0);
    editor_update(&e, 0, 0, 150, 105, 0, 0);
    editor_update(&e, 0, 0, 145, 99, SDL_BUTTON(SDL_BUTTON_RIGHT), 0);
    editor_update(&e, 0, 0, 145, 99, 0, 0);
    ok &= !memcmp(&before, &g.map, sizeof before) && !e.dirty;
    press(IN_MINE);
    ok &= !e.inspector && !memcmp(&before, &g.map, sizeof before);
    /* Menu entry works with a controller; selecting a drivable floor identifies the full building. */
    e.cx = 8;
    e.cy = 9;
    key(SDLK_ESCAPE);
    click(62, 130);
    click(62, 160);
    click(62, 160);
    ok &= e.inspector && e.inspect_index == garage && e.cx == 8 && e.cy == 9;
    map_set(&g.map, 8, 11, TILE_WALL);
    before = g.map;
    key(0);
    ok &= map_object_inspect(&g.map, garage, &info) && info.exit_blocked;
    editor_shot("inspector-blocked-exit");
    key(SDLK_EQUALS);
    ok &= e.zoom == 2;
    editor_shot("inspector-200");
    key(SDLK_MINUS);
    key(SDLK_MINUS);
    ok &= e.zoom == 1;
    editor_shot("inspector-50");
    ok &= !memcmp(&before, &g.map, sizeof before);
    /* Renderer and hit test share the zoom camera, even when selecting another building. */
    int gun = map_place_structure(&g.map, ST_T_ROCKET, 55, 55, TEAM_INDEPENDENT);
    e.cx = 55;
    e.cy = 55;
    editor_scroll(&e, 0, 0);
    press(IN_FIRE);
    ok &= e.inspect_index == gun;
    editor_shot("inspector-rocket");
    int mx = 145, my = 99;
    click(mx, my);
    ok &= e.inspect_index == gun;
    int tool = e.tool;
    click(330, 177);
    ok &= e.tool == tool && e.inspector;
    press(IN_FIRE);
    ok &= e.inspect_index == map_object_at(&g.map, e.cx, e.cy);
    key(SDLK_F3);
    ok &= !e.inspector;
    e.cx = 45;
    e.cy = 45;
    key(SDLK_F3);
    press(IN_FIRE);
    ok &= e.inspect_index == -1;
    editor_shot("inspector-empty");
    key(SDLK_ESCAPE);
    ok &= !e.inspector;
    before = g.map;
    key(ED_KEY_MENU);
    for (int i = 0; i < 5; i++)
        press(IN_DOWN);
    press(IN_FIRE);
    for (int i = 0; i < 7; i++)
        press(IN_DOWN);
    press(IN_FIRE);
    for (int i = 0; i < 7; i++)
        press(IN_DOWN);
    press(IN_FIRE);
    ok &= e.inspector;
    press(IN_MINE);
    ok &= !e.inspector && !memcmp(&before, &g.map, sizeof before);
    printf("editor object inspector: selection, readonly controls, exit markers and all zoom levels: %s\n",
           ok ? "ok" : "FAILED");
    return ok;
}
/* Menu rows are 15 px apart from y 52; these click a row's middle. */
#define MENU_X_FOR_TEST 42
static int row_y(int row) { return 52 + row * 15 + 5; }
static void menu_path(const int *rows, int n) { key(SDLK_ESCAPE); for (int i = 0; i < n; i++) click(62, row_y(rows[i])); }
static int feature_round_test(void)
{
    int ok = 1, x, y;
    editor_open(&e, &g, NULL, NULL, 0, 91, BIOME_CLASSIC);
    /* Fill: F and the Draw Shapes menu both use the shared, bounded fill; one undo step each */
    for (y = 40; y <= 50; y++)
        for (x = 50; x <= 60; x++) map_set(&g.map, x, y, (x == 50 || y == 40 || x == 60 || y == 50) ? TILE_WALL : TILE_SAND);
    map_set(&g.map, 70, 70, TILE_ROAD);
    at(70, 70, SDLK_i);                                  /* eyedropper: the road tool */
    at(55, 45, SDLK_f);
    ok &= g.map.type[45][55] == TILE_ROAD && g.map.type[41][51] == TILE_ROAD && g.map.type[45][50] == TILE_WALL &&
          strstr(e.msg, "FILLED 81") != NULL;
    key(SDLK_u);
    ok &= g.map.type[45][55] == TILE_SAND && g.map.type[41][51] == TILE_SAND;
    { static const int fill_rows[] = {5, 7, 6, 5}; menu_path(fill_rows, 4); }   /* Tools > More > Shapes > Fill Area */
    ok &= !e.menu && e.shape_stage == 3;
    e.cx = 52; e.cy = 42; key(0);                        /* the live preview: the pocket, valid */
    ok &= e.shape_valid == 1;
    press(IN_FIRE);
    ok &= g.map.type[48][58] == TILE_ROAD && e.shape_stage == 0;
    printf("editor fill (F key, menu, preview, undo): %s\n", ok ? "ok" : "FAILED");
    /* Turret coverage: Canvas View cycles off / camp tanks / fortress tanks */
    {
        int before = ok;
        for (y = 60; y < 70; y++) for (x = 20; x < 40; x++) map_set(&g.map, x, y, TILE_SAND);
        map_place_structure(&g.map, ST_T_CANNON, 25, 64, TEAM_ENEMY);
        static const int view_rows[] = {5, 7, 6, 7, 3};  /* ... > Shapes > Canvas View > Turret Coverage */
        menu_path(view_rows, 5);
        key(0);
        ok &= e.coverage == 1 && strstr(e.msg, "REACH CAMP TANKS") != NULL;
        click(62, row_y(3));
        key(0);
        ok &= e.coverage == 2 && strstr(e.msg, "REACH FORTRESS TANKS") != NULL;
        click(62, row_y(3));
        ok &= e.coverage == 0;
        key(SDLK_ESCAPE); key(SDLK_ESCAPE);
        printf("editor turret coverage overlay: %s\n", ok == before ? "ok" : "FAILED");
    }
    /* Test & Validate: your side, bots with and against you, their level; fitted to the map */
    {
        int before = ok;
        MatchSetup ms;
        const char *text;
        static const int test_rows[] = {3};
        game_init(&g, 77, BIOME_DESERT);                 /* (a playable map: camps with their garages) */
        mapfile_save(&g.map, g.bases, BIOME_DESERT, "Test options", buf, sizeof buf);
        editor_open(&e, &g, buf, NULL, 0, 77, BIOME_DESERT);
        menu_path(test_rows, 1);
        ok &= e.menu != 0;
        click(62, row_y(2));                             /* play as: fortress */
        click(62, row_y(3)); click(62, row_y(3));        /* bots with you: 2 */
        click(62, row_y(4));                             /* bots against you: 2 */
        click(62, row_y(5));                             /* level: normal -> hard */
        text = editor_test_map(&e);
        ok &= text && editor_test_setup(&e, text, &ms) == 0;
        ok &= ms.players == 5 && ms.team[0] == TEAM_ENEMY && !ms.bot[0] && ms.bot[1] == AI_HARD &&
              ms.team[1] == TEAM_ENEMY && ms.team[2] == TEAM_ENEMY && ms.team[3] == TEAM_PLAYER && ms.team[4] == TEAM_PLAYER;
        for (int k = 0; k < 5; k++) click(62, row_y(3));   /* 7 with you: more than the fortress's garages hold */
        text = editor_test_map(&e);
        ok &= text && editor_test_setup(&e, text, &ms) == 0;
        {
            int mine = 0, room[2];
            for (int k = 0; k < ms.players; k++) mine += ms.team[k] == TEAM_ENEMY;
            match_room_sides(&ms, text, room);
            ok &= mine == room[TEAM_ENEMY] && ms.players == mine + 2;
        }
        click(62, row_y(2));                             /* back to the defaults: camp, 0 with, 1 against, normal */
        click(62, row_y(3));
        for (int k = 0; k < 7; k++) click(62, row_y(4));
        click(62, row_y(5)); click(62, row_y(5));
        text = editor_test_map(&e);
        ok &= text && editor_test_setup(&e, text, &ms) == 0 && ms.players == 2 && ms.team[0] == TEAM_PLAYER &&
              ms.team[1] == TEAM_ENEMY && ms.bot[1] == AI_NORMAL;
        ok &= click(62, row_y(1)) == ED_PLAY_HERE;       /* test from the cursor, from this menu */
        printf("editor test-run options: %s\n", ok == before ? "ok" : "FAILED");
    }
    /* Random map: amounts and symmetry; the same seed and settings rebuild the same map */
    {
        int before = ok, water = 0, k;
        uint32_t seed;
        static Map first;
        static const int random_rows[] = {0, 6};         /* File > Random Map */
        editor_open(&e, &g, NULL, NULL, 0, 5, BIOME_JUNGLE);
        menu_path(random_rows, 2);
        for (k = 0; k < 13; k++) click(62, row_y(2));    /* water 100% -> 200% -> 25% + shores ... 200% + shores -> 0% */
        click(62, row_y(7));                             /* symmetry on */
        click(62, row_y(0));                             /* generate (a clean map: no question) */
        for (y = 0; y < g.map.h; y++) for (x = 0; x < g.map.w; x++) water += g.map.type[y][x] == TILE_WATER;
        ok &= water == 0 && strstr(e.msg, "RANDOM MAP, SEED") != NULL && e.dirty;
        {
            int mirrored = 1;
            for (y = 40; y < 60; y++)
                for (x = 40; x < 60; x++) {
                    int t = g.map.type[y][x], u = g.map.type[g.map.h - 1 - y][g.map.w - 1 - x];
                    if (t != u && t != TILE_BUILDING && u != TILE_BUILDING && t != TILE_FLOOR && u != TILE_FLOOR) mirrored = 0;
                }
            ok &= mirrored;
        }
        seed = e.seed;
        first = g.map;
        ok &= !e.menu;                                   /* (the new map in view) */
        key(SDLK_g);                                     /* edited: G asks first */
        ok &= e.confirm == SDLK_g;
        click(MENU_X_FOR_TEST + 200, 120);               /* CONTINUE */
        ok &= e.seed != seed && memcmp(&first, &g.map, sizeof first);
        menu_path(random_rows, 2);
        e.seed = seed;
        click(62, row_y(1));                             /* the seed: build it (edited: confirm first) */
        ok &= e.confirm != 0;
        click(MENU_X_FOR_TEST + 200, 120);               /* CONTINUE */
        ok &= e.seed == seed && !memcmp(&first, &g.map, sizeof first);
        for (k = 0; k < 4; k++) click(62, row_y(2));     /* back to the defaults: 100%, no symmetry */
        click(62, row_y(7));
        key(SDLK_ESCAPE); key(SDLK_ESCAPE);
        printf("editor random map controls (amounts, symmetry, seed rebuild): %s\n", ok == before ? "ok" : "FAILED");
    }
    /* Triggers: add one, draw its zone, change what and when, pick a place, type a message, save, undo, delete */
    {
        int before = ok, k;
        static const int trig_rows[] = {4};
        game_init(&g, 77, BIOME_DESERT);
        mapfile_save(&g.map, g.bases, BIOME_DESERT, "Events", buf, sizeof buf);
        editor_open(&e, &g, buf, NULL, 0, 77, BIOME_DESERT);
        menu_path(trig_rows, 1);                         /* the main menu's TRIGGERS */
        ok &= e.trig_open == 1 && !e.menu;
        click(50, 140);                                  /* ADD A TRIGGER: a message after 10 s, then its page */
        ok &= g.map.num_triggers == 1 && e.trig_open == 2 && g.map.triggers[0].cond == TRIG_TIME &&
              g.map.triggers[0].cval == 10 && g.map.triggers[0].act == TRIGA_MESSAGE;
        press(IN_RIGHT);                                 /* WHEN: a side enters a zone (zone 1, not drawn yet) */
        {
            char text[40]; int tx, ty;
            ok &= g.map.triggers[0].cond == TRIG_ENTER && g.map.triggers[0].cval == 1 &&
                  map_trigger_problem(&g.map, g.biome, 0, text, &tx, &ty) && strstr(text, "ZONE ISN'T SET");
        }
        press(IN_MINE);                                  /* back to the list, then ZONES */
        click(50, 152);
        ok &= e.trig_open == 3;
        click(50, 40);                                   /* zone 1: draw it */
        ok &= e.trig_pick == 2 && !e.trig_open;
        e.cx = 30; e.cy = 30; press(IN_FIRE);
        ok &= e.trig_pick == 3;
        e.cx = 35; e.cy = 34; press(IN_FIRE);
        ok &= !e.trig_pick && e.trig_open == 3 && g.map.zones[0].used && g.map.zones[0].x == 30 && g.map.zones[0].y == 30 &&
              g.map.zones[0].w == 6 && g.map.zones[0].h == 5;
        click(50, 52);                                   /* zone 2: start, then cancel with Esc */
        ok &= e.trig_pick == 2;
        key(SDLK_ESCAPE);
        ok &= !e.trig_pick && e.trig_open == 3 && !g.map.zones[1].used;
        press(IN_MINE);
        click(50, 40);                                   /* trigger 1 again: build, at a picked place */
        ok &= e.trig_open == 2;
        click(50, 36 + 4 * 14 + 3);                      /* DO: message -> destroy (Fire steps forward) */
        click(50, 36 + 4 * 14 + 3); click(50, 36 + 4 * 14 + 3);   /* -> destroy zone -> build */
        ok &= g.map.triggers[0].act == TRIGA_BUILD && g.map.triggers[0].aval == ST_T_CANNON;
        click(50, 36 + 7 * 14 + 3);                      /* AT: pick it on the map */
        ok &= e.trig_pick == 1 && !e.trig_open;
        e.cx = 40; e.cy = 41; press(IN_FIRE);
        ok &= e.trig_open == 2 && g.map.triggers[0].ax == 40 && g.map.triggers[0].ay == 41;
        /* a second trigger: a message, typed */
        press(IN_MINE);
        click(50, 140);                                  /* ADD again (the action rows stay put below the list) */
        ok &= g.map.num_triggers == 2 && e.trig_open == 2 && e.trig_edit == 1;
        click(50, 36 + 6 * 14 + 3);                      /* TEXT */
        ok &= e.trig_text_edit;
        for (k = 0; k < 40; k++) key(SDLK_BACKSPACE);
        editor_text(&e, "Bridge is out!");
        key(SDLK_RETURN);
        ok &= !e.trig_text_edit && !strcmp(g.map.triggers[1].text, "Bridge is out!");
        press(IN_MINE); press(IN_MINE);                  /* back to the list, closed */
        ok &= !e.trig_open;
        if (editor_save(&e) != 0) ok = 0;
        else {
            FILE *f = fopen(e.path, "rb");
            size_t n2 = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
            if (f) fclose(f);
            buf[n2] = 0;
            ok &= strstr(buf, "\nzone=1 30 30 6 5\n") && strstr(buf, "\ntrigger=enter 1 any -> build cannon fortress 40 41\n") &&
                  strstr(buf, "\ntrigger=time 10 -> message any Bridge is out!\n");
            remove(e.path);
        }
        key(SDLK_u);                                     /* undo: the message as it was */
        ok &= strcmp(g.map.triggers[1].text, "Bridge is out!") != 0;
        key(SDLK_r);
        menu_path(trig_rows, 1);
        key(SDLK_DELETE);                                /* the first trigger, removed */
        ok &= g.map.num_triggers == 1 && g.map.triggers[0].act == TRIGA_MESSAGE;
        press(IN_MINE);
        key(SDLK_u);
        ok &= g.map.num_triggers == 2 && g.map.triggers[0].act == TRIGA_BUILD;
        printf("editor triggers (zones, fields, picking, text, save, undo, delete): %s\n", ok == before ? "ok" : "FAILED");
    }
    return ok;
}

/* Water: the Shore brush (deep water, a shallow ring the brush's half wide, rock left alone, one undo),
 * and Options > Deep Water, applied and saved as the map's water= line */
static int check_water(void)
{
    int ok = 1, x, y, k;
    static const int options_row[] = {1};
    char text[MAPFILE_MAX];
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;                          /* (the original's mode: no shallow water) */
    for (y = 50; y <= 70; y++) for (x = 50; x <= 70; x++) map_set(&g.map, x, y, TILE_SAND);
    map_set(&g.map, 63, 60, TILE_ROCK);
    click(366, 35); click(366, 35); click(366, 35); click(366, 35);   /* (round to Ground) */
    for (k = 0; k < 3; k++) key(SDLK_PAGEDOWN);          /* sand, water, shallow, shore */
    e.brush = 3; e.cx = 60; e.cy = 60;
    press(IN_FIRE);
    ok &= g.map.type[59][59] == TILE_WATER && g.map.type[61][61] == TILE_WATER && g.map.type[60][60] == TILE_WATER;
    ok &= g.map.type[60][57] == TILE_SHALLOW && g.map.type[58][60] == TILE_SHALLOW && g.map.type[62][62] == TILE_SHALLOW;
    ok &= g.map.type[60][63] == TILE_ROCK;               /* (rock: not shore) */
    ok &= g.map.type[60][64] == TILE_SAND && g.map.type[57][57] == TILE_SAND;   /* (2 wide, the corners round) */
    key(SDLK_u);
    ok &= g.map.type[60][60] == TILE_SAND && g.map.type[60][57] == TILE_SAND;
    menu_path(options_row, 1);
    ok &= e.menu && e.option_bridges_fixed == 0;
    click(62, row_y(7));                                 /* Bridges: stay broken */
    ok &= e.option_bridges_fixed == 1 && !g.map.bridges_fixed;   /* (not until Apply) */
    click(62, row_y(8));                                 /* Apply */
    ok &= g.map.bridges_fixed && e.dirty;
    ok &= mapfile_save_draft(&g.map, g.bases, (Biome)g.biome, "Water", text, sizeof text) && strstr(text, "\nbridges=fixed");
    key(SDLK_ESCAPE);                                    /* (Apply leaves the main menu open) */
    key(SDLK_u);
    ok &= !g.map.bridges_fixed;                          /* (undone with the rest) */
    printf("editor water: shore brush and bridges option: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

/* the command palette and long menus: / and a few letters reach any row or tool; Options scrolls to its Back */
static int check_palette(void)
{
    int ok = 1, zoom, k;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    key(SDLK_SLASH); editor_text(&e, "/");               /* (the / itself is not searched for) */
    ok &= e.palette && !e.palette_query[0];
    editor_text(&e, "shore");
    key(SDLK_RETURN);
    ok &= !e.palette && !e.menu && e.msg[0] && !strcmp(e.msg, "SHORE");
    zoom = e.zoom;
    key(SDLK_SLASH); editor_text(&e, "zoom in"); key(SDLK_RETURN);
    ok &= e.zoom > zoom;                                  /* a command: run */
    key(SDLK_SLASH); editor_text(&e, "options bridges"); key(SDLK_RETURN);
    ok &= e.menu == 3 && e.msel == 7 && e.option_world == g.biome;   /* a value: Options open there, loaded */
    key(SDLK_ESCAPE); key(SDLK_ESCAPE);
    key(SDLK_SLASH); editor_text(&e, "qqzz"); key(SDLK_RETURN);
    ok &= e.palette;                                      /* (nothing found: stays open) */
    key(SDLK_BACKSPACE); key(SDLK_BACKSPACE); key(SDLK_BACKSPACE); key(SDLK_BACKSPACE);
    ok &= !e.palette_query[0];
    key(SDLK_ESCAPE);
    ok &= !e.palette && !e.menu;
    key(SDLK_ESCAPE); click(62, 70);                      /* Options: down past Apply to its Back */
    for (k = 0; k < 9; k++) press(IN_DOWN);
    ok &= e.msel == 9;
    press(IN_FIRE);
    ok &= e.menu == 1;                                    /* (back in the main menu) */
    key(SDLK_ESCAPE);
    printf("editor command palette and scrolling menus: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

/* the Path brush (road on land, a bridge over deep water, the ford left), the Smooth brush, the Bridge tool */
static int check_path_smooth(void)
{
    int ok = 1, x, y, k, road = 0, bridge = 0;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    for (y = 50; y <= 80; y++) for (x = 50; x <= 80; x++) map_set(&g.map, x, y, TILE_SAND);
    for (y = 50; y <= 80; y++) { map_set(&g.map, 64, y, TILE_SHALLOW); map_set(&g.map, 65, y, TILE_WATER); map_set(&g.map, 66, y, TILE_WATER); }
    map_set(&g.map, 56, 60, TILE_ROCK);
    key(SDLK_SLASH); editor_text(&e, "path"); key(SDLK_RETURN);
    ok &= !strcmp(e.msg, "PATH");
    e.brush = 1; e.cx = 55; e.cy = 60; press(IN_FIRE);   /* from here ... */
    ok &= e.shape_stage == ED_TERRAIN_DRAFT;
    at(62, 60, 0); press(IN_FIRE);
    terrain_mouse(62, 60, SDL_BUTTON(SDL_BUTTON_LEFT));
    terrain_mouse(62, 61, SDL_BUTTON(SDL_BUTTON_LEFT));
    terrain_mouse(62, 61, 0);
    at(75, 64, 0);
    ok &= e.waypoint_count == 2 && e.waypoints[1].y == 61 && g.map.type[64][75] == TILE_SAND;
    key(SDLK_RETURN);
    ok &= e.shape_stage == 0 && strstr(e.msg, "ROAD LAID") != NULL;
    for (y = 58; y <= 66; y++) for (x = 54; x <= 76; x++) { road += g.map.type[y][x] == TILE_ROAD; bridge += g.map.type[y][x] == TILE_BRIDGE; }
    ok &= g.map.type[60][55] == TILE_ROAD && g.map.type[60][56] == TILE_ROAD;   /* (through the rock) */
    ok &= bridge >= 2 && bridge <= 4 && road >= 20;
    {   /* four ways joined: every road tile (but the ends) has two road or bridge neighbours along the way */
        int lonely = 0;
        for (y = 58; y <= 66; y++) for (x = 55; x <= 75; x++) {
            int t = g.map.type[y][x], n = 0;
            if (t != TILE_ROAD && t != TILE_BRIDGE) continue;
            n += map_get(&g.map, x + 1, y) == TILE_ROAD || map_get(&g.map, x + 1, y) == TILE_BRIDGE || map_get(&g.map, x + 1, y) == TILE_SHALLOW;
            n += map_get(&g.map, x - 1, y) == TILE_ROAD || map_get(&g.map, x - 1, y) == TILE_BRIDGE || map_get(&g.map, x - 1, y) == TILE_SHALLOW;
            n += map_get(&g.map, x, y + 1) == TILE_ROAD || map_get(&g.map, x, y + 1) == TILE_BRIDGE;
            n += map_get(&g.map, x, y - 1) == TILE_ROAD || map_get(&g.map, x, y - 1) == TILE_BRIDGE;
            lonely += n == 0;
        }
        ok &= !lonely;
    }
    for (y = 58; y <= 66; y++) ok &= g.map.type[y][64] == TILE_SHALLOW;   /* (the ford: as it was) */
    key(SDLK_u);
    ok &= g.map.type[60][55] == TILE_SAND && g.map.type[60][56] == TILE_ROCK;   /* (one undo) */
    /* Smooth: a lone rock in sand goes, a sand hole in a rock field fills */
    for (y = 68; y <= 76; y++) for (x = 68; x <= 76; x++) map_set(&g.map, x, y, x >= 72 ? TILE_ROCK : TILE_SAND);
    map_set(&g.map, 69, 70, TILE_ROCK); map_set(&g.map, 74, 72, TILE_SAND);
    key(SDLK_SLASH); editor_text(&e, "smooth"); key(SDLK_RETURN);
    e.brush = 3; e.cx = 71; e.cy = 71; press(IN_FIRE);
    ok &= g.map.type[70][69] == TILE_SAND && g.map.type[72][74] == TILE_ROCK && e.dirty;
    ok &= g.map.type[71][72] == TILE_ROCK && g.map.type[71][71] == TILE_SAND;   /* (a straight edge stays) */
    /* Bridge: over water only */
    key(SDLK_SLASH); editor_text(&e, "tool bridge"); key(SDLK_RETURN);
    e.brush = 1; e.cx = 65; e.cy = 52; press(IN_FIRE);
    e.cx = 60; e.cy = 52; press(IN_FIRE);
    ok &= g.map.type[52][65] == TILE_BRIDGE && g.map.type[52][60] == TILE_SAND;
    for (k = 0; k < 2; k++) key(SDLK_u);
    printf("editor path, smooth and bridge tools: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_river(void)
{
    int ok = 1;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    for (int y = 48; y <= 75; y++)
        for (int x = 48; x <= 75; x++)
            map_set(&g.map, x, y, TILE_SAND);
    key(SDLK_SLASH); editor_text(&e, "river"); key(SDLK_RETURN);
    ok &= !strcmp(e.msg, "RIVER");
    at(52, 54, SDLK_2); press(IN_FIRE);
    at(65, 54, 0); press(IN_FIRE);
    at(65, 65, 0);
    ok &= e.shape_valid && g.map.type[54][62] == TILE_SAND;
    key(SDLK_RETURN);
    ok &= g.map.type[54][62] == TILE_WATER && g.map.type[53][62] == TILE_WATER &&
          g.map.type[52][62] == TILE_SHALLOW && g.map.type[63][65] == TILE_WATER;
    key(SDLK_u);
    ok &= g.map.type[54][62] == TILE_SAND && g.map.type[52][62] == TILE_SAND &&
          g.map.type[63][65] == TILE_SAND;
    key(SDLK_r);
    ok &= g.map.type[63][65] == TILE_WATER;
    key(SDLK_u);
    map_set(&g.map, 61, 54, TILE_WALL);
    key(SDLK_SLASH); editor_text(&e, "river"); key(SDLK_RETURN);
    at(52, 54, SDLK_1); press(IN_FIRE);
    at(65, 54, 0); key(SDLK_RETURN);
    ok &= e.shape_stage && !e.shape_valid && g.map.type[54][61] == TILE_WALL &&
          g.map.type[54][52] == TILE_SAND;
    at(52, 62, 0); press(IN_FIRE);
    key(SDLK_BACKSPACE);
    at(52, 54, 0);
    editor_update(&e, IN_MINE, SDLK_m, -1, -1, 0, 0);
    key(0);
    at(52, 53, 0); press(IN_FIRE);
    key(SDLK_b);
    at(52, 62, 0); key(SDLK_RETURN);
    ok &= !e.shape_stage && g.map.type[58][52] == TILE_WATER && g.map.type[58][53] == TILE_SAND;
    at(61, 54, 0); press(IN_FIRE);
    editor_update(&e, IN_MINE, 0, -1, -1, 0, 0);
    editor_update(&e, IN_MINE, 0, -1, -1, 0, 0);
    key(0);
    ok &= !e.shape_stage && g.map.type[54][61] == TILE_WALL;
    printf("editor river preview, protection, width, banks and history: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_river_crossings(void)
{
    int ok = 1;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    for (int y = 55; y <= 65; y++)
        for (int x = 50; x <= 70; x++)
            map_set(&g.map, x, y, x == 55 || x == 60 || x == 65 ? TILE_ROAD : TILE_SAND);
    key(SDLK_SLASH); editor_text(&e, "river"); key(SDLK_RETURN);
    at(52, 60, SDLK_2); press(IN_FIRE);
    at(68, 60, 0);
    ok &= e.shape_valid && editor_river_crossings(&e);
    key(SDLK_p);                              /* all crossings default to fords */
    key(SDLK_t); key(SDLK_t);                  /* first crossing: bridge */
    key(SDLK_c); key(SDLK_c); key(SDLK_t);     /* third crossing: gap */
    ok &= e.river_choice_count == 2 && g.map.type[60][60] == TILE_ROAD;
    for (int i = 0; i < 80; i++) key(0);
    key(SDLK_RETURN);
    ok &= g.map.type[60][55] == TILE_BRIDGE && g.map.type[59][55] == TILE_BRIDGE &&
          g.map.type[60][60] == TILE_SHALLOW && g.map.type[59][60] == TILE_SHALLOW &&
          g.map.type[60][65] == TILE_WATER && g.map.type[59][65] == TILE_WATER &&
          g.map.type[58][65] == TILE_ROAD && g.map.type[61][55] == TILE_ROAD;
    key(SDLK_u);
    ok &= g.map.type[60][55] == TILE_ROAD && g.map.type[60][60] == TILE_ROAD &&
          g.map.type[60][65] == TILE_ROAD;
    key(SDLK_r);
    ok &= g.map.type[60][55] == TILE_BRIDGE && g.map.type[60][60] == TILE_SHALLOW;
    printf("river crossing choices, preview, and atomic undo: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_river_route_warning(void)
{
    int ok = 1;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    map_fill(&g.map, TILE_SAND);
    g.map.arena = 1;
    g.map.num_spawns = 2;
    g.map.spawn_tx[0] = 30; g.map.spawn_ty[0] = 60;
    g.map.spawn_tx[1] = 90; g.map.spawn_ty[1] = 60;
    for (int y = 1; y < g.map.h - 1; y++)
        map_set(&g.map, 63, y, y == 60 ? TILE_ROAD : TILE_WATER);
    key(SDLK_SLASH); editor_text(&e, "river"); key(SDLK_RETURN);
    at(63, 58, 0); press(IN_FIRE);
    at(63, 62, 0);
    key(SDLK_t); key(SDLK_t);
    key(SDLK_RETURN);
    ok &= e.shape_stage == ED_TERRAIN_DRAFT && strstr(e.msg, "WAIT");
    for (int i = 0; i < 80; i++) key(0);
    key(SDLK_RETURN);
    ok &= e.river_warn_confirm && g.map.type[60][63] == TILE_ROAD;
    key(SDLK_RETURN);
    ok &= !e.shape_stage && g.map.type[60][63] == TILE_WATER;
    key(SDLK_u);
    ok &= g.map.type[60][63] == TILE_ROAD;
    printf("river gap warning and confirmation: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_bridge_template(void)
{
    int ok = 1;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    for (int y = 55; y <= 67; y++)
        for (int x = 55; x <= 70; x++)
            map_set(&g.map, x, y, x >= 61 && x <= 64 ? TILE_WATER : TILE_SAND);
    key(SDLK_SLASH); editor_text(&e, "bridge template"); key(SDLK_RETURN);
    at(60, 60, SDLK_2); press(IN_FIRE);
    at(65, 62, 0); key(SDLK_RETURN);
    ok &= e.shape_stage == ED_TERRAIN_DRAFT && !e.shape_valid && g.map.type[60][61] == TILE_WATER;
    at(65, 60, 0);
    ok &= e.shape_valid && g.map.type[60][61] == TILE_WATER;
    key(SDLK_RETURN);
    ok &= g.map.type[60][61] == TILE_BRIDGE && g.map.type[61][64] == TILE_BRIDGE &&
          g.map.type[60][60] == TILE_ROAD && g.map.type[61][65] == TILE_ROAD &&
          g.map.type[62][63] == TILE_WATER;
    key(SDLK_u);
    ok &= g.map.type[60][61] == TILE_WATER && g.map.type[61][65] == TILE_SAND;
    key(SDLK_SLASH); editor_text(&e, "bridge template"); key(SDLK_RETURN);
    at(60, 60, SDLK_1); press(IN_FIRE);
    key(SDLK_b); key(SDLK_t);
    at(65, 60, 0); press(IN_FIRE);
    ok &= g.map.type[60][61] == TILE_WRECK && g.map.type[60][60] == TILE_SAND &&
          g.map.type[61][61] == TILE_WATER;
    key(SDLK_u);
    key(SDLK_SLASH); editor_text(&e, "bridge template"); key(SDLK_RETURN);
    terrain_mouse(60, 60, SDL_BUTTON(SDL_BUTTON_LEFT));
    terrain_mouse(65, 60, SDL_BUTTON(SDL_BUTTON_LEFT));
    ok &= e.shape_valid && g.map.type[60][61] == TILE_WATER;
    terrain_mouse(65, 60, 0);
    ok &= e.shape_stage == 0 && g.map.type[60][61] == TILE_WRECK;
    printf("editor bridge template width, preview, wrecks, approaches and undo: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_scatter(void)
{
    int ok = 1;
    static Map before, after;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    for (int y = 54; y <= 66; y++)
        for (int x = 54; x <= 66; x++)
            map_set(&g.map, x, y, TILE_SAND);
    map_set(&g.map, 60, 60, TILE_ROAD);
    map_set(&g.map, 57, 57, TILE_BRIDGE);
    ok &= map_place_structure(&g.map, ST_TOWER, 63, 60, TEAM_PLAYER) >= 0;
    g.map.num_spawns = 1;
    g.map.spawn_tx[0] = 57;
    g.map.spawn_ty[0] = 60;
    key(SDLK_SLASH); editor_text(&e, "scatter"); key(SDLK_RETURN);
    at(60, 60, SDLK_3);
    key(SDLK_t);
    key(SDLK_b); key(SDLK_b);
    editor_update(&e, IN_MINE, SDLK_m, -1, -1, 0, 0);
    editor_update(&e, IN_MINE, 0, -1, -1, 0, 0);
    key(0);
    before = g.map;
    key(0);
    ok &= !memcmp(&before, &g.map, sizeof before);
    press(IN_FIRE);
    after = g.map;
    ok &= g.map.type[57][60] == TILE_ROCK && g.map.type[63][63] == TILE_ROCK &&
          g.map.type[59][60] == TILE_SAND && g.map.type[60][60] == TILE_ROAD &&
          g.map.type[57][57] == TILE_BRIDGE && g.map.sid[60][63] && g.map.type[60][57] == TILE_SAND;
    key(SDLK_u);
    ok &= !memcmp(before.type, g.map.type, sizeof before.type);
    key(SDLK_r);
    ok &= !memcmp(after.type, g.map.type, sizeof after.type);
    printf("editor scatter settings, preview, protections and undo: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static void editor_command(const char *query)
{
    key(SDLK_SLASH);
    editor_text(&e, query);
    key(SDLK_RETURN);
}

static int check_area_tools(void)
{
    int ok = 1;
    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    g.map.mode = MAP_MODE_FLAG;
    int tower = map_place_structure(&g.map, ST_TOWER, 51, 50, TEAM_ENEMY);
    map_set(&g.map, 50, 50, TILE_ROAD);
    editor_command("terrain only");
    ok &= e.terrain_only;
    at(50, 50, SDLK_m); at(51, 50, SDLK_m);
    key(SDLK_v);
    at(60, 60, 0); press(IN_FIRE);
    ok &= g.map.type[60][60] == TILE_ROAD && !g.map.sid[60][61] && g.map.sid[50][51] == tower + 1;
    key(SDLK_u);
    ok &= g.map.type[60][60] == TILE_SAND;
    at(51, 50, SDLK_m); at(50, 50, SDLK_m);
    editor_command("tool shallow");
    editor_command("replace terrain with tool");
    ok &= g.map.type[50][50] == TILE_SHALLOW && g.map.sid[50][51] == tower + 1;
    key(SDLK_u);
    ok &= g.map.type[50][50] == TILE_ROAD;
    g.map.arena = 1;
    g.map.num_spawns = 2;
    g.map.spawn_tx[0] = 30; g.map.spawn_ty[0] = 40;
    g.map.spawn_tx[1] = 90; g.map.spawn_ty[1] = 90;
    for (int y = 1; y < g.map.h - 1; y++) map_set(&g.map, 63, y, y == 60 ? TILE_BRIDGE : TILE_WATER);
    at(63, 60, 0);
    editor_command("bridge out at cursor");
    for (int i = 0; i < 1000 && e.bridge_pending; i++) key(0);
    ok &= e.bridge_report && !e.bridge_pending && g.map.type[60][63] == TILE_BRIDGE;
    key(SDLK_RETURN);
    ok &= !e.bridge_report && e.cx == 30 && e.cy == 40;
    editor_command("spawn reachability");
    ok &= e.reach_overlay;
    for (int i = 0; i < 20; i++) key(0);
    key(SDLK_ESCAPE);
    ok &= !e.reach_overlay;
    editor_command("lock ground layer");
    ok &= (e.layer_locks & MAP_LAYER_GROUND) != 0;
    editor_command("lock zones layer");
    ok &= (e.layer_locks & MAP_LAYER_ZONES) == 0;
    printf("editor terrain selection and bridge-out report: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_campaign_links(void)
{
    static MapEntry maps[3];
    char error[96], output[MAPFILE_MAX], base[MAPFILE_MAX];
    int empty = 0, ok = 1;
    game_init(&g, 300, BIOME_DESERT);
    if (!mapfile_save(&g.map, g.bases, BIOME_DESERT, "Mission", base, sizeof base)) return 0;
    const char *body = strchr(base, '\n') + 1;
    snprintf(maps[0].name, sizeof maps[0].name, "First mission");
    snprintf(maps[1].name, sizeof maps[1].name, "Second mission");
    snprintf(maps[0].path, sizeof maps[0].path, "%.960scampaign-first.ofpmap", maps_user_dir());
    snprintf(maps[1].path, sizeof maps[1].path, "%.960scampaign-second.ofpmap", maps_user_dir());
    snprintf(output, sizeof output, "OFPMAP 1\ndescription=Secure the flag\nnext_map=campaign-second.ofpmap\n%s", body);
    ok &= !maps_write(maps[0].path, output) && !maps_write(maps[1].path, base);
    ok &= !maps_campaign_validate(maps, 2, 0, &empty, error) && empty == 1;
    snprintf(output, sizeof output, "OFPMAP 1\nnext_map=campaign-first.ofpmap\n%s", body);
    ok &= !maps_write(maps[1].path, output);
    ok &= maps_campaign_validate(maps, 2, 0, &empty, error) < 0 && strstr(error, "LOOP");
    ok &= maps_campaign_validate(maps, 1, 0, &empty, error) < 0 && strstr(error, "MISSING");
    snprintf(maps[2].path, sizeof maps[2].path, "other/campaign-second.ofpmap");
    ok &= maps_campaign_next(maps, 3, 0, "campaign-second.ofpmap") == 1;
    ok &= maps_campaign_next(maps, 3, -1, "campaign-second.ofpmap") == CAMPAIGN_AMBIGUOUS;
    ok &= maps_campaign_next(maps, 3, 0, "../campaign-second.ofpmap") == CAMPAIGN_BAD_LINK;
    remove(maps[0].path); remove(maps[1].path);
    printf("campaign links, loops, missing and ambiguous maps, and blank briefings: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_campaign_branches(void)
{
    static MapEntry maps[4];
    static char base[MAPFILE_MAX], text[MAPFILE_MAX];
    const char *names[] = {"branch-start.ofpmap", "branch-win.ofpmap", "branch-loss.ofpmap", "branch-end.ofpmap"};
    char error[96];
    int ok = 1, empty;
    game_init(&g, 300, BIOME_DESERT);
    if (!mapfile_save(&g.map, g.bases, BIOME_DESERT, "Mission", base, sizeof base)) return 0;
    const char *body = strchr(base, '\n') + 1;
    for (int i = 0; i < 4; i++) {
        snprintf(maps[i].path, sizeof maps[i].path, "%.960s%s", maps_user_dir(), names[i]);
        snprintf(maps[i].name, sizeof maps[i].name, "Mission %d", i + 1);
    }
    snprintf(text, sizeof text, "OFPMAP 1\ndescription=Branching\nnext_map=%s\nnext_loss=%s\n"
             "next_objective=1 %s\ntrigger=time 10 -> message any Objective met\n%s",
             names[1], names[2], names[3], body);
    ok &= !maps_write(maps[0].path, text);
    ok &= !mapfile_load(&g.map, g.bases, NULL, NULL, 0, text, 300);
    uint8_t fired[MAP_TRIGGERS] = {0};
    ok &= !strcmp(maps_campaign_branch(&g.map, fired, 1), names[1]);
    ok &= !strcmp(maps_campaign_branch(&g.map, fired, 0), names[2]);
    fired[0] = 1;
    ok &= !strcmp(maps_campaign_branch(&g.map, fired, 0), names[3]) &&
          !strcmp(maps_campaign_branch(&g.map, fired, 1), names[3]);
    snprintf(text, sizeof text, "OFPMAP 1\nnext_map=%s\n%s", names[3], body);
    ok &= !maps_write(maps[1].path, text) && !maps_write(maps[2].path, text) &&
          !maps_write(maps[3].path, base);
    ok &= !maps_campaign_validate(maps, 4, 0, &empty, error) && empty == 3;
    snprintf(text, sizeof text, "OFPMAP 1\nnext_loss=%s\n%s", names[0], body);
    ok &= !maps_write(maps[2].path, text);
    ok &= maps_campaign_validate(maps, 4, 0, &empty, error) < 0 && strstr(error, "LOOP");
    ok &= maps_campaign_validate(maps, 2, 0, &empty, error) < 0 && strstr(error, "MISSING");
    snprintf(text, sizeof text, "OFPMAP 1\nnext_objective=2 %s\n%s", names[3], body);
    ok &= !maps_write(maps[0].path, text);
    ok &= maps_campaign_validate(maps, 4, 0, &empty, error) < 0 && strstr(error, "INVALID OBJECTIVE");
    snprintf(text, sizeof text, "OFPMAP 1\nnext_objective=1 %s\n"
             "trigger=enter 1 any -> message any Objective met\n%s", names[3], body);
    ok &= !maps_write(maps[0].path, text);
    ok &= maps_campaign_validate(maps, 4, 0, &empty, error) < 0 && strstr(error, "CANNOT BE REACHED");
    for (int i = 0; i < 4; i++) remove(maps[i].path);

    editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_JUNGLE);
    editor_command("campaign branches");
    ok &= e.details == 2;
    detail(84, names[2]);
    detail(122, "12 branch-end.ofpmap");
    key(SDLK_ESCAPE);
    ok &= !strcmp(g.map.details.next_loss, names[2]);
    map_campaign_trigger_removed(&g.map.details, 2);
    ok &= !strcmp(g.map.details.next_objective, "11 branch-end.ofpmap");
    if (mapfile_save_draft(&g.map, g.bases, BIOME_JUNGLE, "Branches", text, sizeof text)) {
        ok &= strstr(text, "next_loss=branch-loss.ofpmap") && strstr(text, "next_objective=11 branch-end.ofpmap");
    } else ok = 0;
    map_campaign_trigger_removed(&g.map.details, 11);
    ok &= !g.map.details.next_objective[0];
    printf("campaign outcome branches, convergent links, validation and map fields: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

static int check_campaign_progress(void)
{
    static MapEntry maps[3], shuffled[3];
    CampaignProgress p = {.first = 0, .next = 2, .count = 2, .route = {0, 1}}, read;
    const char *names[] = {"progress-raid-a.ofpmap", "progress-raid-b.ofpmap", "progress-raid-c.ofpmap"};
    for (int i = 0; i < 3; i++)
        snprintf(maps[i].path, sizeof maps[i].path, "%.960s%s", maps_user_dir(), names[i]);
    int ok = !maps_campaign_save(maps, 3, &p) && !maps_campaign_load(maps, 3, 0, &read) &&
             read.next == 2 && read.count == 2 && read.route[0] == 0 && read.route[1] == 1;
    shuffled[0] = maps[2]; shuffled[1] = maps[0]; shuffled[2] = maps[1];
    ok &= !maps_campaign_load(shuffled, 3, 1, &read) && read.next == 0 &&
          read.route[0] == 1 && read.route[1] == 2;
    p.next = 1;
    ok &= maps_campaign_save(maps, 3, &p) != 0;
    ok &= !maps_campaign_load(maps, 3, 0, &read) && read.next == 2;
    p.next = -1; p.route[p.count++] = 2;
    ok &= !maps_campaign_save(maps, 3, &p) && !maps_campaign_load(maps, 3, 0, &read) &&
          read.next == -1 && read.count == 3;
    printf("campaign progress checkpoints, branch history and reordered maps: %s\n", ok ? "ok" : "FAILED");
    return ok;
}

int main(void) {
    int surfaces_ok=check_surfaces();
    surfaces_ok &= check_campaign_links();
    surfaces_ok &= check_campaign_branches();
    surfaces_ok &= check_campaign_progress();
    surfaces_ok &= check_path_smooth();
    surfaces_ok &= check_river();
    surfaces_ok &= check_river_crossings();
    surfaces_ok &= check_river_route_warning();
    surfaces_ok &= check_bridge_template();
    surfaces_ok &= check_scatter();
    surfaces_ok &= check_area_tools();
    surfaces_ok &= check_palette();
    surfaces_ok &= check_water();
    int ok = 1, k; FILE *f; size_t n;
    ok &= check_trackpad();
    ok &= check_weather();
    ok &= check_soundtrack();
    ok &= check_return_and_jump();
    ok &= check_custom();
    game_init(&g, 77, BIOME_DESERT);
    mapfile_save(&g.map, g.bases, BIOME_DESERT, "Legacy test", buf, sizeof buf);
    editor_open(&e, &g, buf, NULL, 0, 77, BIOME_DESERT);
    at(40, 40, SDLK_p); at(64, 64, SDLK_p); at(88, 88, SDLK_p); at(100, 30, SDLK_p);
    printf("P at four places: %d points (three at most)\n", g.map.num_points); ok &= g.map.num_points == 3;
    at(40, 40, SDLK_p);
    printf("P on the first again: %d points\n", g.map.num_points); ok &= g.map.num_points == 2;
    at(40, 40, SDLK_p);
    key(SDLK_n);
    printf("N with no spawn points: arena %d (no)\n", g.map.arena); ok &= !g.map.arena;
    at(30, 50, SDLK_o); at(50, 30, SDLK_o); at(80, 98, SDLK_o); at(98, 80, SDLK_o);
    key(SDLK_n);
    printf("four spawn points, N: arena %d, %d spawns, garages %d\n", g.map.arena, g.map.num_spawns, garages()); ok &= g.map.arena && g.map.num_spawns == 4 && garages() == 0;
    for (k = 0; k < 5; k++) key(SDLK_l);
    if (editor_save(&e) != 0) { printf("SAVE FAILED\n"); return 1; }
    f = fopen(e.path, "rb"); n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f);
    printf("saved: modes line \"%s\", arena line %s, spawns line %s, points line %s\n", strstr(buf, "\nmodes=") ? "modes=annihilation,deathmatch,warlord" : "MISSING",
           strstr(buf, "\narena=yes") ? "yes" : "MISSING", strstr(buf, "\nspawns=") ? "yes" : "MISSING", strstr(buf, "\npoints=") ? "yes" : "MISSING");
    ok &= strstr(buf, "\nmodes=annihilation,deathmatch,warlord\n") && strstr(buf, "\narena=yes") && strstr(buf, "\nspawns=") && strstr(buf, "\npoints=");
    editor_open(&e, &g, buf, e.path, 1, 77, BIOME_DESERT);
    printf("opened again: modes %d, arena %d, %d spawns, %d points\n", e.modes, g.map.arena, g.map.num_spawns, g.map.num_points);
    ok &= e.modes == 5 && g.map.arena && g.map.num_spawns == 4 && g.map.num_points == 3;
    key(SDLK_n);
    printf("N again: arena %d, garages %d (camps again)\n", g.map.arena, garages()); ok &= !g.map.arena && garages() >= 6;
    {   /* a pad: B (MINE) erases; START, the map's menu: WORLD changed; B closes; the stick moves up and down */
        int b0, cy0, t0 = e.tool, k2;
        e.cx = 60; e.cy = 60;
        for (k2 = 0; k2 < 40 && g.map.type[60][60] != TILE_WALL; k2++) { e.tool = k2; editor_update(&e, IN_FIRE, 0, -1, -1, 0, 0); editor_update(&e, 0, 0, -1, -1, 0, 0); }
        printf("painted at 60,60: %s\n", g.map.type[60][60] != TILE_SAND ? "yes" : "NO");
        editor_update(&e, IN_MINE, 0, -1, -1, 0, 0); editor_update(&e, 0, 0, -1, -1, 0, 0);
        printf("B there: %s\n", g.map.type[60][60] == TILE_SAND ? "erased" : "STILL THERE"); ok &= g.map.type[60][60] == TILE_SAND;
        e.tool = t0;
        key(ED_KEY_MENU);
        printf("START: the menu %s\n", e.menu ? "open" : "CLOSED"); ok &= e.menu;
        b0 = g.biome;
        press(IN_DOWN); press(IN_FIRE);             /* Options */
        press(IN_RIGHT);                            /* World */
        click(62, 175);                              /* Apply */
        printf("WORLD, right: %d -> %d\n", b0, g.biome); ok &= g.biome != b0;
        press(IN_MINE);
        printf("B: the menu %s\n", e.menu ? "STILL OPEN" : "closed"); ok &= !e.menu;
        cy0 = e.cy;
        for (k2 = 0; k2 < 30; k2++) editor_update(&e, IN_DOWN, 0, -1, -1, 0, 0);
        editor_update(&e, 0, 0, -1, -1, 0, 0);
        printf("the stick down: the cursor %d -> %d\n", cy0, e.cy); ok &= e.cy > cy0;
    }
    {
        char prefix[1200], manual[1200], check[32]; FILE *f;
        snprintf(prefix, sizeof prefix, "%srecovery", maps_user_dir());
        snprintf(manual, sizeof manual, "%srecovery-manual-check.ofpmap", maps_user_dir());
        recovery_clear(prefix);
        f = fopen(manual, "w"); if (f) { fputs("manual-map-unchanged", f); fclose(f); }
        editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
        g.map.type[60][60] = TILE_WALL; e.dirty = 1;
        e.autosave_at = SDL_GetTicks() - 30001u; key(0);
        { int got = recovery_read(prefix, buf, sizeof buf); printf("draft written: %d (%s)\n", got, prefix); ok &= got; }
        editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
        printf("draft offered: %d\n", e.recovery_pending); ok &= e.recovery_pending;
        press(IN_FIRE);
        printf("draft restored: pending %d dirty %d path %s tile %d expected %d\n", e.recovery_pending, e.dirty, e.path, g.map.type[60][60], TILE_WALL);
        ok &= !e.recovery_pending && e.dirty && !e.path[0] && g.map.type[60][60] == TILE_WALL;
        ok &= editor_test_map(&e) == NULL; /* recovery is not permission to publish an unfinished map */
        at(60, 60, SDLK_DELETE);
        key(SDLK_u);
        ok &= e.dirty && g.map.type[60][60] == TILE_WALL;
        f = fopen(manual, "r"); check[0] = 0;
        if (f) { fgets(check, sizeof check, f); fclose(f); }
        printf("manual map: %s\n", check); ok &= !strcmp(check, "manual-map-unchanged");
        editor_open(&e, &g, NULL, NULL, 0, 77, BIOME_CLASSIC);
        press(IN_MINE);
        ok &= !e.recovery_pending && !recovery_read(prefix, buf, sizeof buf);
        remove(manual);
        printf("unfinished draft recovery and manual-map preservation: %s\n", ok ? "ok" : "FAILED");
    }
    ok &= check_editing_tools();
    ok &= new_tools_test();
    ok &= library_and_navigation_test();
    ok &= inspector_test();
    ok &= feature_round_test();
    ok &= surfaces_ok;
    printf(ok ? "editor: ok\n" : "editor: FAILED\n");
    return !ok;
}
