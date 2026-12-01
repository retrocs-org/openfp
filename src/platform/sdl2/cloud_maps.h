/* SPDX-License-Identifier: MIT */
#ifndef OFP_CLOUD_MAPS_H
#define OFP_CLOUD_MAPS_H
#include "platform/sdl2/gallery.h"
#include <SDL.h>
void cloud_maps_frame(const uint8_t *key, const char *service, Gallery *gallery);
void cloud_maps_favorite(int id, int favorite);
int cloud_maps_open(void);
void cloud_maps_backup(const char *path);
int cloud_maps_active(void);
int cloud_maps_busy(void);
int cloud_maps_key(SDL_Keycode key, int pad); /* 1: restored copy; 2: closed */
const char *cloud_maps_restored(void);
void cloud_maps_draw(SDL_Renderer *r, int w, int h);
void cloud_maps_shutdown(void);
#endif
