/* SPDX-License-Identifier: MIT */
#ifndef OFP_SOCIAL_UI_H
#define OFP_SOCIAL_UI_H
#include <SDL.h>
#include "common/social_panel.h"
typedef struct {
    SocialPanel panel;SocialRequest request;CloudSocial reply;CloudInvite join;
    SocialInbox inbox;uint8_t context[32];int has_context;
    SDL_Thread *thread;SDL_atomic_t cancel,done;
    unsigned generation,request_generation;int result,queued;
    uint32_t next_poll;char error[96];
} SocialUI;
void social_ui_open(SocialUI *ui,const uint8_t key[32],const char *server);
void social_ui_poll(SocialUI *ui);
void social_ui_tick(SocialUI *ui,const uint8_t *key,int allow_network,int menu_active);
int social_ui_input(SocialUI *ui,int nav);
void social_ui_draw(SDL_Renderer *renderer,const SocialUI *ui,int w,int h);
void social_ui_badge(SDL_Renderer *renderer,const SocialUI *ui,int w,int h);
void social_ui_close(SocialUI *ui);
void social_ui_shutdown(SocialUI *ui);
#endif
