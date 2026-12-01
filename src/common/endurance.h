/* SPDX-License-Identifier: MIT */
#ifndef OFP_ENDURANCE_H
#define OFP_ENDURANCE_H
#include <stdio.h>
#include "common/client.h"
#include "core/game.h"
typedef struct {
    const char *host, *name, *password, *platform;
    uint16_t port;
    unsigned cycles;
    uint32_t timeout_ms, reconnect_tick;
} EnduranceOptions;
/* Called while connecting and playing. Return nonzero to cancel. A frontend
 * draws the actual game here; a headless test can pump an in-process server. */
typedef int (*EndurancePump)(void *ctx, const Game *g, const NetClient *c,
                            unsigned cycle, unsigned long *memory, unsigned long *aux_memory);
/* Private test servers only. Owns c/g for the run; never logs credentials. */
int endurance_run(Game *g, NetClient *c, const EnduranceOptions *options,
                  FILE *report, EndurancePump pump, void *ctx);
#endif
