/* SPDX-License-Identifier: MIT */
#ifndef OFP_MACOS_TRACKPAD_H
#define OFP_MACOS_TRACKPAD_H

#include <SDL.h>

typedef int (*MacOSTrackpadHandler)(void *context, int x, int y, double dx, double dy,
                                   double magnify, int pinch, int begin, int end, int buttons);
void macos_trackpad_open(SDL_Window *window, SDL_Renderer *renderer, MacOSTrackpadHandler handler);
void macos_trackpad_context(void *context);
void macos_trackpad_close(void);

#endif
