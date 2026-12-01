/* SPDX-License-Identifier: MIT */
/* Exercise the bounded verification worker without an external account service. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "server/cloud_auth.h"
#include "common/cloud.h"
#include "common/http.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int blocked, entered, status = 200, delegated=1, disconnected, transferred;
static int event_calls,event_fail=1;static char event_id[33];
static ServerOwner machine;static uint8_t server_id[16]={1};
int http_has_tls(void) { return 1; }
int http_init(void) { return 0; }
int http_request(const char *url, const char *body, char *out, size_t cap, int timeout) {
    CHECK(!strcmp(url,CLOUD_API)&&timeout==3000);
    CHECK(strstr(body,"owner_server=")&&strstr(body,"owner_token=")&&strstr(body,"server_id="));
    CHECK(!strstr(body,"password=")&&!strstr(body,"session="));
    if(strstr(body,"action=server_event")) {
        pthread_mutex_lock(&gate);event_calls++;int fail=event_fail;event_fail=0;pthread_mutex_unlock(&gate);
        char id[33];
        const char *at=strstr(body,"event_id=");CHECK(at);memcpy(id,at+9,32);id[32]=0;
        if(event_id[0])CHECK(!strcmp(event_id,id));else snprintf(event_id,sizeof event_id,"%s",id);
        CHECK(strstr(body,"event=kick")&&strstr(body,"target=cccccccccccccccccccccccccccccccc"));
        snprintf(out,cap,"status=recorded\n");return fail?503:200;
    }
    if(strstr(body,"action=server_")) {
        pthread_mutex_lock(&gate);int admin=delegated,bad=disconnected,moved=transferred;pthread_mutex_unlock(&gate);
        snprintf(out,cap,"owner=%s\nowner_name=Owner\nexpires=4102444800\nadmins=%d\nadmin0=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n",moved?"cccccccccccccccccccccccccccccccc":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",admin);
        return bad?403:200;
    }
    CHECK(strstr(body,"action=verify")&&strstr(body,"nonce=")&&strstr(body,"key_id="));
    pthread_mutex_lock(&gate);
    entered = 1;
    while (blocked) pthread_cond_wait(&wake, &gate);
    pthread_mutex_unlock(&gate);
    snprintf(out, cap, "id=0123456789abcdef0123456789abcdef\nusername=Pilot\n");
    return status;
}
static int verify(unsigned n) {
    char ticket[65], account[33], name[NET_NAME]; uint8_t sid[16] = {1}, kid[16] = {2};
    snprintf(ticket, sizeof ticket, "%064x", n);
    int result = server_cloud_verify(NULL, ticket, sid, n, kid, account, name);
    if (result == 1) CHECK(!strcmp(name, "Pilot") && !strcmp(account, "0123456789abcdef0123456789abcdef"));
    return result;
}
int main(void) {
    uint32_t at; int result;
    snprintf(machine.id,sizeof machine.id,"%032x",1);snprintf(machine.credential,sizeof machine.credential,"%064x",2);
    blocked = 1;
    CHECK(!server_cloud_start(&machine,server_id,TEST_DIR "/worker-owner.ini",NULL));
    CHECK(server_cloud_health().expires_at==4102444800ULL);
    CHECK(verify(1) == 0);
    at = net_ms();
    for (;;) {
        pthread_mutex_lock(&gate); int ready = entered; pthread_mutex_unlock(&gate);
        if (ready) break;
        CHECK(net_ms() - at < 2000); net_sleep(1);
    }
    at = net_ms(); CHECK(verify(1) == 0); CHECK(net_ms() - at < 1000);
    for (unsigned i = 2; i <= 16; i++) CHECK(verify(i) == 0);
    CHECK(verify(17) == -1); /* bounded queue, no blocking on a busy account service */
    pthread_mutex_lock(&gate); blocked = 0; pthread_cond_signal(&wake); pthread_mutex_unlock(&gate);
    server_cloud_stop();
    CHECK(!server_cloud_start(&machine,server_id,TEST_DIR "/worker-owner.ini",NULL));
    for (unsigned i = 1; i <= 40; i++) {
        at = net_ms();
        do { result = verify(i); if (!result) net_sleep(1); CHECK(net_ms() - at < 2000); } while (!result);
        CHECK(result == 1); /* consumed results must free slots for reconnects */
    }
    server_cloud_event(NULL,"kick","bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","cccccccccccccccccccccccccccccccc","Fixture reason & test",0,event_id);
    CHECK(!server_cloud_result(NULL,event_id,"completed"));
    at=net_ms();for(;;){pthread_mutex_lock(&gate);int done=event_calls>=2;pthread_mutex_unlock(&gate);if(done)break;CHECK(net_ms()-at<5000);net_sleep(1);}
    CHECK(server_cloud_role(NULL,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")==2);
    CHECK(server_cloud_role(NULL,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")==1);
    CHECK(!server_cloud_role(NULL,"Owner")); /* display names never grant a role */
    pthread_mutex_lock(&gate);delegated=0;pthread_mutex_unlock(&gate);
    at=net_ms();while(server_cloud_role(NULL,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")){CHECK(net_ms()-at<2500);net_sleep(1);}
    CHECK(server_cloud_role(NULL,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")==2);
    pthread_mutex_lock(&gate);transferred=1;pthread_mutex_unlock(&gate);
    at=net_ms();while(server_cloud_role(NULL,"cccccccccccccccccccccccccccccccc")!=2){CHECK(net_ms()-at<2500);net_sleep(1);}
    CHECK(!server_cloud_role(NULL,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    pthread_mutex_lock(&gate);disconnected=1;pthread_mutex_unlock(&gate);
    at=net_ms();while(!server_cloud_revoked()){CHECK(net_ms()-at<2500);net_sleep(1);}CHECK(!server_cloud_role(NULL,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    server_cloud_stop();disconnected=0;status = 403;
    CHECK(!server_cloud_start(&machine,server_id,TEST_DIR "/worker-owner.ini",NULL)); at = net_ms();
    do { result = verify(41); if (!result) net_sleep(1); CHECK(net_ms() - at < 2000); } while (!result);
    CHECK(result == -1); server_cloud_stop();
    puts("cloud worker: nonblocking admission, queue bound, repeated reconnects, rejection and shutdown passed");
    return 0;
}

int http_request_cancel(const char *url,const char *body,char *out,size_t cap,int timeout,HttpCancel cancel,void *ctx) {
    if(cancel&&cancel(ctx))return HTTP_CANCELLED;
    return http_request(url,body,out,cap,timeout);
}
