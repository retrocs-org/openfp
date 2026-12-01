/* SPDX-License-Identifier: MIT */
#include "common/social_panel.h"
#include "common/net.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static int count(const SocialPanel *p) {
    return p->tab==0?p->data.nfriends:p->tab==1?p->data.nrequests:p->tab==2?p->data.ninvites:p->data.nblocked;
}
static const char *selected(const SocialPanel *p) {
    if(!count(p))return "";
    return p->tab==0?p->data.friends[p->sel]:p->tab==1?p->data.requests[p->sel]:p->tab==2?p->data.invites[p->sel].id:p->data.blocked[p->sel];
}
static void message(SocialPanel *p,const char *text) {
    snprintf(p->status,sizeof p->status,"%s",text);p->status_until=net_ms()+8000u;
}
void social_panel_open(SocialPanel *p,const uint8_t key[32],const char *server) {
    memset(p,0,sizeof *p);p->open=1;memcpy(p->key,key,32);
    p->data.nfriends=cloud_cached_friends(key,p->data.friends);
    snprintf(p->server,sizeof p->server,"%s",server?server:"");
    snprintf(p->status,sizeof p->status,"Loading cloud friends...");
}
void social_panel_received(SocialPanel *p,const CloudSocial *data) {
    char identity[33];snprintf(identity,sizeof identity,"%s",selected(p));
    p->data=*data;p->loading=0;p->sel=0;p->confirm=0;
    for(int i=0;i<count(p);i++){p->sel=i;if(!strcmp(selected(p),identity))break;p->sel=0;}
    if(data->notice[0])message(p,data->notice);
    else if(!p->status_until||(int32_t)(net_ms()-p->status_until)>=0)
        snprintf(p->status,sizeof p->status,"Updates automatically. Server passwords apply.");
}
void social_panel_value(const SocialPanel *p,int row,char *out,size_t cap) {
    static const char *const tabs[]={"FRIENDS","REQUESTS","INVITATIONS","BLOCKED"};
    static const char *const friend_actions[]={"INVITE TO JOIN","INVITE TO WATCH","REMOVE FRIEND","BLOCK PLAYER","NEW FRIEND REQUEST","BLOCK USERNAME"};
    const char *name=p->tab==2&&count(p)?p->data.invites[p->sel].sender:selected(p);
    if(!name[0])name="NOTHING HERE";
    const char *action=p->tab==0?friend_actions[p->action]:p->tab==1?(p->action==0&&count(p)&&p->data.incoming[p->sel]?"ACCEPT REQUEST":p->action==2?"BLOCK PLAYER":"DECLINE / CANCEL"):p->tab==2?(p->action==0?"ACCEPT INVITATION":p->action==1?"DISMISS INVITATION":"BLOCK SENDER"):"UNBLOCK PLAYER";
    if(row==0){snprintf(out,cap,"%s (%d)",tabs[p->tab],count(p));return;}
    snprintf(out,cap,"%s",row==1?(p->tab==0&&p->action>=4?(p->username[0]?p->username:"ENTER USERNAME"):name):row==2?action:row==3?(p->tab==2&&count(p)?p->data.invites[p->sel].name:p->tab==0&&p->action<2?(p->server_label[0]?p->server_label:p->server[0]?p->server:"SELECT A PUBLIC SERVER"):"NOT REQUIRED"):row==4?(p->loading?"PLEASE WAIT":p->confirm?"CONFIRM ACTION":"APPLY"):row==5?"REFRESH":"BACK");
}
int social_panel_input(SocialPanel *p,int nav,SocialRequest *r,CloudInvite *join) {
    memset(r,0,sizeof *r);memcpy(r->key,p->key,32);
    if(nav==AP_BACK){p->open=0;return 0;}
    if(nav==AP_UP||nav==AP_DOWN){p->row=(p->row+7+(nav==AP_UP?-1:1))%7;p->confirm=0;return 0;}
    int dir=nav==AP_LEFT?-1:nav==AP_RIGHT?1:0;
    if(dir){
        p->confirm=0;
        if(p->row==0){p->tab=(p->tab+4+dir)%4;p->sel=p->action=0;}
        else if(p->row==1&&count(p))p->sel=(p->sel+count(p)+dir)%count(p);
        else if(p->row==2){int n=p->tab==0?6:p->tab==3?1:3;p->action=(p->action+n+dir)%n;}
        return 0;
    }
    if(nav!=AP_ACCEPT)return 0;
    if(p->row==6){p->open=0;return 0;}
    if(p->row==1){if(p->tab==0&&p->action>=4)return 2;if(count(p))p->sel=(p->sel+1)%count(p);p->confirm=0;return 0;}
    if(p->loading)return 0;
    strcpy(r->action,"social");
    if(p->row==5){p->loading=1;return 1;}
    if(p->row!=4)return 0;
    if(p->tab==0&&p->action>=4){
        if(!p->username[0])return 2;
        strcpy(r->action,p->action==4?"friend_request":"friend_block");strcpy(r->username,p->username);
    } else if(!count(p)){message(p,"There is nothing selected.");return 0;}
    else if(p->tab==0){
        strcpy(r->username,p->data.friends[p->sel]);
        if(p->action==2||p->action==3)strcpy(r->action,p->action==2?"friend_remove":"friend_block");
        else {if(!p->server[0]){message(p,"Select a public server in the browser first.");return 0;}strcpy(r->action,"invite");strcpy(r->server,p->server);strcpy(r->kind,p->action==1?"watch":"join");}
    } else if(p->tab==1){strcpy(r->action,p->action==2?"friend_block":p->action==0&&p->data.incoming[p->sel]?"friend_accept":"friend_remove");strcpy(r->username,p->data.requests[p->sel]);}
    else if(p->tab==3){strcpy(r->action,"friend_unblock");strcpy(r->username,p->data.blocked[p->sel]);}
    else {
        CloudInvite *v=&p->data.invites[p->sel];
        if(p->action==0){if(v->expires<=(uint64_t)time(NULL)){message(p,"Invitation expired. Refresh the list.");return 0;}*join=*v;p->open=0;return 3;}
        if(p->action==2){strcpy(r->action,"friend_block");strcpy(r->username,v->sender);}
        else {strcpy(r->action,"invite_dismiss");strcpy(r->invite,v->id);}
    }
    if((!strcmp(r->action,"friend_block")||!strcmp(r->action,"friend_unblock")||(!strcmp(r->action,"friend_remove")&&p->tab==0))&&!p->confirm){p->confirm=1;message(p,"Confirm the selected contact change.");return 0;}
    p->loading=1;return 1;
}
static int contains(const char *list,int count,int width,const char *value) {
    for(int i=0;i<count;i++)if(!strcmp(list+i*width,value))return 1;
    return 0;
}
void social_inbox_update(SocialInbox *inbox,const CloudSocial *data,uint32_t now) {
    int new_requests=0,new_invites=0,accepted=0;
    for(int i=0;i<data->nrequests;i++)if(data->incoming[i]&&!contains((const char *)inbox->requests,inbox->nrequests,16,data->requests[i]))new_requests++;
    for(int i=0;i<data->ninvites;i++)if(data->invites[i].expires>(uint64_t)time(NULL)&&!contains((const char *)inbox->invites,inbox->ninvites,33,data->invites[i].id))new_invites++;
    if(inbox->valid)for(int i=0;i<data->nfriends;i++)if(contains((const char *)inbox->outgoing,inbox->noutgoing,16,data->friends[i]))accepted++;
    inbox->nrequests=inbox->noutgoing=0;
    for(int i=0;i<data->nrequests;i++)if(data->incoming[i])strcpy(inbox->requests[inbox->nrequests++],data->requests[i]);else strcpy(inbox->outgoing[inbox->noutgoing++],data->requests[i]);
    inbox->nfriends=data->nfriends;memcpy(inbox->friends,data->friends,sizeof inbox->friends);
    inbox->ninvites=data->ninvites;for(int i=0;i<data->ninvites;i++){strcpy(inbox->invites[i],data->invites[i].id);inbox->expiry[i]=data->invites[i].expires;}
    inbox->valid=1;
    if(new_requests||new_invites||accepted){snprintf(inbox->toast,sizeof inbox->toast,"FRIENDS: %d REQUESTS, %d INVITES, %d ACCEPTED",new_requests,new_invites,accepted);inbox->toast_until=now+6000u;}
}
int social_inbox_pending(const SocialInbox *inbox) {
    int n=inbox->nrequests;
    for(int i=0;i<inbox->ninvites;i++)if(inbox->expiry[i]>(uint64_t)time(NULL))n++;
    return n;
}
