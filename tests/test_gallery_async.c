/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "common/http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/sdl2/gallery.h"
#include "platform/sdl2/ui.h"
#include "common/map_origin.h"
static HttpCancel transfer_stop;static void *transfer_ctx;
static SDL_atomic_t entered, release_gate, requests;
static char map[210000];static int unwritable;
const char *maps_user_dir(void) { return unwritable?TEST_DIR "/missing/":TEST_DIR "/"; }
int fixture_http_init(void) { return 0; }
int fixture_http_request(const char *url,const char *body,char *out,size_t cap,int timeout)
{
    (void)body; assert(timeout>0);SDL_AtomicAdd(&requests,1);
    if(strstr(url,"slow")){SDL_AtomicSet(&entered,1);while(!SDL_AtomicGet(&release_gate)){if(transfer_stop&&transfer_stop(transfer_ctx))return HTTP_CANCELLED;SDL_Delay(1);}}
    if(strstr(url,"fail"))return 503;
    if(strstr(url,"versions")&&strstr(url,"action=maps"))snprintf(out,cap,"# OFP_GALLERY 2\t0\n1\tVersion one\tCreator\tdesert\tday\t100\t0\tflag\t9\t1\t2\t1\t2\n");
    else if(strstr(url,"catalog")&&strstr(url,"action=maps")) {
        if(strstr(url,"offset=120"))snprintf(out,cap,"# OFP_GALLERY 2\t0\n121\tOlder map\tExplorer\twinter\tday\t100\t3\thardpoint\n");
        else snprintf(out,cap,"# OFP_GALLERY 2\t1\n1\tFirst\tPilot\tdesert\tday\t100\t2\tflag\n");
    }
    else if(strstr(url,"action=maps"))snprintf(out,cap,"1\tFirst\tPilot\tdesert\tday\t100\t2\n2\tSecond\tPilot\tdesert\tday\t100\t2\n");
    else snprintf(out,cap,"%s",strstr(url,"invalid")?"not a map":map);
    return 200;
}
static void wait_done(Gallery *g,const char *url)
{
    Uint32 at=SDL_GetTicks();do{gallery_poll(g,url);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}while(g->loading);
}
int main(void)
{
    Gallery g={0};FILE *f=fopen(TEST_MAP,"rb");size_t n;Uint32 at;int before,rc=0;
    assert(f);n=fread(map,1,sizeof map-1,f);map[n]=0;fclose(f);assert(!SDL_Init(0));
    assert(!gallery_fetch(&g,"http://slow/"));
    at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    /* Drawing and cancelling never wait on the HTTP worker. */
    SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,384,216,32,SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *r=SDL_CreateSoftwareRenderer(s);Theme theme={0};assert(r);assert(!theme_load(r,&theme,"default"));assert(!ui_init(r));ui_set_theme(&theme);before=SDL_AtomicGet(&requests);
    for(int i=0;i<20;i++)gallery_draw(r,&g,"http://draw-must-not-fetch/",384,216,0);
    assert(before==SDL_AtomicGet(&requests));at=SDL_GetTicks();assert(!gallery_key(&g,SDL_SCANCODE_ESCAPE,"http://slow/"));
    assert(SDL_GetTicks()-at<100&&!g.loading&&!g.n);assert(gallery_key(&g,SDL_SCANCODE_ESCAPE,"")==GAL_BACK);
    assert(!gallery_fetch(&g,"http://fresh/"));SDL_AtomicSet(&release_gate,1);wait_done(&g,"http://fresh/");
    assert(g.n==2&&g.shown==0);gallery_key(&g,SDL_SCANCODE_DOWN,"http://fresh/");wait_done(&g,"http://fresh/");assert(g.sel==1&&g.shown==1);
    gallery_key(&g,SDL_SCANCODE_RETURN,"http://fresh/");at=SDL_GetTicks();while(g.loading){int v=gallery_poll(&g,"http://fresh/");if(v)rc=v;SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}
    assert(rc==GAL_SAVED);f=fopen(g.saved_path,"rb");assert(f);fclose(f);remove(g.saved_path);
    /* A cancelled download must not create a file, even after HTTP succeeds. */
    SDL_AtomicSet(&entered,0);SDL_AtomicSet(&release_gate,0);g.saved_path[0]=0;
    gallery_key(&g,SDL_SCANCODE_RETURN,"http://slow/");at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    gallery_cancel(&g);SDL_AtomicSet(&release_gate,1);for(int i=0;i<100;i++){assert(gallery_poll(&g,"http://fresh/")==GAL_NOTHING);SDL_Delay(1);}assert(!g.saved_path[0]);
    gallery_key(&g,SDL_SCANCODE_RETURN,"http://invalid/");wait_done(&g,"http://invalid/");assert(strstr(g.status,"INVALID")&&!g.saved_path[0]);
    unwritable=1;gallery_key(&g,SDL_SCANCODE_RETURN,"http://fresh/");wait_done(&g,"http://fresh/");assert(strstr(g.status,"CANNOT SAVE"));unwritable=0;
    gallery_fetch(&g,"http://fail/");wait_done(&g,"http://fail/");assert(strstr(g.status,"FAILED"));
    gallery_fetch(&g,"http://fresh/");wait_done(&g,"http://fresh/");assert(g.n==2&&g.shown==0);
    gallery_fetch(&g,"http://catalog/");wait_done(&g,"http://catalog/");assert(g.paged&&g.has_more&&g.page==0);
    gallery_key(&g,SDL_SCANCODE_PAGEDOWN,"http://catalog/");wait_done(&g,"http://catalog/");assert(g.page==1&&!g.has_more&&g.e[0].id==121);
    assert(gallery_key(&g,SDL_SCANCODE_F,"http://catalog/")==GAL_CHANGED&&gallery_favorite(&g,121));
    Settings settings={0};Gallery restored={0};gallery_store(&g,&settings);gallery_restore(&restored,&settings);assert(gallery_favorite(&restored,121));
    snprintf(settings.listing,sizeof settings.listing,"http://different-gallery/");gallery_restore(&restored,&settings);assert(!restored.nfavs);
    gallery_key(&g,SDL_SCANCODE_PAGEUP,"http://catalog/");wait_done(&g,"http://catalog/");assert(g.page==0);
    gallery_key(&g,SDL_SCANCODE_TAB,"http://catalog/");assert(g.filters_open);
    assert(gallery_key(&g,SDL_SCANCODE_RIGHT,"http://catalog/")==GAL_CHANGED);wait_done(&g,"http://catalog/");assert(g.world_filter==1&&g.page==0);
    gallery_key(&g,SDL_SCANCODE_ESCAPE,"http://catalog/");assert(!g.filters_open);
    gallery_search(&g,"http://catalog/","Explorer");wait_done(&g,"http://catalog/");assert(!strcmp(g.search,"Explorer"));
    g.favorites_only=1;g.nfavs=0;gallery_fetch(&g,"http://catalog/");assert(!g.loading&&!g.n&&strstr(g.status,"FAVOURITES"));
    g.favorites_only=g.world_filter=0;g.search[0]=0;
    gallery_fetch(&g,"http://versions/");wait_done(&g,"http://versions/");assert(g.e[0].series==9&&g.e[0].revision==1&&g.e[0].latest==2&&g.e[0].verified&&g.e[0].update);
    gallery_key(&g,SDL_SCANCODE_RETURN,"http://versions/");wait_done(&g,"http://versions/");char first_path[1100];snprintf(first_path,sizeof first_path,"%s",g.saved_path);MapOrigin old,newer;assert(map_origin_read(first_path,&old)&&old.id==1&&old.revision==1);
    gallery_key(&g,SDL_SCANCODE_U,"http://versions/");wait_done(&g,"http://versions/");assert(strcmp(first_path,g.saved_path)&&map_origin_read(g.saved_path,&newer)&&newer.id==2&&newer.revision==2);assert(map_origin_read(first_path,&old)&&old.revision==1);
    char origin_file[1200];snprintf(origin_file,sizeof origin_file,"%s.origin",first_path);remove(origin_file);remove(first_path);snprintf(origin_file,sizeof origin_file,"%s.origin",g.saved_path);remove(origin_file);remove(g.saved_path);
    SDL_AtomicSet(&entered,0);SDL_AtomicSet(&release_gate,0);assert(!gallery_fetch(&g,"http://slow/"));
    at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    at=SDL_GetTicks();gallery_shutdown();assert(SDL_GetTicks()-at<500);ui_shutdown();ui_set_theme(NULL);theme_free(&theme);SDL_DestroyRenderer(r);SDL_FreeSurface(s);SDL_Quit();puts("Gallery: nonblocking draw/cancel, stale response, download validation and retry passed");return 0;
}

int fixture_http_cancel(const char *url,const char *body,char *out,size_t cap,int timeout,HttpCancel cancel,void *ctx) {
    transfer_stop=cancel;transfer_ctx=ctx;
    if(cancel && cancel(ctx))return HTTP_CANCELLED;
    int rc=fixture_http_request(url,body,out,cap,timeout);
    return cancel && cancel(ctx)?HTTP_CANCELLED:rc;
}
