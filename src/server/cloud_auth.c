/* SPDX-License-Identifier: MIT */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
/* One bounded HTTPS worker; the match loop never waits for account verification. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "server/cloud_auth.h"
#include "server/audit.h"
#include "common/cloud.h"
#include "common/http.h"
#ifndef _WIN32
#include <pthread.h>
static pthread_t worker;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
static int running,started,revoked;
static ServerOwner owner;
static uint8_t runtime_id[16];
static uint32_t refreshed,refresh_try;
static char owner_error[128];
static AuditQueue audit;
static uint32_t event_try;
static int upload_error,last_upload_status;
static uint64_t contact_at;
static unsigned verification_run;
int server_cloud_event(void *ctx,const char *action,const char *actor,const char *target,const char *reason,uint64_t expires,char event_id[33]) {
    AuditEvent event;uint8_t random[16];int rc=-1;(void)ctx;memset(&event,0,sizeof event);
    pthread_mutex_lock(&lock);
    if(started && !revoked) {
        net_random(random,sizeof random);cloud_hex(random,sizeof random,event.id);
        snprintf(event.action,sizeof event.action,"%s",action);snprintf(event.actor,sizeof event.actor,"%s",actor);
        snprintf(event.target,sizeof event.target,"%s",target);snprintf(event.reason,sizeof event.reason,"%s",reason);
        strcpy(event.outcome,"pending");event.occurred=(uint64_t)time(NULL);event.expires=expires;rc=audit_append(&audit,&event);
        if(!rc)snprintf(event_id,33,"%s",event.id);
    }
    pthread_mutex_unlock(&lock);return rc;
}
int server_cloud_result(void *ctx,const char *id,const char *outcome) {
    (void)ctx;pthread_mutex_lock(&lock);int rc=audit_finish(&audit,id,outcome);
    pthread_cond_signal(&ready);pthread_mutex_unlock(&lock);return rc;
}
int server_cloud_recover(int (*receipt)(const char *id)) {
    pthread_mutex_lock(&lock);int rc=audit.pending?audit_recover(&audit,receipt):0;
    pthread_cond_signal(&ready);pthread_mutex_unlock(&lock);return rc;
}
#ifndef SERVER_OWNER_REFRESH_MS
#define SERVER_OWNER_REFRESH_MS 10000u
#endif
static int permissions_fresh(void){return !revoked && owner.expires>(uint64_t)time(NULL) && (uint32_t)(net_ms()-refreshed)<45000u;}
const char *server_cloud_error(void){return owner_error;}
int server_cloud_revoked(void){int result;pthread_mutex_lock(&lock);result=revoked;pthread_mutex_unlock(&lock);return result;}
int server_cloud_role(void *ctx,const char *account){
    int role=0;(void)ctx;pthread_mutex_lock(&lock);
    if(started&&permissions_fresh()&&account&&account[0]) {
        if(!strcmp(account,owner.owner))role=2;
        else for(int i=0;i<owner.admins;i++)if(!strcmp(account,owner.admin[i]))role=1;
    }
    pthread_mutex_unlock(&lock);return role;
}
ServerCloudHealth server_cloud_health(void) {
    ServerCloudHealth h={0};pthread_mutex_lock(&lock);h.queued=audit.count;h.unfinished=audit.pending;
    h.contact_at=contact_at;h.expires_at=owner.expires;h.connected=started&&permissions_fresh();h.last_http=last_upload_status;
    if(audit.count){AuditEvent e;char file[128];if(audit_peek(&audit,&e,file)==1)h.oldest=e.occurred;}
    pthread_mutex_unlock(&lock);return h;
}
static struct {int state;uint32_t at;char ticket[65],account[33],name[NET_NAME];uint8_t sid[16],kid[16];uint64_t nonce;} jobs[16];
static void *work(void *unused) {
    (void)unused;pthread_mutex_lock(&lock);
    while(running){int i;char body[1400],reply[256],hex[65],account[33]="",name[NET_NAME]="";int valid;uint8_t decoded[16];
        if(owner.expires && owner.expires<=(uint64_t)time(NULL))revoked=1;
        if((uint32_t)(net_ms()-refresh_try)>=SERVER_OWNER_REFRESH_MS) {
            ServerOwner current=owner,next;char error[128];int result;
            pthread_mutex_unlock(&lock);result=server_owner_fetch(&current,runtime_id,0,&next,error);pthread_mutex_lock(&lock);
            refresh_try=net_ms();
            if(!result){owner=next;refreshed=net_ms();contact_at=(uint64_t)time(NULL);}
            else if(result==-2)revoked=1;
            memset(&current,0,sizeof current);memset(&next,0,sizeof next);
        }
        for(i=0;i<16;i++)if(jobs[i].state==1)break;
        if((i==16||verification_run>=4) && audit.count && (!event_try || (uint32_t)(net_ms()-event_try)>=2000u)) {
            AuditEvent event;char file[128],number[32];int status;
            if(audit_peek(&audit,&event,file)!=1){fprintf(stderr,"OpenFP: cannot read the administration journal; records retained.\n");event_try=net_ms();}
            else if(!strcmp(event.outcome,"pending")){event_try=net_ms();}
            else {
                snprintf(body,sizeof body,"action=server_event");server_owner_form(&owner,runtime_id,body,sizeof body);
                http_form(body,sizeof body,"event_id",event.id);http_form(body,sizeof body,"event",event.action);
                http_form(body,sizeof body,"actor",event.actor);http_form(body,sizeof body,"target",event.target);http_form(body,sizeof body,"reason",event.reason);http_form(body,sizeof body,"outcome",event.outcome);
                snprintf(number,sizeof number,"%llu",(unsigned long long)event.occurred);http_form(body,sizeof body,"occurred",number);
                snprintf(number,sizeof number,"%llu",(unsigned long long)event.expires);http_form(body,sizeof body,"expires",number);
                pthread_mutex_unlock(&lock);status=http_request(CLOUD_API,body,reply,sizeof reply,3000);pthread_mutex_lock(&lock);
                memset(body,0,sizeof body);event_try=net_ms();last_upload_status=status;
                verification_run=0;
                if(status!=200&&status!=upload_error)fprintf(stderr,"OpenFP: administration upload returned %d; journal record retained.\n",status);
                upload_error=status==200?0:status;
                if(status==200){contact_at=(uint64_t)time(NULL);if(!audit_ack(&audit,file))event_try=0;else fprintf(stderr,"OpenFP: journal acknowledgement failed; retrying safely.\n");}
                if(status==403)revoked=1;
                continue;
            }
        }
        if(i==16){struct timespec deadline;clock_gettime(CLOCK_REALTIME,&deadline);deadline.tv_sec++;
            pthread_cond_timedwait(&ready,&lock,&deadline);continue;}
        verification_run++;jobs[i].state=2;snprintf(body,sizeof body,"action=verify");
        http_form(body,sizeof body,"ticket",jobs[i].ticket);cloud_hex(jobs[i].sid,16,hex);http_form(body,sizeof body,"server_id",hex);
        cloud_hex(jobs[i].kid,16,hex);http_form(body,sizeof body,"key_id",hex);
        snprintf(hex,sizeof hex,"%08x%08x",(unsigned)(jobs[i].nonce>>32),(unsigned)jobs[i].nonce);http_form(body,sizeof body,"nonce",hex);
        server_owner_form(&owner,jobs[i].sid,body,sizeof body);
        pthread_mutex_unlock(&lock);
        valid=http_has_tls()&&http_request(CLOUD_API,body,reply,sizeof reply,3000)==200&&
            cloud_field(reply,"id",account,sizeof account)&&!cloud_unhex(account,decoded,16)&&cloud_field(reply,"username",name,sizeof name);
        memset(body,0,sizeof body);pthread_mutex_lock(&lock);
        snprintf(jobs[i].account,sizeof jobs[i].account,"%s",account);snprintf(jobs[i].name,sizeof jobs[i].name,"%s",name);
        if(valid)contact_at=(uint64_t)time(NULL);jobs[i].state=valid?3:-1;jobs[i].at=net_ms();
    }
    pthread_mutex_unlock(&lock);return NULL;
}
int server_cloud_start(const ServerOwner *credential,const uint8_t sid[16],const char *owner_file,int (*receipt)(const char *id)){
    if(started)return 0;
    owner_error[0]=0;
    if(!credential||!sid){snprintf(owner_error,sizeof owner_error,"Owner sign-in is required.");return -1;}
    if(audit_open(&audit,owner_file,credential->id)){snprintf(owner_error,sizeof owner_error,"Cannot open private administration journal beside owner_file.");return -1;}
    if(audit_recover(&audit,receipt)){snprintf(owner_error,sizeof owner_error,"Cannot reconcile pending moderation with the database.");return -1;}
    owner=*credential;memcpy(runtime_id,sid,16);revoked=0;
    if(server_owner_fetch(credential,sid,1,&owner,owner_error))return -1;
    refreshed=refresh_try=net_ms();contact_at=(uint64_t)time(NULL);
    if(!http_has_tls())return -1;
    http_init();memset(jobs,0,sizeof jobs);event_try=0;upload_error=last_upload_status=0;verification_run=0;running=1;
    if(pthread_create(&worker,NULL,work,NULL)){running=0;return -1;}started=1;return 0;
}
void server_cloud_stop(void){if(!started)return;pthread_mutex_lock(&lock);running=0;pthread_cond_signal(&ready);pthread_mutex_unlock(&lock);pthread_join(worker,NULL);started=0;memset(jobs,0,sizeof jobs);}
int server_cloud_verify(void *ctx,const char *ticket,const uint8_t sid[16],uint64_t nonce,const uint8_t kid[16],char account[33],char name[NET_NAME]){
    int i,result=0,free_slot=-1;uint8_t decoded[32];(void)ctx;if(!started||cloud_unhex(ticket,decoded,32))return -1;pthread_mutex_lock(&lock);
    if(revoked){pthread_mutex_unlock(&lock);return -1;}
    for(i=0;i<16;i++){
        if(jobs[i].state&&!strcmp(jobs[i].ticket,ticket)&&jobs[i].nonce==nonce&&!memcmp(jobs[i].sid,sid,16)&&!memcmp(jobs[i].kid,kid,16)){
            result=jobs[i].state==3?1:jobs[i].state<0?-1:0;
            if(result==1){snprintf(account,33,"%s",jobs[i].account);snprintf(name,NET_NAME,"%s",jobs[i].name);}
            /* Admission consumes the result. Retransmits from admitted clients are
             * handled before this hook; finished jobs must not block reconnects. */
            if(result) memset(&jobs[i],0,sizeof jobs[i]);
            pthread_mutex_unlock(&lock);return result;
        }
        if(!jobs[i].state||((jobs[i].state==3||jobs[i].state<0)&&net_ms()-jobs[i].at>65000))free_slot=i;
    }
    if(free_slot>=0){i=free_slot;memset(&jobs[i],0,sizeof jobs[i]);snprintf(jobs[i].ticket,65,"%s",ticket);memcpy(jobs[i].sid,sid,16);memcpy(jobs[i].kid,kid,16);jobs[i].nonce=nonce;jobs[i].state=1;pthread_cond_signal(&ready);}
    else result=-1;
    pthread_mutex_unlock(&lock);return result;
}
#else
int server_cloud_start(const ServerOwner *o,const uint8_t s[16],const char *p,int (*receipt)(const char *)){(void)o;(void)s;(void)p;(void)receipt;return -1;}
int server_cloud_role(void *c,const char *a){(void)c;(void)a;return 0;}
int server_cloud_event(void *c,const char *a,const char *u,const char *t,const char *r,uint64_t e,char id[33]){(void)c;(void)a;(void)u;(void)t;(void)r;(void)e;(void)id;return -1;}
int server_cloud_result(void *c,const char *id,const char *o){(void)c;(void)id;(void)o;return -1;}
int server_cloud_recover(int (*receipt)(const char *)){(void)receipt;return -1;}
ServerCloudHealth server_cloud_health(void){ServerCloudHealth h={0};return h;}
int server_cloud_revoked(void){return 1;}
const char *server_cloud_error(void){return "Cloud-owned public servers require the POSIX dedicated server build.";}
void server_cloud_stop(void){}
int server_cloud_verify(void *c,const char *t,const uint8_t s[16],uint64_t n,const uint8_t k[16],char a[33],char u[NET_NAME]){(void)c;(void)t;(void)s;(void)n;(void)k;(void)a;(void)u;return -1;}
#endif
