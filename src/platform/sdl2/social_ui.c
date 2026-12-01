/* SPDX-License-Identifier: MIT */
#include "platform/sdl2/social_ui.h"
#include "platform/sdl2/profiles.h"
#include "platform/sdl2/ui.h"
#include <string.h>
#include <stdio.h>
static int cancelled(void *ctx){return SDL_AtomicGet((SDL_atomic_t *)ctx);}
static int worker(void *ctx) {
    SocialUI *u=ctx;SocialRequest r=u->request;
    u->result=cloud_social_request(r.key,r.action,r.username,r.server,r.kind,r.invite,&u->reply,u->error,cancelled,&u->cancel);
    SDL_AtomicSet(&u->done,1);return 0;
}
static void refresh(SocialUI *u) {
    if(u->panel.open)u->panel.loading=1;
    memset(&u->request,0,sizeof u->request);memcpy(u->request.key,u->context,32);strcpy(u->request.action,"social");u->queued=1;
}
static void start(SocialUI *u) {
    if(u->thread||!u->queued)return;
    u->queued=0;u->request_generation=u->generation;
    SDL_AtomicSet(&u->cancel,0);SDL_AtomicSet(&u->done,0);
    u->thread=SDL_CreateThread(worker,"cloud-friends",u);
    if(!u->thread){u->panel.loading=0;SDL_strlcpy(u->panel.status,"Could not start cloud request.",sizeof u->panel.status);u->next_poll=SDL_GetTicks()+30000u;}
}
static void context(SocialUI *u,const uint8_t key[32]) {
    if(u->has_context&&!memcmp(u->context,key,32))return;
    u->generation++;SDL_AtomicSet(&u->cancel,1);memcpy(u->context,key,32);u->has_context=1;
    memset(&u->inbox,0,sizeof u->inbox);u->next_poll=0;u->queued=0;
}
void social_ui_open(SocialUI *u,const uint8_t key[32],const char *server) {
    context(u,key);
    social_panel_open(&u->panel,key,server);
    for(int i=0;i<signin_count();i++)if(!memcmp(signin_key(i),key,32))SDL_strlcpy(u->panel.owner,signin_name(i),sizeof u->panel.owner);
    u->panel.loading=1;
    // Opening during a background poll uses its immutable request snapshot.
    // A different account is queued until cancellation has finished.
    if(!u->thread){refresh(u);start(u);}else if(memcmp(u->request.key,key,32)){u->queued=0;}
}
void social_ui_close(SocialUI *u) {
    u->panel.open=0;u->generation++;u->queued=0;SDL_AtomicSet(&u->cancel,1);u->next_poll=SDL_GetTicks()+30000u;
}
void social_ui_poll(SocialUI *u) {
    if(!u->thread||!SDL_AtomicGet(&u->done))return;
    SDL_WaitThread(u->thread,NULL);u->thread=NULL;
    int valid=!SDL_AtomicGet(&u->cancel)&&u->request_generation==u->generation&&u->has_context&&!memcmp(u->request.key,u->context,32);
    if(valid) {
        if(!u->result){
            social_inbox_update(&u->inbox,&u->reply,SDL_GetTicks());signin_social_received(u->context,&u->reply);
            if(u->panel.open&&!memcmp(u->panel.key,u->context,32))social_panel_received(&u->panel,&u->reply);
        } else if(u->panel.open){u->panel.loading=0;SDL_strlcpy(u->panel.status,u->error,sizeof u->panel.status);}
        u->next_poll=SDL_GetTicks()+30000u;
    } else if(u->panel.open&&u->has_context){refresh(u);}
}
void social_ui_tick(SocialUI *u,const uint8_t *key,int allow_network,int menu_active) {
    if(!menu_active&&u->panel.open)social_ui_close(u);
    int selected=0;
    for(int i=0;i<signin_count();i++)if(!memcmp(signin_key(i),u->panel.key,32))selected=1;
    if(u->panel.open&&(!selected||!cloud_has_account(u->panel.key)))social_ui_close(u);
    if(allow_network&&!u->panel.open){
        if(!key){if(u->has_context){social_ui_close(u);u->has_context=0;memset(&u->inbox,0,sizeof u->inbox);}}
        else context(u,key);
    }
    social_ui_poll(u);
    if(!allow_network||(!key&&!u->panel.open))return;
    if(!u->has_context||!cloud_has_account(u->context))return;
    if(!u->thread&&!u->queued&&(!u->next_poll||(int32_t)(SDL_GetTicks()-u->next_poll)>=0)){
        if(u->panel.open&&u->panel.confirm)return;
        refresh(u);
    }
    start(u);
}
int social_ui_input(SocialUI *u,int nav) {
    SocialRequest r;int rc=social_panel_input(&u->panel,nav,&r,&u->join);
    if(!u->panel.open){social_ui_close(u);return rc;}
    if(rc==1){u->request=r;u->queued=1;start(u);}
    return rc;
}
void social_ui_shutdown(SocialUI *u){social_ui_close(u);if(u->thread){SDL_WaitThread(u->thread,NULL);u->thread=NULL;}}
void social_ui_draw(SDL_Renderer *r,const SocialUI *u,int w,int h) {
    static const char *const labels[]={"VIEW","PLAYER","ACTION","SERVER","","",""};char value[96];
    ui_panel(r,8,8,w-16,h-16);snprintf(value,sizeof value,"CLOUD FRIENDS: %s",u->panel.owner);ui_text(r,18,18,1,UI_WHITE,value);
    for(int row=0;row<7;row++){int y=39+row*22;Rgb fg=ui_focus(r,16,y-3,w-32,18,u->panel.row==row,1);social_panel_value(&u->panel,row,value,sizeof value);ui_text(r,20,y,1,fg,labels[row]);int chars=(w-126)/ui_text_width("M",1);if(chars<1)chars=1;if(chars<95)value[chars]=0;ui_text(r,104,y,1,fg,value);}
    SDL_strlcpy(value,u->panel.status,sizeof value);int chars=(w-36)/ui_text_width("M",1);if(chars>0&&chars<95)value[chars]=0;ui_text(r,18,h-42,1,UI_GREY,value);
    ui_text(r,18,h-23,1,UI_GREY,"ARROWS CHANGE  SELECT APPLY  BACK CANCEL");
}
void social_ui_badge(SDL_Renderer *r,const SocialUI *u,int w,int h) {
    if(!u->panel.open&&u->inbox.toast_until&&(int32_t)(u->inbox.toast_until-SDL_GetTicks())>0){
        char text[96];SDL_strlcpy(text,u->inbox.toast,sizeof text);int chars=(w-28)/ui_text_width("M",1);if(chars>0&&chars<95)text[chars]=0;
        ui_panel(r,8,h-28,w-16,22);ui_text(r,14,h-22,1,UI_WHITE,text);
    }
}
