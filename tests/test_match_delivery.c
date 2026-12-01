/* SPDX-License-Identifier: MIT */
/* Exercise the daemon's actual report builder/retry path without a cloud server. */
#define main daemon_main
#define http_request_idle delivery_request
#define net_ms delivery_ms
#include "../src/server/main.c"
#undef main
#include <assert.h>
static uint32_t clock_ms=1000;
static int attempt;
uint32_t delivery_ms(void){return clock_ms;}
int delivery_request(const char *url,const char *body,char *reply,size_t cap,int timeout,void (*idle)(void *),void *ctx){
    (void)idle;(void)ctx;assert(!strcmp(url,"https://example.invalid/api/")&&timeout==15000);
    assert(strstr(body,"action=match_delivery")&&strstr(body,"owner_token=")&&strstr(body,"server_id="));
    attempt++;if(attempt==1)return 503;
    if(attempt==2){snprintf(reply,cap,"ok match 12");return 200;}
    const char *event=strstr(body,"event_id=");assert(event);event+=9;
    snprintf(reply,cap,"ok delivery %.*s 12\n",32,event);return 200;
}
int main(void){
    char file[600];snprintf(file,sizeof file,"%s/owner",TEST_DIR);config_defaults(&st);st.share_replays=0;st.port=29998;snprintf(st.owner_file,sizeof st.owner_file,"%s",file);strcpy(st.listing_url,"https://example.invalid/api/");
    strcpy(owner.id,"11111111111111111111111111111111");memset(owner.credential,'2',64);owner.credential[64]=0;
    assert(!outbox_open(&outbox,file));have_outbox=1;
    MatchResult r={0};r.players=1;r.bot[0]=1;r.winner=TEAM_PLAYER;r.won[0]=1;r.ticks=300;
    share_match(&srv,&r,NULL);assert(!pending_match&&outbox.count==1);
    OutboxRecord record;assert(outbox_peek(&outbox,&record)==1);assert(!strstr(record.body,"owner_token=")&&!strstr(record.body,"server_id="));char event[33];strcpy(event,record.event);outbox_record_free(&record);
    send_pending_match();assert(attempt==1&&outbox.count==1);
    clock_ms+=600000;send_pending_match();assert(attempt==2&&outbox.count==1);
    // The queue survives an unrecognised HTTP 200 and a runtime/credential change.
    owner.credential[0]='3';srv.server_id[0]=9;
    clock_ms+=600000;send_pending_match();assert(attempt==3&&outbox.count==0);
    share_match(&srv,&r,NULL);assert(outbox_peek(&outbox,&record)==1&&strcmp(event,record.event));outbox_record_free(&record);
    send_pending_match();assert(outbox.count==0);
    rmdir(outbox.path);puts("match delivery: actual daemon queues without credentials, retries outage/unknown acknowledgement, then removes only acknowledged events");return 0;
}
