/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "common/social_panel.h"

int main(void)
{
    uint8_t key[32]={1};SocialPanel p;SocialRequest request;CloudInvite join;
    social_panel_open(&p,key,"game.example:29870");
    CloudSocial data={0};data.nfriends=1;strcpy(data.friends[0],"Friend");
    social_panel_received(&p,&data);p.row=4;
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==1);
    assert(!strcmp(request.action,"invite")&&!strcmp(request.kind,"join"));
    assert(!strcmp(request.username,"Friend")&&!strcmp(request.server,"game.example:29870"));
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==0); /* one request at a time */
    social_panel_received(&p,&data);p.action=2;
    assert(!social_panel_input(&p,AP_ACCEPT,&request,&join)&&p.confirm);
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==1&&!strcmp(request.action,"friend_remove"));
    social_panel_received(&p,&data);p.action=4;
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==2); /* username keyboard */
    strcpy(p.username,"NewFriend");
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==1&&!strcmp(request.action,"friend_request"));
    memset(&data,0,sizeof data);data.nrequests=1;data.incoming[0]=1;strcpy(data.requests[0],"Other");
    social_panel_received(&p,&data);p.tab=1;p.action=0;
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==1&&!strcmp(request.action,"friend_accept"));
    memset(&data,0,sizeof data);data.ninvites=1;
    strcpy(data.invites[0].host,"game.example");strcpy(data.invites[0].kind,"watch");
    data.invites[0].port=29870;data.invites[0].password=1;data.invites[0].expires=(uint64_t)time(NULL)-1;
    social_panel_received(&p,&data);p.tab=2;
    assert(!social_panel_input(&p,AP_ACCEPT,&request,&join)&&p.open);
    data.invites[0].expires=(uint64_t)time(NULL)+900;social_panel_received(&p,&data);
    assert(social_panel_input(&p,AP_ACCEPT,&request,&join)==3&&!p.open);
    assert(join.password&&!strcmp(join.kind,"watch")&&!strcmp(join.host,"game.example"));
    puts("social panel: controller navigation, requests, confirmation, expiry and protected watch invitation passed");
    return 0;
}
