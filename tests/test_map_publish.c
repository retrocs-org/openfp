/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include "common/http.h"
#include "platform/sdl2/map_publish.h"
#include "common/map_origin.h"
static SDL_atomic_t entered,gate;static int status=200,signed_in=1;static char sent[4096];
int fixture_session(const uint8_t key[32],char session[65]){if(!key||!signed_in)return 0;memset(session,'a',64);session[64]=0;return 1;}
int fixture_account(const uint8_t key[32]){return key&&signed_in;}
char *maps_read(const char *path){FILE *f=fopen(path,"rb");if(!f)return NULL;char *t=calloc(1,210000);assert(t);size_t n=fread(t,1,209999,f);t[n]=0;fclose(f);return t;}
int fixture_transport(const char *url,const char *body,char *out,size_t cap,int timeout,HttpCancel cancel,void *ctx){assert(timeout<=15000);if(signed_in)assert(strstr(url,"/account/api/"));else {assert(!strstr(url,"/account/api/")&&strstr(body,"action=map_upload")&&!strstr(body,"session="));}snprintf(sent,sizeof sent,"%s",body);SDL_AtomicSet(&entered,1);while(SDL_AtomicGet(&gate)){if(cancel&&cancel(ctx))return HTTP_CANCELLED;SDL_Delay(1);}snprintf(out,cap,status==200?"id=10\nseries=9\nrevision=2\n":"error=This map changed in another window.\n");return status;}
static void finish(const uint8_t *key,char message[96]){Uint32 at=SDL_GetTicks();while(map_publish_busy()){map_publish_poll(TEST_DIR "/map.ofpmap",key,message);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}}
int main(void){assert(!SDL_Init(0));char path[]=TEST_DIR "/map.ofpmap",origin_path[]=TEST_DIR "/map.ofpmap.origin",message[96];uint8_t key[32]={1},other[32]={2};MapOrigin origin;
 FILE *f=fopen(path,"wb");assert(f);fputs("OFPMAP 1\nname=Fixture\ntiles\n",f);fclose(f);remove(origin_path);
 SDL_AtomicSet(&gate,1);assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));Uint32 at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}assert(!map_origin_read(path,&origin));
 at=SDL_GetTicks();map_publish_cancel();finish(key,message);assert(SDL_GetTicks()-at<500&&!map_origin_read(path,&origin));
 SDL_AtomicSet(&gate,0);assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));finish(key,message);assert(map_origin_read(path,&origin)&&origin.series==9&&origin.id==10&&origin.revision==2);assert(strstr(sent,"series=0"));
 assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));finish(key,message);assert(strstr(sent,"series=9")&&strstr(sent,"expected=10"));
 status=409;assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));finish(key,message);assert(strstr(message,"another window"));status=200;
 remove(origin_path);assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));finish(other,message);assert(!map_origin_read(path,&origin));
 signed_in=0;assert(!map_publish_start(path,key,"https://openfp.retrocs.org/api/","Fixture",0,message));finish(key,message);assert(strstr(message,"UNVERIFIED")&&!map_origin_read(path,&origin));map_publish_shutdown();remove(path);SDL_Quit();puts("Native map publication: background cancellation, revisions, stale edits and account isolation passed");return 0;}
