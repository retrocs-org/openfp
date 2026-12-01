/* SPDX-License-Identifier: MIT */
#include "common/admin_panel.h"
#include <stdio.h>
#include <string.h>
static const char *const actions[]={"KICK","TEMPORARY BAN","PERMANENT BAN","MUTE","UNMUTE","UNBAN","BAN LIST","MUTE LIST"};
static const char *const durations[]={"1m","10m","1h","24h","7d"};
static const char *const reasons[]={"Disruptive play","Chat abuse","Repeated rule breaking","Administrator decision"};
void admin_panel_open(AdminPanel *p,const NetClient *c){memset(p,0,sizeof *p);p->open=!!(c->lobby_admin&LOBBY_ADMIN);p->duration=1;p->page=1;snprintf(p->status,sizeof p->status,"Server permissions apply to every action.");}
void admin_panel_value(const AdminPanel *p,int row,char *out,size_t cap){
    if(row==2&&p->action>=6){snprintf(out,cap,"%d",p->page);return;}
    snprintf(out,cap,"%s",row==0?(p->target[0]?p->target:"ENTER USERNAME"):row==1?actions[p->action]:row==2?durations[p->duration]:row==3?reasons[p->reason]:row==4?(p->confirm?"CONFIRM ACTION":"SEND COMMAND"):"BACK");
}
int admin_panel_input(AdminPanel *p,const NetClient *c,int nav,char command[NET_CHAT]) {
    command[0]=0;if(!p->open)return 0;
    if(!(c->lobby_admin&LOBBY_ADMIN)||c->state!=NC_LOBBY){p->open=0;return 0;}
    if(nav==AP_BACK){if(p->confirm)p->confirm=0;else p->open=0;return 0;}
    if(nav==AP_UP||nav==AP_DOWN){p->row=(p->row+6+(nav==AP_UP?-1:1))%6;p->confirm=0;return 0;}
    int dir=nav==AP_LEFT?-1:nav==AP_RIGHT?1:0;
    if(dir){p->confirm=0;
        if(p->row==0) {
            int at=-1;for(int i=0;i<c->nlobby;i++)if(c->lobby[i].id==p->target_id)at=i;
            for(int k=0;k<c->nlobby;k++){at=(at+c->nlobby+dir)%c->nlobby;if(c->lobby[at].id!=c->id){p->target_id=c->lobby[at].id;snprintf(p->target,sizeof p->target,"%s",c->lobby[at].name);break;}}
        } else if(p->row==1)p->action=(p->action+8+dir)%8;
        else if(p->row==2){if(p->action>=6)p->page=(p->page+9999+dir)%10000+1;else p->duration=(p->duration+5+dir)%5;}
        else if(p->row==3)p->reason=(p->reason+4+dir)%4;
        return 0;
    }
    if(nav!=AP_ACCEPT)return 0;
    if(p->row==0){p->target_id=0;p->confirm=0;return 2;}
    if(p->row==5){p->open=0;return 0;}
    if(p->row!=4)return 0;
    if(p->action>=6){snprintf(command,NET_CHAT,"/%s %d",p->action==6?"bans":"mutes",p->page);p->open=0;return 1;}
    if(!p->target[0]){snprintf(p->status,sizeof p->status,"Choose a player or enter their username.");return 0;}
    if(p->target_id) {
        int found=0;for(int i=0;i<c->nlobby;i++)if(c->lobby[i].id==p->target_id&&!strcmp(c->lobby[i].name,p->target))found=1;
        if(!found){p->confirm=0;snprintf(p->status,sizeof p->status,"Player left. Select the player again.");return 0;}
    }
    if(!p->confirm){p->confirm=1;snprintf(p->confirmed,sizeof p->confirmed,"%s",p->target);snprintf(p->status,sizeof p->status,"Confirm %s for %s",actions[p->action],p->target);return 0;}
    if(strcmp(p->confirmed,p->target)){p->confirm=0;return 0;}
    static const char *const cmds[]={"kick","tempban","ban","mute","unmute","unban"};
    snprintf(command,NET_CHAT,"/%s %s%s%s%s%s",cmds[p->action],p->target,
        p->action==1||p->action==3?" ":"",p->action==1||p->action==3?durations[p->duration]:"",
        p->action<4?" ":"",p->action<4?reasons[p->reason]:"");
    p->confirm=0;p->open=0;return 1;
}
