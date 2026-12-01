/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include "common/server.h"
static Server server;
static int role(void *ctx,const char *account){(void)ctx;return !strcmp(account,"owner")?2:!strcmp(account,"admin")?1:0;}
int main(void){
    uint32_t duration;assert(!moderation_duration("10m",&duration)&&duration==600);assert(!moderation_duration("7d",&duration)&&duration==604800);
    assert(moderation_duration("0m",&duration)&&moderation_duration("8d",&duration)&&moderation_duration("10",&duration)&&moderation_duration("-1s",&duration));
    server_default_config(&server.cfg);server.sock=-1;strcpy(server.cfg.cloud_server,"test");server.hooks.cloud_role=role;
    for(int i=0;i<3;i++){server.c[i].used=server.c[i].authed=1;server.c[i].slot=-1;server.c[i].key_id[0]=(uint8_t)(i+1);server.c[i].addr.ip=123;}
    strcpy(server.c[0].name,"Owner");strcpy(server.c[0].account_id,"owner");strcpy(server.c[1].name,"Admin");strcpy(server.c[1].account_id,"admin");strcpy(server.c[2].name,"Player");
    char out[1024];server_command_as(&server,&server.c[1],"mute Owner 10m test",out,sizeof out);assert(strstr(out,"cannot")&&!server_moderation_active(&server,"mute",server.c[0].key_id,0));
    server_command_as(&server,&server.c[1],"mute Player 10m Chat abuse",out,sizeof out);assert(server_moderation_active(&server,"mute",server.c[2].key_id,0));
    server_command_as(&server,&server.c[1],"mutes",out,sizeof out);assert(strstr(out,"Player")&&strstr(out,"Chat abuse"));
    server_command_as(&server,&server.c[1],"unmute Player",out,sizeof out);assert(!server_moderation_active(&server,"mute",server.c[2].key_id,0));
    server_command_as(&server,&server.c[1],"tempban Player 1s test",out,sizeof out);assert(server_moderation_active(&server,"ban",server.c[2].key_id,0));assert(!server_moderation_active(&server,"ban",server.c[0].key_id,123));
    for(int i=0;i<64;i++)if(server.moderation[i].kind[0])server.moderation[i].expires=(uint64_t)time(NULL)-1;
    assert(!server_moderation_active(&server,"ban",server.c[2].key_id,0));
    server.c[2].used=1;server.c[2].gone=0;server_command_as(&server,&server.c[0],"ban Player test",out,sizeof out);assert(server_moderation_active(&server,"ban",server.c[2].key_id,0));server_command_as(&server,&server.c[0],"unban Player",out,sizeof out);assert(!server_moderation_active(&server,"ban",server.c[2].key_id,0));
    puts("moderation: strict durations, owner protection, profile bans, expiry, mutes, lists and removals passed");return 0;
}
