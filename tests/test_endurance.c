/* SPDX-License-Identifier: MIT */
#include "common/endurance.h"
#include "common/server.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static Server server;
static Game game;
static NetClient client, helper;
static Game helper_game;
static uint32_t helper_assignment, helper_next;
static int pump(void *ctx, const Game *g, const NetClient *c, unsigned cycle,
                unsigned long *memory, unsigned long *aux)
{
    (void)ctx; (void)g; (void)c; (void)cycle;
    InputBits inputs[MAX_TANKS];
    server_step(&server);
    netc_step(&helper);
    if (helper.state == NC_LOBBY && !helper.ready) netc_ready(&helper, 1, TANK_MEDIUM);
    if (helper.state == NC_RUNNING) {
        if (helper_assignment != helper.assignment) {
            assert(match_start(&helper_game, &helper.ms, helper.map_len ? helper.map : NULL) == 0);
            helper_assignment = helper.assignment; helper_next = 0;
        }
        while (helper.mine_hi <= helper_next + (uint32_t)helper.delay + 2)
            netc_input(&helper, helper.mine_hi, 0);
        while (netc_tick(&helper, helper_next, inputs)) {
            game_tick(&helper_game, inputs); helper_next++;
            if (helper_next % NET_CHECK_EVERY == 0)
                netc_check(&helper, helper_next - 1, game_checksum(&helper_game));
        }
    }
    if (helper.state == NC_ENDED) netc_back_to_lobby(&helper);
    *memory = 0; *aux = 0;
    return 0;
}
static int cancel(void *ctx, const Game *g, const NetClient *c, unsigned cycle,
                  unsigned long *memory, unsigned long *aux)
{
    (void)ctx; (void)g; (void)c; (void)cycle; (void)memory; (void)aux;
    return 1;
}
int main(void)
{
    ServerConfig cfg;
    int sock = net_open(0);
    uint16_t port = net_port(sock);
    FILE *report = tmpfile();
    char line[512];
    int completed = 0, rejoined = 0, checkpoints = 0;
    EnduranceOptions options = { "127.0.0.1", "Stress", "", "test", port, 2, 15000, 20 };
    assert(sock >= 0 && report); net_close(sock);
    server_default_config(&cfg);
    cfg.min_players = 2; cfg.max_players = 2; cfg.countdown_ms = 50;
    cfg.fill_bots = 1; cfg.base.versus = 1; cfg.base.players = 2;
    cfg.base.seed = 1927; cfg.base.biome = BIOME_WINTER;
    cfg.base.time_limit = 3; cfg.base.camp_garages = 4;
    assert(server_open(&server, port, &cfg, NULL) == 0);
    {
        uint8_t key[32] = {1};
        assert(netc_open(&helper, "127.0.0.1", port, "Helper", "", key, TANK_MEDIUM, STEER_TANK) == 0);
    }
    assert(endurance_run(&game, &client, &options, report, pump, NULL) == 0);
    rewind(report);
    while (fgets(line, sizeof line, report)) {

        completed += strstr(line, ",completed,") != NULL;
        rejoined += strstr(line, ",rejoined,") != NULL;
        checkpoints += strstr(line, ",checkpoint,") != NULL;
    }
    assert(completed == 2 && rejoined == 2 && checkpoints >= 2);
    assert(!client.socket_open && client.map == NULL);
    assert(endurance_run(&game, &client, &options, report, cancel, NULL) == -1);
    assert(!client.socket_open && client.map == NULL);
    fclose(report); netc_close(&helper); server_close(&server);
    puts("Endurance: reconnect, official checksums, match end, repeat and cancellation passed.");
    return 0;
}
