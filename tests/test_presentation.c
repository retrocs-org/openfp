/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include "common/presentation.h"
static Game game, before;
static NetClient client;
int main(void)
{
    ObjectiveFeedback feed = {0}; ConnectionFeedback c;
    game.num_tanks = 2; game.tanks[1].team = TEAM_ENEMY;
    game.flags[0].state = game.flags[1].state = FLAG_HIDDEN;
    assert(!objective_observe(&feed, &game)); /* first display is silent */
    game.tick++; game.flags[0].state = FLAG_GROUND;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "REVEALED"));
    game.tick++; game.flags[0].state = FLAG_CARRIED;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "TAKEN") && feed.team == TEAM_ENEMY);
    assert(!objective_observe(&feed, &game)); /* no repeat for the same tick */
    game.tick++; game.tanks[1].flags_captured = 1;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "CAPTURED THE FLAG"));
    game.tick++; game.tanks[0].saved = 5;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "5 SOLDIERS") && feed.team == TEAM_PLAYER);
    game.tick = feed.until; assert(!objective_visible(&feed, game.tick));
    assert(!objective_observe(&feed, &game));
    game.extras = EXTRA_CONQUEST; game.num_cp = 1; game.cp_owner[0] = -1;
    game.cp_tx[0] = game.cp_ty[0] = 5;
    game.tanks[0].active = game.tanks[1].active = 1;
    game.tanks[0].x = game.tanks[1].x = FX(5 * TILE_SIZE + TILE_SIZE / 2);
    game.tanks[0].y = game.tanks[1].y = game.tanks[0].x;
    game.tick++;
    before = game;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "CONTESTED"));
    assert(!memcmp(&before, &game, sizeof game)); /* notification cannot change lockstep */
    game.tick++; assert(!objective_observe(&feed, &game));
    game.tick++; game.cp_owner[0] = TEAM_PLAYER;
    assert(objective_observe(&feed, &game)); assert(strstr(feed.text, "CHECKPOINT 1 CAPTURED"));
    game.tick = 0; assert(!objective_observe(&feed, &game)); assert(!objective_visible(&feed, 0));
    game.tick += 6 * TICK_RATE; game.tanks[0].saved += 3;
    assert(!objective_observe(&feed, &game)); /* replay seeking/catch-up stays silent */

    client.state = NC_CONNECTING;
    c = connection_feedback(&client, 0, 100, 0); assert(strstr(c.text, "CONNECTING") && c.percent == -1);
    client.queue_place = 3; c = connection_feedback(&client, 0, 100, 0); assert(strstr(c.text, "POSITION 3"));
    client.state = NC_LOADING; client.map_len = 1000; client.map_got = 500;
    c = connection_feedback(&client, 0, 100, 0); assert(strstr(c.text, "DOWNLOADING") && c.percent == 50);
    client.map_got = 1000; c = connection_feedback(&client, 0, 100, 0); assert(strstr(c.text, "WAITING FOR PLAYERS"));
    client.state = NC_RUNNING; client.catch_to = 1000;
    c = connection_feedback(&client, 750, 100, 0); assert(strstr(c.text, "CATCHING UP") && c.percent == 75);
    c = connection_feedback(&client, 1000, 100, 0); assert(!c.text[0]);
    client.heard = 100; c = connection_feedback(&client, 1000, 2000, 0); assert(strstr(c.text, "WAITING FOR SERVER"));
    client.state = NC_FAILED; c = connection_feedback(&client, 1000, 2000, 1); assert(strstr(c.text, "RECONNECTING"));
    c = connection_feedback(&client, 1000, 2000, 0); assert(!c.text[0]); /* caller displays precise failure */
    client.state = NC_LOBBY; client.countdown = 4;
    c = connection_feedback(&client, 0, 0, 0); assert(strstr(c.text, "STARTS IN 4"));
    puts("presentation: objective transitions, silence on catch-up, immutable game state and connection progress passed");
    return 0;
}
