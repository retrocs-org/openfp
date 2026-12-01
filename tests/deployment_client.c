/* SPDX-License-Identifier: MIT */
/* Real HTTPS account + UDP client for the disposable Linux deployment test. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include "common/client.h"
#include "common/cloud.h"
#include "common/http.h"
static NetClient client;
int main(int argc,char **argv) {
    char password[96],join[96],error[96],line[NET_CHAT];uint8_t key[32];CloudAccount account;
    if(argc!=5 || !fgets(password,sizeof password,stdin) || !fgets(join,sizeof join,stdin))return 2;
    password[strcspn(password,"\r\n")]=0;join[strcspn(join,"\r\n")]=0;
    if(net_init() || http_init())return 2;
    if(!strcmp(argv[4],"cloud")) {
        if(cloud_login(&account,argv[3],"",password,0,error)){fprintf(stderr,"Account login failed: %s\n",error);return 1;}
        memcpy(key,account.key,sizeof key);cloud_register(key,account.session);
    } else net_random(key,sizeof key);
    memset(password,0,sizeof password);
    if(netc_open(&client,argv[1],(uint16_t)atoi(argv[2]),argv[3],join,key,TANK_MEDIUM,0))return 1;
    memset(join,0,sizeof join);setvbuf(stdout,NULL,_IOLBF,0);
    uint32_t chat_seen=0;int joined=0,admin=-1;uint32_t start=net_ms();
    while(net_ms()-start<90000u) {
        netc_step(&client);
        if(client.state==NC_FAILED){printf("FAILED %s\n",client.reason==NR_CLOUD?"CLOUD":client.reason==NR_PASSWORD?"PASSWORD":client.reason==NR_KICKED?"KICKED":"OTHER");netc_close(&client);return 0;}
        if(client.state==NC_LOBBY) {
            if(!joined){puts("JOINED");joined=1;}
            if(admin!=!!(client.lobby_admin&LOBBY_ADMIN)){admin=!!(client.lobby_admin&LOBBY_ADMIN);printf("ADMIN %d\n",admin);}
        }
        if(joined&&client.chat_seq!=chat_seen){uint32_t first=chat_seen+1;if(client.chat_seq-first>=40)first=client.chat_seq-39;for(uint32_t n=first;n<=client.chat_seq;n++)if(client.chat[n%40].seq==n)printf("CHAT %s\n",client.chat[n%40].text);chat_seen=client.chat_seq;}
        fd_set in;struct timeval wait={0,2000};FD_ZERO(&in);FD_SET(STDIN_FILENO,&in);
        if(select(STDIN_FILENO+1,&in,NULL,NULL,&wait)>0) {
            if(!fgets(line,sizeof line,stdin))break;
            line[strcspn(line,"\r\n")]=0;
            if(!strcmp(line,"quit"))break;
            if(joined&&line[0]=='@') {
                char verb[24]="",name[16]="",sid[33];CloudSocial social;sscanf(line+1,"%23s %15s",verb,name);cloud_hex(client.server_id,16,sid);
                const char *action=!strcmp(verb,"request")?"friend_request":!strcmp(verb,"accept")?"friend_accept":!strcmp(verb,"invite")?"invite":"social";
                int rc=cloud_social_request(key,action,name,sid,"join","",&social,error,NULL,NULL);
                printf("SOCIAL %d %d %d %d\n",rc,rc?0:social.nfriends,rc?0:social.nrequests,rc?0:social.ninvites);
                if(!rc&&social.ninvites)printf("INVITE_PASSWORD %d\n",social.invites[0].password);
            } else if(joined)netc_chat(&client,line);
        }
    }
    netc_close(&client);cloud_forget(key);return joined?0:1;
}
