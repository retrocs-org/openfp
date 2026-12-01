/* SPDX-License-Identifier: MIT */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "server/doctor.h"
#include "server/ownership.h"
#include "server/outbox.h"
#include "common/cloud.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef _WIN32
#include <io.h>
#define lstat stat
#define access _access
#ifndef R_OK
#define R_OK 4
#define W_OK 2
#endif
#endif
static int failures;
static void report(const char *level,const char *what,const char *detail){printf("%s %s: %s\n",level,what,detail);if(!strcmp(level,"FAIL"))failures++;}
static int readable(const char *path){struct stat s;return !path[0]||(!stat(path,&s)&&S_ISREG(s.st_mode)&&!access(path,R_OK));}
static int writable(const char *path){
    if(!path[0])return 1;struct stat s;
    if(!lstat(path,&s))return S_ISREG(s.st_mode)&&!access(path,W_OK);
    char parent[1200];snprintf(parent,sizeof parent,"%s",path);char *at=strrchr(parent,'/');if(at)*at=0;else strcpy(parent,".");
    return !stat(parent[0]?parent:"/",&s)&&S_ISDIR(s.st_mode)&&!access(parent[0]?parent:"/",W_OK);
}
static int endpoint(const char *url){
    const char *start=strstr(url,"://");char authority[256],host[256];int port=!strncmp(url,"https://",8)?443:80;NetAddr addr;
    if(!start||strpbrk(url,"\r\n@"))return -1;start+=3;size_t n=strcspn(start,"/?#");if(!n||n>=sizeof authority)return -1;
    memcpy(authority,start,n);authority[n]=0;net_split(authority,host,sizeof host,&port);return port<1||port>65535||net_resolve(host,(uint16_t)port,&addr)?-1:0;
}
int server_doctor(const ServerSettings *s,int config_read,int maps_ok,int maps){
    failures=0;puts("OpenFP server doctor (read-only; credentials and private paths omitted)");
    report(config_read?"PASS":"FAIL","configuration",config_read?"configuration read":"configuration unavailable");
    char count[80];snprintf(count,sizeof count,"%d validated map(s); no listening socket opened",maps);report(maps_ok?"PASS":"FAIL","maps",maps_ok?count:"configured maps could not be loaded");
    report(readable(s->owner_file)||s->public_listed!=1?"PASS":"FAIL","credential file",s->public_listed==1?"readability checked; privacy checked below":"not required for private play");
    report(writable(s->database)&&writable(s->log_file)&&writable(s->status_file)&&writable(s->metrics_file)&&writable(s->diagnostics_file)?"PASS":"FAIL","state files","existing files/parent access checked without writing");
    if(server_owner_pending(s->owner_file))report("WARN","pairing","pending setup present; run --pair to resume (doctor never activates it)");
    MatchOutbox box;int queue=outbox_inspect(&box,s->owner_file);snprintf(count,sizeof count,"%u report(s), %zu bytes; no files created",box.count,box.bytes);
    report(queue?"FAIL":"PASS","match outbox",queue?"private queue is unreadable, unsafe or corrupt; preserve it for recovery":count);
    http_init();
    if(s->public_listed==1){
        report(http_has_tls()?"PASS":"FAIL","TLS",http_has_tls()?"verified HTTPS supported":"rebuild with libcurl for public play");
        report(endpoint(CLOUD_API)?"FAIL":"PASS","account DNS","account hostname resolution");
        ServerOwner owner;char error[128],reply[512];
        if(server_owner_load(&owner,s->owner_file,error))report("FAIL","credential","missing, unreadable or not private (mode 600 required)");
        else {
            if(!queue)report(outbox_target(&box,owner.id,s->listing_url)?"FAIL":"PASS","outbox target","stored server/service must match current configuration");
            report(owner.expires&&owner.expires<=(uint64_t)time(NULL)?"FAIL":"PASS","local expiry","stored expiry checked");
            int status=server_owner_probe(&owner,reply);char valid[24];
            report(status==200&&cloud_field(reply,"status",valid,sizeof valid)&&!strcmp(valid,"valid")?"PASS":"FAIL","account service",status==403?"credential revoked/expired; get a new setup PIN":"read-only credential verification over HTTPS");
            if(status==200){char listed[8];cloud_field(reply,"listed",listed,sizeof listed);report(!strcmp(listed,"1")?"PASS":"WARN","public listing",!strcmp(listed,"1")?"recent heartbeat is listed":"not currently listed; start server and check inbound UDP/firewall");}
            memset(&owner,0,sizeof owner);memset(reply,0,sizeof reply);
        }
    }
    if(s->public_listed){
        int secure=!strncmp(s->listing_url,"https://",8)&&!strpbrk(s->listing_url,"\r\n@#");report(secure?"PASS":s->public_listed==1?"FAIL":"WARN","listing URL",secure?"HTTPS endpoint without embedded credentials":"public reports require an HTTPS listing URL");
        int dns=endpoint(s->listing_url);report(dns?"FAIL":"PASS","listing DNS","listing hostname resolution");
        if(secure&&!dns&&http_has_tls()){
            char url[600],reply[2048];snprintf(url,sizeof url,"%s%caction=stats",s->listing_url,strchr(s->listing_url,'?')?'&':'?');
            int status=http_request(url,NULL,reply,sizeof reply,6000);report(status==200&&strstr(reply,"\"servers\"")?"PASS":"FAIL","listing HTTPS","public statistics response (certificate verification enabled)");
        }
    }else report("PASS","cloud/listing","private mode; cloud and listing connectivity not required");
    puts("External UDP reachability is not proved by local diagnostics.");return failures?1:0;
}
