/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "common/endurance.h"
static Game game;
static NetClient client;
int main(int argc, char **argv)
{
    EnduranceOptions o;
    FILE *report;
    int result;
    char *end;
    long port, cycles;
    if (argc < 3 || argc > 6) {
        fprintf(stderr, "usage: ofp_endurance HOST PORT [CYCLES [REPORT.csv [NAME]]]\nPrivate auto-start server; use short matches and at least two clients.\n");
        return 2;
    }
    port = strtol(argv[2], &end, 10);
    if (*end || port < 1 || port > 65535) { fputs("Invalid port\n", stderr); return 2; }
    cycles = argc > 3 ? strtol(argv[3], &end, 10) : 10;
    if ((argc > 3 && *end) || cycles < 1 || cycles > 10000) { fputs("Invalid cycle count\n", stderr); return 2; }
    o.host = argv[1]; o.port = (uint16_t)port; o.cycles = (unsigned)cycles;
    o.name = argc > 5 ? argv[5] : "HeadlessStress"; o.password = getenv("OFP_TEST_SERVER_PASSWORD");
    o.platform = "headless"; o.timeout_ms = 35u * 60u * 1000u; o.reconnect_tick = 3 * TICK_RATE;
    report = argc > 4 ? fopen(argv[4], "w") : stdout;
    if (!report) { perror("report"); return 1; }
    result = endurance_run(&game, &client, &o, report, NULL, NULL);
    if (report != stdout && fclose(report)) result = -1;
    return result ? 1 : 0;
}
