/* SPDX-License-Identifier: MIT */
#import <AppKit/AppKit.h>
#include <SDL_syswm.h>
#include <math.h>
#include "platform/macos/trackpad.h"

static id monitor;
static void *active_context;

void macos_trackpad_open(SDL_Window *window, SDL_Renderer *renderer, MacOSTrackpadHandler handler)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_COCOA) return;
    __weak NSWindow *native_window = info.info.cocoa.window;
    monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel | NSEventMaskMagnify
                                                   handler:^NSEvent *(NSEvent *event) {
        NSWindow *target = native_window;
        if (!active_context || !target || event.window != target) return event;
        BOOL pinch = event.type == NSEventTypeMagnify;
        if (!pinch && !event.hasPreciseScrollingDeltas) return event;

        NSView *view = target.contentView;
        NSPoint point = [view convertPoint:event.locationInWindow fromView:nil];
        NSRect bounds = view.bounds;
        int x = (int)floor(point.x - NSMinX(bounds));
        int y = (int)floor(view.isFlipped ? point.y - NSMinY(bounds) : NSMaxY(bounds) - point.y);
        float mx, my, scale_x, scale_y;
        SDL_RenderWindowToLogical(renderer, x, y, &mx, &my);
        SDL_RenderWindowToLogical(renderer, x + 1, y + 1, &scale_x, &scale_y);
        scale_x -= mx;
        scale_y -= my;

        NSEventPhase phase = event.phase;
        int begin = (phase & NSEventPhaseBegan) != 0;
        int end = (phase & (NSEventPhaseEnded | NSEventPhaseCancelled)) != 0;
        double dx = pinch ? 0 : event.scrollingDeltaX * scale_x;
        double dy = pinch ? 0 : event.scrollingDeltaY * scale_y;
        double magnify = pinch && !end ? event.magnification : 0;
        int handled = handler(active_context, (int)floorf(mx), (int)floorf(my),
                                      dx, dy, magnify, pinch, begin, end, [NSEvent pressedMouseButtons] != 0);
        /* Prevent a canvas scroll from also stepping tools through SDL's wheel event. */
        return handled ? nil : event;
    }];
}

void macos_trackpad_context(void *context)
{
    active_context = context;
}

void macos_trackpad_close(void)
{
    if (monitor) [NSEvent removeMonitor:monitor];
    monitor = nil;
    active_context = NULL;
}
