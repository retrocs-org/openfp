/* SPDX-License-Identifier: MIT */
#include "common/moderation.h"
#include "common/server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int same(const char *a,const char *b){while(*a&&*b&&((*a|32)==(*b|32))){a++;b++;}return !*a&&!*b;}
int moderation_duration(const char *text,uint32_t *seconds) {
    char *end;unsigned long n=strtoul(text,&end,10);uint32_t scale;
    if(end==text||!*end||end[1]||n<1||n>604800)return -1;
    scale=*end=='s'?1:*end=='m'?60:*end=='h'?3600:*end=='d'?86400:0;
    if(!scale||n>604800u/scale)return -1;
    *seconds=(uint32_t)n*scale;return 0;
}
static int active(const ModerationEntry *m){return m->kind[0]&&(!m->expires||m->expires>(uint64_t)time(NULL));}
int server_moderation_active(Server *s,const char *kind,const uint8_t key[16],uint32_t ip) {
    static const uint8_t zero[16];
    if(s->hooks.moderation_check)return s->hooks.moderation_check(s->hooks.ctx,kind,key,ip)>0;
    if(!strcmp(kind,"ban")) {
        if(s->hooks.ban_check&&s->hooks.ban_check(s->hooks.ctx,key,ip))return 1;
        for(int i=0;i<s->nmem_bans;i++)if((memcmp(s->mem_bans[i].id,zero,16)&&!memcmp(s->mem_bans[i].id,key,16))||(ip&&s->mem_bans[i].ip==ip))return 1;
    }
    for(int i=0;i<64;i++)if(active(&s->moderation[i])&&!strcmp(s->moderation[i].kind,kind)&&(!memcmp(s->moderation[i].key,key,16)||(!strcmp(kind,"ban")&&ip&&s->moderation[i].ip==ip)))return 1;
    return 0;
}
static int list(Server *s,const char *kind,ModerationEntry *out,int max,int offset) {
    if(s->hooks.moderation_list)return s->hooks.moderation_list(s->hooks.ctx,kind,out,max,offset);
    int n=0;for(int i=0;i<64&&n<max;i++)if(active(&s->moderation[i])&&!strcmp(s->moderation[i].kind,kind)){if(offset>0)offset--;else out[n++]=s->moderation[i];}return n;
}
static int change(Server *s,const char *action,const ModerationEntry *entry,const char *event_id) {
    if(s->hooks.moderation_change)return s->hooks.moderation_change(s->hooks.ctx,action,entry,event_id);
    int removing=!strncmp(action,"un",2),free_slot=-1,found=0;
    for(int i=0;i<64;i++) {
        ModerationEntry *m=&s->moderation[i];
        if(!active(m))free_slot=i;
        if(m->kind[0]&&!strcmp(m->kind,entry->kind)&&same(m->name,entry->name)) {
            if(removing){memset(m,0,sizeof *m);found=1;}else{*m=*entry;return 1;}
        }
    }
    if(removing){if(!strcmp(action,"unban")&&s->hooks.ban_remove)found|=s->hooks.ban_remove(s->hooks.ctx,entry->name);return found;}
    if(!strcmp(action,"ban")&&!entry->expires&&s->hooks.ban_add){s->hooks.ban_add(s->hooks.ctx,entry->key,entry->ip,entry->name,entry->reason);if(s->hooks.ban_check)return 1;}
    if(free_slot<0)return -1;
    s->moderation[free_slot]=*entry;return 1;
}
int server_moderation_command(Server *s,SrvClient *actor,const char *cmd,const char *arg,const char *rest,char *out,size_t cap) {
    int kick=!strcmp(cmd,"kick"),ban=!strcmp(cmd,"ban")||!strcmp(cmd,"tempban"),mute=!strcmp(cmd,"mute"),remove=!strcmp(cmd,"unban")||!strcmp(cmd,"unmute");
    if(!kick&&!ban&&!mute&&!remove&&strcmp(cmd,"bans")&&strcmp(cmd,"mutes"))return 0;
    if(!strcmp(cmd,"bans")||!strcmp(cmd,"mutes")) {
        int page=arg[0]?atoi(arg):1;
        if(page<1||page>10000){snprintf(out,cap,"page must be 1 to 10000");return 1;}
        ModerationEntry entries[2];
        int n=list(s,!strcmp(cmd,"bans")?"ban":"mute",entries,2,page-1);
        if(!n){snprintf(out,cap,"%s page %d: no active restrictions",cmd,page);return 1;}
        snprintf(out,cap,"%s %d: %s [%s] %.36s%s",cmd,page,entries[0].name,
                 entries[0].expires?"temporary":"permanent",entries[0].reason,n>1?"; more: ":"");
        if(n>1&&strlen(out)<cap)snprintf(out+strlen(out),cap-strlen(out),"/%s %d",cmd,page+1);
        return 1;
    }
    if(!arg[0]||strlen(arg)>=NET_NAME){snprintf(out,cap,"choose a player name (up to 15 characters)");return 1;}
    SrvClient *target=server_player_by_name(s,arg);ModerationEntry entry;memset(&entry,0,sizeof entry);uint32_t seconds=0;
    snprintf(entry.kind,sizeof entry.kind,"%s",ban||!strcmp(cmd,"unban")?"ban":"mute");
    snprintf(entry.name,sizeof entry.name,"%s",arg);
    if(target){entry.ip=s->cfg.cloud_server[0]?0:target->addr.ip;memcpy(entry.key,target->key_id,16);snprintf(entry.account,sizeof entry.account,"%s",target->account_id);snprintf(entry.name,sizeof entry.name,"%s",target->name);}
    if(!remove && !target){snprintf(out,cap,"nobody called %s here",arg);return 1;}
    const char *reason=rest+strlen(arg);while(*reason==' ')reason++;
    if(mute||!strcmp(cmd,"tempban")) {
        char duration[24];size_t n=strcspn(reason," ");if(n>=sizeof duration)n=sizeof duration-1;memcpy(duration,reason,n);duration[n]=0;
        if(moderation_duration(duration,&seconds)){snprintf(out,cap,"use /%s NAME 10m REASON (1s to 7d)",cmd);return 1;}
        reason+=n;while(*reason==' ')reason++;entry.expires=(uint64_t)time(NULL)+seconds;
    }
    snprintf(entry.reason,sizeof entry.reason,"%s",reason);
    if(remove) {
        if(s->hooks.moderation_find) {
            ModerationEntry found;
            if(s->hooks.moderation_find(s->hooks.ctx,entry.kind,arg,&found)>0)entry=found;
        } else {
            ModerationEntry entries[64];int n=list(s,entry.kind,entries,64,0);
            for(int i=0;i<n;i++)if(same(entries[i].name,arg)){entry=entries[i];break;}
        }
        entry.expires=0;entry.reason[0]=0;
    }
    if(target&&!remove&&actor&&s->cfg.cloud_server[0]&&s->hooks.cloud_role&&s->hooks.cloud_role(s->hooks.ctx,target->account_id)==2&&s->hooks.cloud_role(s->hooks.ctx,actor->account_id)<2) {
        snprintf(out,cap,"delegated admins cannot kick, ban or mute the server owner");return 1;
    }
    char event_id[33]="";
    if(!kick&&s->cfg.cloud_server[0]&&s->hooks.admin_event&&!s->hooks.moderation_change){
        snprintf(out,cap,"Public bans and mutes require an enabled writable database.");return 1;
    }
    const char *action=kick?"kick":remove?cmd:entry.kind;
    if(s->hooks.admin_event&&s->hooks.admin_event(s->hooks.ctx,action,actor?actor->account_id:"",entry.account,entry.reason,entry.expires,event_id)) {
        snprintf(out,cap,"Cannot save the administration record; no action taken.");return 1;
    }
    if(!kick) {
        int rc=change(s,action,&entry,event_id);
        if(rc<=0&&event_id[0]&&s->hooks.admin_result)s->hooks.admin_result(s->hooks.ctx,event_id,"failed");
        if(rc<0){snprintf(out,cap,"Could not save the restriction; no action taken.");return 1;}
        if(!rc){snprintf(out,cap,"no %s restriction for %s",entry.kind,arg);return 1;}
    }
    if(kick||ban)server_drop_player(s,target,NR_KICKED,ban?"was banned":"was kicked");
    int pending=event_id[0]&&s->hooks.admin_result&&s->hooks.admin_result(s->hooks.ctx,event_id,"completed");
    const char *word=kick?"kicked":ban?"banned":mute?"muted":!strcmp(action,"unban")?"unbanned":"unmuted";
    snprintf(out,cap,"%s %s%s%s",entry.name,word,entry.reason[0]?" - ":"",entry.reason);
    if(seconds&&strlen(out)<cap)snprintf(out+strlen(out),cap-strlen(out)," (%u seconds)",seconds);
    if(pending&&strlen(out)<cap)snprintf(out+strlen(out),cap-strlen(out)," (audit recovery pending)");
    if(mute&&target)target->muted_until=0;
    s->hooks.log?s->hooks.log(s->hooks.ctx,LOG_INFO,out):(void)0;return 1;
}
