/* SPDX-License-Identifier: MIT
 * Map files on disk: the ones that come with the game (data/maps), the ones
 * made from your original disk (data/maps/original) and your own, saved by
 * the map editor in the settings folder (…/OpenFirePower/maps). */
#ifndef OFP_SDL2_MAPS_H
#define OFP_SDL2_MAPS_H

#include "core/world.h"

#include "common/campaign.h"

int   maps_scan(MapEntry *out, int max);               /* sorted: built-in, original, yours */
int   maps_write(const char *path, const char *text);  /* 0 = ok */
const char *maps_user_dir(void);                       /* ends in a separator; created on first use */

#endif
