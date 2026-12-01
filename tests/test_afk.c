/* SPDX-License-Identifier: MIT
 * Real UDP: inactivity is distinct from connection health and replay catch-up. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/client.h"
#include "server/config.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
static Server srv;
static NetClient clients[3];

static void pump(int ms)
{
    uint32_t start = net_ms();
    do {
        server_step(&srv);
        for (int i = 0; i < 3; i++) if (clients[i].socket_open) netc_step(&clients[i]);
        net_sleep(1);
    } while (net_ms() - start < (uint32_t)ms);
}
static SrvClient *pilot(int i) { return server_player_by_name(&srv, clients[i].my_name); }
static void open_game(int manual)
{
    ServerConfig cfg;
    server_default_config(&cfg);
    cfg.manual_start = manual; cfg.min_players = 2; cfg.max_players = 3;
    cfg.countdown_ms = 100; cfg.afk_lobby_ms = 10000;
    cfg.afk_match_ms = 10000; cfg.afk_warning_ms = 3000;
    cfg.base.seed = 42; cfg.fill_bots = 1;
    CHECK(!server_open(&srv, 0, &cfg, NULL));
    for (int i = 0; i < 3; i++) {
        char name[NET_NAME]; snprintf(name, sizeof name, "Pilot%d", i);
        CHECK(!netc_open(&clients[i], "127.0.0.1", net_port(srv.sock), name, "", NULL, TANK_MEDIUM, 0));
        for (int n = 0; n < 40 && !clients[i].lobby_social; n++) pump(20);
        CHECK(clients[i].state == NC_LOBBY && pilot(i));
    }
    pump(350);
}
static void close_game(void)
{
    for (int i = 0; i < 3; i++) netc_close(&clients[i]);
    server_close(&srv);
}
static void age(int i, uint32_t ms) { pilot(i)->activity_at = net_ms() - ms; }
static int warning(int i)
{
    for (int n = 0; n < 32; n++)
        if (srv.chat[n].to == clients[i].id && strstr(srv.chat[n].text, "AFK:")) return 1;
    return 0;
}
static int row_afk(int who, int row)
{
    for (int i = 0; i < clients[who].nlobby; i++)
        if (clients[who].lobby[i].id == clients[row].id) return clients[who].lobby[i].afk;
    return -1;
}
static void lobby(void)
{
    open_game(1);
    /* Identical ready keepalives cannot reset the clock or resurrect an away player. */
    netc_ready(&clients[0], 1, TANK_MEDIUM); pump(30);
    age(0, 7500); netc_ready(&clients[0], 1, TANK_MEDIUM); pump(20);
    CHECK(pilot(0)->afk_warned && !pilot(0)->afk && warning(0));
    CHECK(!warning(1));
    age(0, 11000); pump(350);
    CHECK(pilot(0)->afk && !pilot(0)->ready && row_afk(1, 0) == 1);
    CHECK(clients[1].lobby_host == clients[1].id);
    netc_ready(&clients[0], 1, TANK_MEDIUM); pump(30);
    CHECK(pilot(0)->afk && !pilot(0)->ready);
    /* Active users may start without the away user; no absent player is selected. */
    netc_ready(&clients[1], 1, TANK_MEDIUM); netc_ready(&clients[2], 1, TANK_MEDIUM); pump(30);
    srv.cfg.min_players = 3;
    netc_chat(&clients[1], "/start"); pump(30);
    CHECK(srv.state == SRV_LOBBY); /* an away user cannot satisfy the human minimum */
    srv.cfg.min_players = 2;
    netc_chat(&clients[1], "/start"); pump(50);
    CHECK(srv.state == SRV_COUNTDOWN);
    for (int n = 0; n < 80 && srv.state != SRV_RUNNING; n++) pump(20);
    CHECK(srv.state == SRV_RUNNING && pilot(0)->slot < 0 && pilot(1)->slot >= 0);
    close_game();

    open_game(0);
    age(0, 11000); pump(20);
    netc_chat(&clients[0], "back"); pump(30);
    CHECK(!pilot(0)->afk && !pilot(0)->afk_warned);
    age(0, 11000); pump(20); CHECK(pilot(0)->afk);
    netc_side(&clients[0], SIDE_CAMP); pump(30); CHECK(!pilot(0)->afk);
    age(0, 11000); pump(30); CHECK(pilot(0)->afk);
    netc_ready(&clients[1], 1, TANK_MEDIUM); netc_ready(&clients[2], 1, TANK_MEDIUM); pump(50);
    CHECK(srv.state == SRV_COUNTDOWN);
    for (int n = 0; n < 80 && srv.state != SRV_RUNNING; n++) pump(20);
    CHECK(srv.state == SRV_RUNNING && pilot(0)->slot < 0);
    close_game();
}
static void match(void)
{
    SrvClient *p;
    open_game(0);
    /* Lobby occupant stays out; loading participants start with fresh grace. */
    age(2, 11000); pump(20);
    netc_ready(&clients[0], 1, TANK_MEDIUM); netc_ready(&clients[1], 1, TANK_MEDIUM); pump(30);
    for (int n = 0; n < 100 && clients[0].state != NC_RUNNING; n++) pump(20);
    CHECK(srv.state == SRV_RUNNING && clients[0].state == NC_RUNNING);
    p = pilot(0); CHECK(p->slot >= 0);
    p->catching = 1; age(0, 11000); pump(10);
    CHECK(!p->afk && !p->afk_warned && net_ms() - p->activity_at < 500);
    p->catching = 0;
    /* Loading is exempt even if the configured AFK limit has already elapsed. */
    srv.state = SRV_LOADING; p->ready = 1; pilot(1)->ready = 1;
    srv.loading_at = net_ms(); age(0, 11000); pump(10);
    CHECK(!p->afk && net_ms() - p->activity_at < 500);
    srv.state = SRV_RUNNING; p->ready = pilot(1)->ready = 2;
    age(0, 7500); pump(10); CHECK(p->afk_warned);
    /* Fresh nonzero controls count; zero input and redundant packet retries do not. */
    netc_input(&clients[0], srv.tick + 20, IN_FIRE); pump(10);
    CHECK(!p->afk_warned && net_ms() - p->activity_at < 500);
    uint32_t last = clients[0].mine_hi - 1;
    age(0, 7500); netc_input(&clients[0], last, IN_FIRE); pump(10);
    CHECK(p->afk_warned && net_ms() - p->activity_at >= 7500);
    netc_input(&clients[0], last + 1, 0); pump(10);
    CHECK(p->afk_warned);
    /* A held control at a new tick counts too. */
    netc_input(&clients[0], last + 2, IN_FIRE); pump(10); CHECK(!p->afk_warned);
    age(0, 11000); pump(350);
    CHECK(p->slot < 0 && clients[0].state == NC_LOBBY && !clients[0].leaving && p->afk);
    CHECK(pilot(1)->slot >= 0 && srv.state == SRV_RUNNING);
    CHECK(clients[0].places_free == 1); /* reserved tank survives */
    netc_join(&clients[0], 1);
    for (int n = 0; n < 100 && clients[0].state != NC_RUNNING; n++) pump(20);
    CHECK(clients[0].state == NC_RUNNING && p->slot >= 0 && !p->afk);
    /* An old delayed away instruction cannot eject a new assignment. */
    p->afk_leave_assignment = clients[0].left_assignment;
    srv.last_lobby = net_ms() - 1000; pump(20);
    CHECK(clients[0].state == NC_RUNNING);
    p->afk_leave_assignment = 0;
    /* Spectators, eliminated players, loading and a disabled policy are exempt. */
    netc_leave_match(&clients[0]); pump(40);
    netc_watch(&clients[0], 1); pump(50);
    age(0, 11000); pump(10); CHECK(!p->afk);
    srv.cfg.afk_match_ms = 0;
    age(1, 11000); pump(10); CHECK(!pilot(1)->afk);
    srv.cfg.afk_match_ms = 10000;
    srv.game.tanks[pilot(1)->slot].out = 1;
    age(1, 11000); pump(10); CHECK(!pilot(1)->afk);
    close_game();
}
static void settings(void)
{
    ServerSettings settings;
    ServerConfig cfg;
    FILE *f = fopen("afk-settings.cfg", "w"); CHECK(f);
    fputs("afk_lobby = 0\nafk_match = 300\nafk_warning = 15\n", f); fclose(f);
    CHECK(!config_load(&settings, "afk-settings.cfg")); config_to_server(&settings, &cfg);
    CHECK(!cfg.afk_lobby_ms && cfg.afk_match_ms == 300000 && cfg.afk_warning_ms == 15000);
    f = fopen("afk-settings.cfg", "w"); CHECK(f);
    fputs("afk_lobby = 999999999999999999999999999\nafk_match = -9\nafk_warning = garbage\n", f); fclose(f);
    CHECK(!config_load(&settings, "afk-settings.cfg")); config_to_server(&settings, &cfg);
    CHECK(cfg.afk_lobby_ms == 86400000 && !cfg.afk_match_ms && cfg.afk_warning_ms == 30000);
    remove("afk-settings.cfg");
    open_game(1);
    age(0, 11000); pump(10); CHECK(pilot(0)->afk);
    cfg = srv.cfg; cfg.afk_lobby_ms = 0; server_reconfigure(&srv, &cfg); pump(10);
    CHECK(!pilot(0)->afk);
    cfg.afk_lobby_ms = 10000; server_reconfigure(&srv, &cfg); pump(10);
    CHECK(!pilot(0)->afk && net_ms() - pilot(0)->activity_at < 500);
    close_game();
}
int main(void)
{
    settings(); lobby(); match();
    puts("AFK: warnings, readiness/hosting, actions vs keepalives, catch-up, match return/rejoin and config OK");
    return 0;
}
