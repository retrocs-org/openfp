/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include "platform/sdl2/replay_library.h"
#include "common/http.h"
#undef replay_info_cached
int replay_info_cached(const char *,ReplayInfo *);
static HttpCancel transfer_stop;static void *transfer_ctx;
static SDL_atomic_t entered,release_gate,gate_scan,gate_http;
static char replay[400000];
int fixture_replay_info(const char *path,ReplayInfo *out)
{
    if(SDL_AtomicGet(&gate_scan)){SDL_AtomicSet(&entered,1);while(!SDL_AtomicGet(&release_gate))SDL_Delay(1);}
    return replay_info_cached(path,out);
}
int fixture_http_init(void){return 0;}
int fixture_http_request(const char *url,const char *body,char *out,size_t cap,int timeout)
{
    (void)body;assert(timeout>0);
    if(SDL_AtomicGet(&gate_http)){SDL_AtomicSet(&entered,1);while(!SDL_AtomicGet(&release_gate)){if(transfer_stop&&transfer_stop(transfer_ctx))return HTTP_CANCELLED;SDL_Delay(1);}}
    if(strstr(url,"fail"))return 503;
    snprintf(out,cap,"%s",strstr(url,"action=matches")?"[{\"id\":12,\"has_replay\":1}]":replay);return 200;
}
static void wait_entered(void){Uint32 at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}}
static void wait_library(ReplayLibrary *l){Uint32 at=SDL_GetTicks();while(l->loading){replay_library_poll(l);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}}
static void write_file(const char *p,const char *text){FILE *f=fopen(p,"wb");assert(f);fputs(text,f);assert(!fclose(f));}
int main(void)
{
    static ReplayLibrary library;char path[1200],status[128]="";ReplayMeta meta={0};FILE *f;size_t n;Uint32 at;int result=0;
    assert(!SDL_Init(0));f=fopen(TEST_REPLAY,"rb");assert(f);n=fread(replay,1,sizeof replay-1,f);replay[n]=0;fclose(f);
    write_file(TEST_DIR "/named.ofprep",replay);strcpy(meta.title,"Winter showdown");meta.favorite=1;assert(!replay_meta_write(TEST_DIR "/named.ofprep",&meta));
    write_file(TEST_DIR "/other.ofprep",replay);SDL_AtomicSet(&gate_scan,1);
    assert(!replay_library_start(&library,TEST_DIR,TEST_DIR "/missing",TEST_DIR "/last.ofprep"));wait_entered();
    at=SDL_GetTicks();for(int i=0;i<1000;i++)assert(!replay_library_poll(&library));replay_library_cancel(&library);assert(SDL_GetTicks()-at<100&&!library.loading);
    assert(!replay_library_start(&library,TEST_DIR,TEST_DIR "/missing",TEST_DIR "/last.ofprep"));SDL_AtomicSet(&release_gate,1);wait_library(&library);
    assert(library.count==2&&library.entries[0].favorite&&!strcmp(library.entries[0].title,"Winter showdown"));
    assert(replay_library_match(&library.entries[0],"SHOWDOWN",1,"",""));assert(!replay_library_match(&library.entries[1],"",1,"",""));
    assert(replay_library_match(&library.entries[0],"",0,library.entries[0].info.map,library.entries[0].info.mode));assert(!replay_library_match(&library.entries[0],"absent",0,"",""));
    SDL_AtomicSet(&entered,0);SDL_AtomicSet(&release_gate,0);SDL_AtomicSet(&gate_http,1);
    assert(!replay_fetch_start("http://slow/","server.example",29870,TEST_DIR));wait_entered();at=SDL_GetTicks();replay_fetch_cancel();assert(SDL_GetTicks()-at<100&&!replay_fetch_busy());
    assert(!replay_fetch_start("http://fresh/","server.example",29870,TEST_DIR));SDL_AtomicSet(&release_gate,1);at=SDL_GetTicks();
    while(!result){result=replay_fetch_poll(path,sizeof path,status);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}assert(result==1);Replay loaded={0};assert(!replay_load(&loaded,path));replay_free(&loaded);remove(path);
    { char original[sizeof replay];memcpy(original,replay,sizeof replay);
      for(int version=1;version<=2;version++)for(int crlf=0;crlf<=1;crlf++) {
        size_t atout=0;for(size_t i=0;original[i];i++){if(crlf&&original[i]=='\n')replay[atout++]='\r';replay[atout++]=original[i];assert(atout+1<sizeof replay);}replay[atout]=0;replay[10]=(char)('0'+version);
        result=0;assert(!replay_fetch_start("http://line-endings/","server.example",29870,TEST_DIR));at=SDL_GetTicks();
        while(!result){result=replay_fetch_poll(path,sizeof path,status);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}assert(result==1);assert(!replay_load(&loaded,path));replay_free(&loaded);remove(path);
      }
      strcpy(replay,"OFPREPLAY 2\r\nnot a replay\r\n");result=0;assert(!replay_fetch_start("http://malformed/","server.example",29870,TEST_DIR));at=SDL_GetTicks();
      while(!result){result=replay_fetch_poll(path,sizeof path,status);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}assert(result==-1);
      memcpy(replay,original,sizeof replay);
    }
    /* More files than one page: an old unique title must remain searchable. */
    for(int i=0;i<150;i++){snprintf(path,sizeof path,TEST_DIR "/old-%03d.ofprep",i);write_file(path,replay);}
    strcpy(meta.title,"Oldest needle");meta.favorite=0;assert(!replay_meta_write(TEST_DIR "/old-000.ofprep",&meta));
    assert(!replay_library_query(&library,TEST_DIR,TEST_DIR "/missing",TEST_DIR "/last.ofprep","",0,"","",1));wait_library(&library);assert(library.total==152&&library.count==24&&library.page==1);
    assert(!replay_library_query(&library,TEST_DIR,TEST_DIR "/missing",TEST_DIR "/last.ofprep","needle",0,"","",0));wait_library(&library);assert(library.total==1&&library.count==1&&strstr(library.entries[0].path,"old-000"));
    for(int i=0;i<150;i++){char cache[1300];snprintf(path,sizeof path,TEST_DIR "/old-%03d.ofprep",i);remove(path);snprintf(cache,sizeof cache,"%s.ofpinfo",path);remove(cache);snprintf(cache,sizeof cache,"%s.meta",path);remove(cache);}
    result=0;assert(!replay_fetch_start("http://fail/","server.example",29870,TEST_DIR));at=SDL_GetTicks();while(!result){result=replay_fetch_poll(path,sizeof path,status);SDL_Delay(1);assert(SDL_GetTicks()-at<3000);}assert(result==-1&&strstr(status,"UNAVAILABLE"));
    SDL_AtomicSet(&entered,0);SDL_AtomicSet(&release_gate,0);assert(!replay_fetch_start("http://slow/","server.example",29870,TEST_DIR));wait_entered();
    at=SDL_GetTicks();replay_fetch_shutdown();assert(SDL_GetTicks()-at<500);
    replay_library_shutdown();remove(TEST_DIR "/named.ofprep");remove(TEST_DIR "/named.ofprep.meta");remove(TEST_DIR "/other.ofprep");SDL_Quit();puts("Replay workers: nonblocking scan, cancellation, queued retry, filters and validated download passed");return 0;
}

int fixture_http_cancel(const char *url,const char *body,char *out,size_t cap,int timeout,HttpCancel cancel,void *ctx) {
    transfer_stop=cancel;transfer_ctx=ctx;
    if(cancel && cancel(ctx))return HTTP_CANCELLED;
    int rc=fixture_http_request(url,body,out,cap,timeout);
    return cancel && cancel(ctx)?HTTP_CANCELLED:rc;
}
