/* SPDX-License-Identifier: MIT
 * The web site's map gallery inside the game: the maps players shared, a picture of the
 * one picked, FIRE to download it into your maps (and play it). */
#ifndef OFP_SDL2_GALLERY_H
#define OFP_SDL2_GALLERY_H

#include <SDL.h>
#include "platform/sdl2/settings.h"

typedef struct {
    int  id, size, downloads, series, revision, latest, verified, update, latest_revision;
    char name[48], author[20], world[16], time[8], modes[100];
} GalleryEntry;

typedef struct {
    GalleryEntry e[120];
    int  n, sel, top, fetched, shown;    /* shown: the map in the picture (index; -1 none) */
    int loading, downloading, requested, preview_failed, list_loading;
    int page, has_more, paged, filters_open, filter_row;
    int world_filter, mode_filter, favorites_only, favs[64], nfavs;
    char search[64], search_draft[64];
    char status[96];
    char saved_path[1100];               /* the last one downloaded */
} Gallery;

enum { GAL_NOTHING, GAL_BACK, GAL_SAVED, GAL_CHANGED, GAL_SEARCH };

void gallery_restore(Gallery *g, const Settings *s);
void gallery_store(const Gallery *g, Settings *s);
void gallery_search(Gallery *g, const char *listing, const char *search);
int gallery_favorite(const Gallery *g, int id);
int gallery_fetch(Gallery *g, const char *listing_url); /* start a background fetch */
int gallery_poll(Gallery *g, const char *listing_url); /* GAL_SAVED when a download commits */
void gallery_cancel(Gallery *g);
void gallery_shutdown(void);
int  gallery_key(Gallery *gl, SDL_Scancode key, const char *listing_url);   /* GAL_* */
void gallery_draw(SDL_Renderer *r, Gallery *gl, const char *listing_url, int sw, int sh, uint32_t frame);

#endif
