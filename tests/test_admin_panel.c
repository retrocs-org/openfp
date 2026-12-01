/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "common/admin_panel.h"
static NetClient client;
int main(void){
    AdminPanel p;char command[NET_CHAT];client.state=NC_LOBBY;client.lobby_admin=LOBBY_ADMIN;client.id=1;client.nlobby=2;client.lobby[0].id=1;client.lobby[1].id=2;strcpy(client.lobby[1].name,"Player");
    admin_panel_open(&p,&client);admin_panel_input(&p,&client,AP_RIGHT,command);assert(p.target_id==2&&!strcmp(p.target,"Player"));p.action=1;p.row=4;
    assert(!admin_panel_input(&p,&client,AP_ACCEPT,command)&&p.confirm);client.lobby[1].id=3;assert(!admin_panel_input(&p,&client,AP_ACCEPT,command)&&!p.confirm&&p.open);
    client.lobby[1].id=2;p.row=4;assert(!admin_panel_input(&p,&client,AP_ACCEPT,command));assert(admin_panel_input(&p,&client,AP_ACCEPT,command)==1&&!strcmp(command,"/tempban Player 10m Disruptive play"));
    admin_panel_open(&p,&client);client.lobby_admin=0;admin_panel_input(&p,&client,AP_ACCEPT,command);assert(!p.open&&!command[0]);
    client.lobby_admin=LOBBY_ADMIN;admin_panel_open(&p,&client);p.action=6;p.row=2;admin_panel_input(&p,&client,AP_RIGHT,command);assert(p.page==2);p.row=4;assert(admin_panel_input(&p,&client,AP_ACCEPT,command)==1&&!strcmp(command,"/bans 2"));
    puts("admin panel: keyboard/controller state, target identity, confirmation and revoked access passed");return 0;
}
