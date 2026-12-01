/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "platform/sdl2/netui.h"
#include "common/http.h"
#include "platform/sdl2/ui.h"
static HttpCancel transfer_stop;static void *transfer_ctx;
static SDL_atomic_t entered, release_gate;
int fixture_http_init(void) { return 0; }
int fixture_http_request(const char *url, const char *body, char *out, size_t cap, int timeout)
{
    (void)body; assert(timeout > 0);
    if (strstr(url,"slow")) { SDL_AtomicSet(&entered,1); while (!SDL_AtomicGet(&release_gate)){if(transfer_stop&&transfer_stop(transfer_ctx))return HTTP_CANCELLED;SDL_Delay(1);} }
    if (strstr(url,"fail")) return 503;
    snprintf(out,cap,"127.0.0.1\t29870\t%s\t1\t8\t0\t0\tversus\tdesert\tMap\t0\t10\t\tflag\t1000\n",strstr(url,"slow")?"STALE":"FRESH");
    return 200;
}
static int finish(Browser *b)
{
    Uint32 at=SDL_GetTicks(); int result;
    do { result=browser_async_poll(b); SDL_Delay(1); assert(SDL_GetTicks()-at<3000); } while (!result);
    return result;
}
static void filters(void)
{
    Browser b={0};b.n=4;b.need=2;
    for(int i=0;i<4;i++){b.e[i].build=net_build_id();b.e[i].max_players=8;strcpy(b.e[i].goal,"flag");b.e[i].ping=40-i*10;b.e[i].players=i;}
    b.e[0].build=0;b.e[1].players=7;b.e[2].password=1;strcpy(b.e[3].goal,"deathmatch");
    browser_view(&b);assert(b.shown==4);b.compatible_only=1;b.slots_only=1;browser_view(&b);assert(b.shown==2&&b.visible[0]==2&&b.visible[1]==3);
    b.password_filter=1;browser_view(&b);assert(b.shown==1&&b.sel==3);assert(browser_input(&b,IN_FIRE,0,NULL)==BR_JOIN&&b.sel==3);
    b.password_filter=2;browser_view(&b);assert(b.shown==1&&b.sel==2);browser_input(&b,IN_FIRE,0,NULL);assert(b.typing_pw);browser_input(&b,0,SDL_SCANCODE_ESCAPE,NULL);
    b.password_filter=0;b.goal_filter=4;browser_view(&b);assert(b.shown==1&&b.sel==3);b.goal_filter=1;b.password_filter=1;browser_view(&b);assert(!b.shown&&browser_input(&b,IN_FIRE,0,NULL)==BR_NOTHING);
    b.compatible_only=b.slots_only=b.password_filter=b.goal_filter=0;b.sort=1;b.e[0].ping=0;browser_view(&b);assert(b.visible[0]==3&&b.visible[3]==0);
    b.sort=2;browser_view(&b);assert(b.visible[0]==1);b.sel=b.visible[0];browser_input(&b,IN_DOWN,0,NULL);assert(b.sel==3);
    browser_input(&b,0,SDL_SCANCODE_G,NULL);assert(b.filters_open);assert(browser_input(&b,0,SDL_SCANCODE_ESCAPE,NULL)==BR_NOTHING&&!b.filters_open);
    browser_input(&b,0,SDL_SCANCODE_G,NULL);browser_input(&b,0,SDL_SCANCODE_R,NULL);assert(!b.sort&&b.shown==4);browser_input(&b,0,SDL_SCANCODE_ESCAPE,NULL);
}
int main(void)
{
    Browser b={0}; Uint32 at; assert(!SDL_Init(0));SDL_setenv("OFP_TEST_PREF_PATH",TEST_PREF_DIR "/",1);filters();
    {
        Settings saved,loaded;settings_defaults(&saved);b.compatible_only=1;b.slots_only=1;b.password_filter=2;b.goal_filter=5;b.sort=2;
        assert(browser_store_preferences(&b,&saved));assert(!settings_save(&saved));settings_defaults(&loaded);assert(!settings_load(&loaded));
        memset(&b,0,sizeof b);browser_restore_preferences(&b,&loaded);assert(b.compatible_only&&b.slots_only&&b.password_filter==2&&b.goal_filter==5&&b.sort==2);
        assert(!browser_store_preferences(&b,&loaded));memset(&b,0,sizeof b);
    }
    { /* Restoring the screen must also restore the original letterbox origin. */
        SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,800,600,32,SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer *renderer=SDL_CreateSoftwareRenderer(surface); SDL_Rect before,after,view={8,6,274,204};
        assert(renderer); ui_set_logical(renderer,384,216,1); SDL_RenderGetViewport(renderer,&before);
        ui_viewport(renderer,&view);ui_screen_target(renderer);SDL_RenderGetViewport(renderer,&after);
        assert(!memcmp(&before,&after,sizeof before));
        ui_viewport(renderer,&view);ui_screen_target(renderer);SDL_RenderGetViewport(renderer,&after);
        assert(!memcmp(&before,&after,sizeof before));
        SDL_DestroyRenderer(renderer);SDL_FreeSurface(surface);
    }
    snprintf(b.e[0].name,sizeof b.e[0].name,"CACHED");b.n=1;
    assert(!browser_async_start(&b,"http://slow/","Pilot",0));
    at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    at=SDL_GetTicks();for(int i=0;i<1000;i++) assert(!browser_async_poll(&b));
    browser_async_cancel(&b);assert(SDL_GetTicks()-at<500 && !b.loading && !strcmp(b.e[0].name,"CACHED"));
    assert(!browser_async_start(&b,"http://fresh/","Pilot",0));
    strcpy(b.favs[0],"127.0.0.1:29870");b.nfavs=1;b.tab=1;
    SDL_AtomicSet(&release_gate,1);assert(finish(&b)==1);
    assert(b.n==1 && !strcmp(b.e[0].name,"FRESH") && b.e[0].fav && b.tab==1);
    assert(!browser_async_start(&b,"http://fail/","Pilot",0));assert(finish(&b)==-1 && !b.loading);
    assert(!browser_async_start(&b,"http://fresh/","Pilot",0));assert(finish(&b)==1);
    assert(!browser_async_start(&b,"http://fresh/","Pilot",0));browser_async_cancel(&b);
    at=SDL_GetTicks();while(SDL_GetTicks()-at<100){assert(!browser_async_poll(&b));SDL_Delay(1);}
    b.sort=2;b.password_filter=2;b.typing_pw=1;strcpy(b.pw,"fixture password");
    assert(!browser_async_start(&b,"http://fresh/","Pilot",0));assert(finish(&b)==1);
    assert(b.sort==2&&b.password_filter==2&&b.typing_pw&&!strcmp(b.pw,"fixture password"));
    strcpy(b.e[0].host,"192.0.2.1");assert(!browser_async_start(&b,"http://fresh/","Pilot",0));assert(finish(&b)==1);
    assert(!b.typing_pw&&!b.pw[0]);
    SDL_AtomicSet(&entered,0);SDL_AtomicSet(&release_gate,0);assert(!browser_async_start(&b,"http://slow/","Pilot",0));
    at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    at=SDL_GetTicks();browser_async_shutdown();assert(SDL_GetTicks()-at<500);SDL_Quit();puts("Browser worker: nonblocking poll/cancel, stale result rejection, queued refresh, retry and live favorites passed");return 0;
}

int fixture_http_cancel(const char *url,const char *body,char *out,size_t cap,int timeout,HttpCancel cancel,void *ctx) {
    transfer_stop=cancel;transfer_ctx=ctx;
    if(cancel && cancel(ctx))return HTTP_CANCELLED;
    int rc=fixture_http_request(url,body,out,cap,timeout);
    return cancel && cancel(ctx)?HTTP_CANCELLED:rc;
}
