/* SPDX-License-Identifier: MIT
 * The map editor: paint the ground, place buildings and guns for either
 * side, move the two home bases, then save the map and play it. */
#ifndef OFP_SDL2_EDITOR_H
#define OFP_SDL2_EDITOR_H

#include "common/map_edit.h"
#include "common/mapcheck.h"
#include "core/match.h"
#include "platform/sdl2/theme.h"
#include <SDL.h>

enum { ED_TERRAIN_DRAFT = 4 };

enum { ED_NOTHING, ED_QUIT, ED_SAVED, ED_PLAY, ED_SHARE, ED_CLOUD_BACKUP, ED_CLOUD_LIBRARY, ED_PLAY_HERE };   /* PLAY_HERE: from the cursor (cx, cy) */

typedef struct {
    int inspector, inspect_index;
    int zoom, grid, library, library_row, library_count, naming, library_confirm, library_yes;
    int coverage, coverage_stale;      /* turret coverage overlay: 0 off, 1 the camp's tanks, 2 the fortress's */
    /* TRIGGERS: the map's scripted events. trig_open: the panel (0 closed, 1 list, 2 one trigger, 3 zones);
     * trig_pick: choosing on the map (1 a tile, 2 a zone's first corner, 3 its second) */
    int trig_open, trig_row, trig_top, trig_edit, trig_text_edit, trig_pick, trig_pick_x, trig_pick_y, trig_pick_field;
    char trig_draft[MAP_TRIGGER_TEXT];
    char library_name[41];
    Game     *g;                     /* the map being edited lives in a game struct, for drawing */
    int       cx, cy;                /* cursor tile */
    int       tool, brush;     /* brush: 1..3 tiles across, for ground */
    int       dirty, wait_fire;
    int paste, paste_valid, paste_x, paste_y, symmetry, validation_pending, bot_open, bot_row;
    MapSelection selection;
    int terrain_only, layer_locks, reach_overlay, bridge_report, bridge_pending, bridge_row;
    MapShape shape;
    MapWaypoint waypoints[MAP_WAYPOINTS];
    int waypoint_count, waypoint_move, preview_x, preview_y, preview_width;
    int river_banks, bridge_wreck, bridge_approaches, terrain_drag;
    MapRiverCrossing river_choices[RIVER_CROSSING_LIMIT];
    int river_choice_count, river_crossing, river_preset;
    int river_check_state, river_warn_confirm;
    uint32_t river_check_due;
    int scatter_tile, scatter_density, scatter_spacing;
    int selected, shape_stage, shape_valid, shape_tile, heat_refresh, paste_move, bot_page, heatmap,
        heat_baseline, heat_stale;
    char      name[64], path[1024];  /* path: where it saves ("" = a new file in your maps folder) */
    int       user;                  /* path is in your own maps folder */
    char      msg[64];
    int       msg_t;
    uint32_t  frame, seed;
    InputBits prev;
    InputBits blocked_nav;           /* inputs to ignore until released after a transition */
    int       blocked_buttons;
    uint32_t  next_step;             /* key repeat: when the held direction moves again (ms) */
    int       mouse_tile;            /* the mouse is over the map */
    int       view_x, view_y;        /* the centre of the view, world pixels */
    double    trackpad_x, trackpad_y, trackpad_magnify;
    int       last_mx, last_my, last_buttons;
    int       drag, drag_moved;      /* right (or middle) button held: dragging the map */
    int       mark, mark_x, mark_y;  /* copying: the first corner is marked (M) */
    int       help;                  /* F1: the list of keys is showing */
    int       checking;              /* F7: the map's check is showing */
    MapCheck  check;
    int       check_row, check_scroll;
    int       check_overlay;        /* routes and selected issue, until the map changes */
    int       modes;                 /* L: the modes it's made for (ED_MODES' index; 0: it doesn't say) */
    int       menu, msel, confirm, confirm_yes, open_index;
    int       option_world, option_weather, option_time, option_music, option_size, option_mode, option_players;
    int       option_bridges_fixed;       /* Options: broken bridges stay broken (the map's bridges= line) */
    int       option_auto_mode;
    /* the command palette (/ or Ctrl+K): every menu row and tool by name */
    int       palette, palette_row;
    int       diff;                       /* the changes since a named version, over the map (Canvas View) */
    char      palette_query[32];
    int       category, first_tool;
    int       overview, overview_x, overview_y, area_team, area_keyboard;
    uint32_t autosave_at;
    int recovery_pending, recovery_choice;
    MapAreaEdit area;
    int       show_time, show_weather, details, detail_row, detail_edit;
    char      detail_draft[sizeof ((MapDetails *)0)->description];
} Editor;
#define ED_KEY_MENU SDLK_F12         /* (START on a pad: the map's menu) */
void editor_scroll(Editor *e, int dx, int dy);   /* the right stick: the cursor and view, a few tiles at a time */

/* Deltas are logical pixels and native pinch magnification. Returns whether the canvas took the gesture. */
int editor_trackpad(void *context, int mx, int my, double dx, double dy, double magnify,
                    int pinch, int begin, int end, int buttons);

/* text: an .ofpmap to edit, or NULL for an empty Large map */
void editor_open(Editor *e, Game *g, const char *text, const char *path, int user, uint32_t seed, int biome);
int editor_scatter_selected(const Editor *e);
int editor_river_crossings(const Editor *e);
int editor_playtest_step(Editor *e, unsigned ticks);
/* nav: arrows / pad; key: SDL keycode pressed this frame (0 = none);
 * mouse in logical screen coordinates, buttons as SDL_BUTTON masks, wheel steps */
int  editor_update(Editor *e, InputBits nav, int key, int mx, int my, int buttons, int wheel);
void editor_resume_test(Editor *e, InputBits nav, int mx, int my, int buttons);
const char *editor_test_map(Editor *e);  /* the current draft, serialized without saving */
/* The test run's match, from TEST & VALIDATE's choices (your side, bots with you and against you,
 * their level), fitted to the room the map has: player 0 is you. 0 = ready; -1 = the map can't start. */
int  editor_test_setup(Editor *e, const char *map_text, MatchSetup *out);
void editor_text(Editor *e, const char *text);
int  editor_save(Editor *e);         /* 0 = written; sets path to the file */
void editor_notice(Editor *e, const char *msg);   /* a message along the bottom for a while */
/* is the map playable? fills e->check (and the counts); returns the number of errors */
int  editor_check(Editor *e);
void editor_draw(SDL_Renderer *r, const Theme *t, const Style *st, Editor *e);

#endif
