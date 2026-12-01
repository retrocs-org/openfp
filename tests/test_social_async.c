/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <SDL.h>
#include "platform/sdl2/social_ui.h"
#include "platform/sdl2/profiles.h"
#include "platform/sdl2/ui.h"
static SDL_atomic_t gate,calls;static int signed_count=2,saves;static uint8_t keys[2][32]={{1},{2}},saved_key[32];
int signin_count(void){return signed_count;}
const uint8_t *signin_key(int i){return keys[i];}
const char *signin_name(int i){return i?"Second":"First";}
void signin_social_received(const uint8_t key[32],const CloudSocial *data){(void)data;memcpy(saved_key,key,32);saves++;}
int fixture_social_request(const uint8_t key[32],const char *action,const char *username,const char *server,const char *kind,const char *invite,CloudSocial *data,char error[96],CloudCancel cancel,void *ctx) {
    (void)username;(void)server;(void)kind;(void)invite;(void)error;SDL_AtomicAdd(&calls,1);int identity=key[0];
    while(SDL_AtomicGet(&gate)){if(cancel(ctx))return CLOUD_ERROR;SDL_Delay(1);}
    assert(identity==key[0]);memset(data,0,sizeof *data);
    if(!strcmp(action,"friend_block")){data->nblocked=1;strcpy(data->blocked[0],"Friend");strcpy(data->notice,"Player blocked.");}
    else {data->nfriends=1;strcpy(data->friends[0],"Friend");data->nrequests=1;data->incoming[0]=1;strcpy(data->requests[0],identity==1?"FirstRequest":"SecondRequest");}
    return 0;
}
static void wait_done(SocialUI *u,const uint8_t *key) {
    uint32_t start=SDL_GetTicks();
    do {social_ui_tick(u,key,1,1);assert(SDL_GetTicks()-start<3000u);SDL_Delay(1);}while(u->thread||u->queued||u->panel.loading);
}
int main(void) {
    assert(!SDL_Init(SDL_INIT_EVENTS|SDL_INIT_TIMER));char token[65];memset(token,'a',64);token[64]=0;
    cloud_register(keys[0],token);cloud_register(keys[1],token);
    SocialUI u={0};SDL_AtomicSet(&gate,1);social_ui_tick(&u,keys[0],1,1);assert(u.thread);
    social_ui_open(&u,keys[0],"game.example:29870");assert(u.panel.open&&u.panel.loading);
    SDL_AtomicSet(&gate,0);wait_done(&u,keys[0]);assert(saves==1&&saved_key[0]==1&&social_inbox_pending(&u.inbox)==1);
    SDL_AtomicSet(&gate,1);u.next_poll=SDL_GetTicks()-1;social_ui_tick(&u,keys[0],1,1);assert(u.thread&&u.panel.loading);
    u.panel.action=3;u.panel.row=4;assert(!social_ui_input(&u,AP_ACCEPT));
    social_ui_close(&u);social_ui_open(&u,keys[1],"");assert(u.panel.open);
    SDL_AtomicSet(&gate,0);wait_done(&u,keys[1]);assert(saved_key[0]==2&&!strcmp(u.panel.data.requests[0],"SecondRequest"));
    u.panel.tab=0;u.panel.action=3;u.panel.row=4;assert(!social_ui_input(&u,AP_ACCEPT)&&u.panel.confirm);
    u.next_poll=SDL_GetTicks()-1;social_ui_tick(&u,keys[1],1,1);assert(!u.thread); /* refresh cannot replace a confirmation */
    assert(social_ui_input(&u,AP_ACCEPT)==1);wait_done(&u,keys[1]);assert(u.panel.data.nblocked==1&&!strcmp(u.panel.status,"Player blocked."));
    const char *shot=SDL_getenv("OFP_SOCIAL_SCREENSHOT");
    if(shot){
        u.panel.tab=3;u.panel.action=0;
        SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,384,256,32,SDL_PIXELFORMAT_RGBA32);assert(surface);
        SDL_Renderer *renderer=SDL_CreateSoftwareRenderer(surface);assert(renderer);
        Theme theme={0};assert(!theme_load(renderer,&theme,"default"));assert(!ui_init(renderer));ui_set_theme(&theme);
        SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);social_ui_draw(renderer,&u,384,256);SDL_RenderPresent(renderer);
        assert(!SDL_SaveBMP(surface,shot));ui_shutdown();ui_set_theme(NULL);theme_free(&theme);SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
    }
    int before=SDL_AtomicGet(&calls);u.next_poll=SDL_GetTicks()-1;social_ui_tick(&u,keys[1],0,0);assert(!u.panel.open&&!u.thread&&SDL_AtomicGet(&calls)==before); /* auto-start closes focus and stops polling */
    social_ui_open(&u,keys[1],"");signed_count=0;social_ui_tick(&u,NULL,1,1);assert(!u.panel.open&&!u.has_context&&!social_inbox_pending(&u.inbox));
    social_ui_shutdown(&u);SDL_Quit();puts("social async: opening during refresh, account isolation, cancellation, confirmation, sign-out and silent match behavior passed");return 0;
}
