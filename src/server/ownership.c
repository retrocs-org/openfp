/* SPDX-License-Identifier: MIT */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "server/ownership.h"
#include "common/cloud.h"
#include "common/atomic_file.h"
#include "common/sha256.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>
#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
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
static int valid_hex(const char *text,size_t n) {uint8_t scratch[32];return !cloud_unhex(text,scratch,n);}
static int expiry_field(const char *text,uint64_t *value,int required) {
    char number[24];*value=0;
    if(!cloud_field(text,"expires",number,sizeof number))return required||strstr(text,"\nexpires=")?-1:0;
    size_t n=strlen(number);if(!n||n>11||strspn(number,"0123456789")!=n)return -1;
    for(size_t i=0;i<n;i++)*value=*value*10u+(unsigned)(number[i]-'0');
    return *value?0:-1;
}
int server_owner_expiry_warning(uint64_t expires,uint64_t now) {
    if(!expires)return 0;if(expires<=now)return -1;
    uint64_t left=expires-now;return left<=86400u?1:left<=7u*86400u?7:left<=14u*86400u?14:0;
}
int server_owner_load(ServerOwner *o,const char *path,char error[128]) {
    char text[1024];size_t n;FILE *f;struct stat st;memset(o,0,sizeof *o);
    if(lstat(path,&st)||!S_ISREG(st.st_mode)){snprintf(error,128,"Owner credential missing. Get a setup PIN in My servers, then run --pair.");return -1;}
#ifndef _WIN32
    if(st.st_mode&077){snprintf(error,128,"Owner credential must be private: chmod 600 the owner_file.");return -1;}
#endif
    f=fopen(path,"rb");if(!f){snprintf(error,128,"Cannot read owner_file as the server service user.");return -1;}
    n=fread(text,1,sizeof text-1,f);text[n]=0;int failed=ferror(f);if(fclose(f))failed=1;
    if(failed||n==sizeof text-1||strncmp(text,"OFP SERVER OWNER 1\n",19)||
       !cloud_field(text,"server",o->id,sizeof o->id)||!valid_hex(o->id,16)||
       !cloud_field(text,"credential",o->credential,sizeof o->credential)||!valid_hex(o->credential,32)||expiry_field(text,&o->expires,0)) {
        memset(text,0,sizeof text);memset(o,0,sizeof *o);snprintf(error,128,"Invalid owner_file. Run --pair with a new setup PIN to reconnect it.");return -1;
    }
    cloud_field(text,"owner",o->owner,sizeof o->owner);cloud_field(text,"owner_name",o->name,sizeof o->name);
    memset(text,0,sizeof text);return 0;
}
int server_owner_form(const ServerOwner *o,const uint8_t sid[16],char *body,size_t cap) {
    char hex[33];if(strlen(body)+230>=cap)return -1;cloud_hex(sid,16,hex);
    http_form(body,cap,"owner_server",o->id);http_form(body,cap,"owner_token",o->credential);http_form(body,cap,"server_id",hex);return 0;
}
int server_owner_form_grow(const ServerOwner *o,const uint8_t sid[16],char **body,size_t *cap) {
    char hex[33];cloud_hex(sid,16,hex);
    return http_form_grow(body,cap,"owner_server",o->id)||http_form_grow(body,cap,"owner_token",o->credential)||http_form_grow(body,cap,"server_id",hex)?-1:0;
}
/* Pairing secrets have no time-based fallback. Failure leaves the working
 * credential unchanged and does not consume a setup PIN. */
int server_secure_random(void *out,size_t size) {
    FILE *f=fopen("/dev/urandom","rb");if(!f)return -1;
    size_t n=fread(out,1,size,f);int failed=ferror(f);if(fclose(f))failed=1;return n==size&&!failed?0:-1;
}
typedef struct {ServerOwner owner;char attempt[65],expected[33];} PendingOwner;
static int pending_path(const char *path,char out[1100]) {return !path||!*path||snprintf(out,1100,"%s.pairing",path)>=1100?-1:0;}
int server_owner_pending(const char *path) {
    char name[1100];struct stat st;if(pending_path(path,name))return -1;
    if(!lstat(name,&st))return 1;return errno==ENOENT?0:-1;
}
static int sync_parent(const char *path) {
#ifndef _WIN32
    char parent[1100];snprintf(parent,sizeof parent,"%s",path);char *slash=strrchr(parent,'/');if(slash)*slash=0;else strcpy(parent,".");
    int fd=open(parent[0]?parent:"/",O_RDONLY);if(fd<0)return -1;int result=fsync(fd);close(fd);return result;
#else
    (void)path;return -1;
#endif
}
static int pending_save(const char *path,const PendingOwner *p) {
    AtomicFile a;FILE *f=atomic_file_open(&a,path);if(!f)return -1;
    fprintf(f,"OFP SERVER OWNER 1\nserver=%s\ncredential=%s\nowner=%s\nowner_name=%s\nexpires=%llu\npair_attempt=%s\nexpected=%s\n",p->owner.id,p->owner.credential,p->owner.owner,p->owner.name,(unsigned long long)p->owner.expires,p->attempt,p->expected);
    return atomic_file_commit(&a)||sync_parent(path)?-1:0;
}
static int pending_load(const char *path,PendingOwner *p) {
    char text[1024];struct stat st;memset(p,0,sizeof *p);
    if(lstat(path,&st)||!S_ISREG(st.st_mode)||(st.st_mode&077))return -1;
    FILE *f=fopen(path,"rb");if(!f)return -1;size_t n=fread(text,1,sizeof text-1,f);text[n]=0;int bad=ferror(f);if(fclose(f))bad=1;
    int ok=!bad&&n<sizeof text-1&&!strncmp(text,"OFP SERVER OWNER 1\n",19)&&cloud_field(text,"credential",p->owner.credential,sizeof p->owner.credential)&&valid_hex(p->owner.credential,32)&&cloud_field(text,"pair_attempt",p->attempt,sizeof p->attempt)&&valid_hex(p->attempt,32);
    cloud_field(text,"expected",p->expected,sizeof p->expected);cloud_field(text,"server",p->owner.id,sizeof p->owner.id);
    cloud_field(text,"owner",p->owner.owner,sizeof p->owner.owner);cloud_field(text,"owner_name",p->owner.name,sizeof p->owner.name);
    if(p->owner.id[0]&&(!valid_hex(p->owner.id,16)||!valid_hex(p->owner.owner,16)||expiry_field(text,&p->owner.expires,1)))ok=0;
    if(p->expected[0]&&!valid_hex(p->expected,16))ok=0;
    memset(text,0,sizeof text);return ok?0:-1;
}
static int setup_reply(PendingOwner *p,const char *reply) {
    ServerOwner next=p->owner;char state[20];
    if(!cloud_field(reply,"server",next.id,sizeof next.id)||!valid_hex(next.id,16)||
       !cloud_field(reply,"owner",next.owner,sizeof next.owner)||!valid_hex(next.owner,16)||
       !cloud_field(reply,"owner_name",next.name,sizeof next.name)||expiry_field(reply,&next.expires,1)||
       !cloud_field(reply,"state",state,sizeof state)||(strcmp(state,"prepared")&&strcmp(state,"committed"))||
       (p->expected[0]&&strcmp(p->expected,next.id))||(p->owner.id[0]&&strcmp(p->owner.id,next.id)))return -1;
    p->owner=next;return !strcmp(state,"committed")?1:0;
}
int server_owner_probe(const ServerOwner *o,char reply[512]) {
    char body[256]="action=server_doctor";
    if(!http_has_tls())return -1;
    http_form(body,sizeof body,"owner_server",o->id);http_form(body,sizeof body,"owner_token",o->credential);
    http_init();int status=http_request(CLOUD_API,body,reply,512,6000);memset(body,0,sizeof body);return status;
}
static int install_pending(const char *pending,const char *path,char error[128]) {
    ServerOwner candidate;AtomicFile a;FILE *f;
    if(server_owner_load(&candidate,pending,error))return -1;
    f=atomic_file_open(&a,path);
    if(!f){memset(&candidate,0,sizeof candidate);goto failed;}
    fprintf(f,"OFP SERVER OWNER 1\nserver=%s\ncredential=%s\nowner=%s\nowner_name=%s\nexpires=%llu\n",candidate.id,candidate.credential,candidate.owner,candidate.name,(unsigned long long)candidate.expires);
    memset(&candidate,0,sizeof candidate);
    // Keep the durable recovery file until the active copy and its directory
    // entry are synced. Even a post-commit disk failure can then be resumed.
    if(atomic_file_commit(&a)||sync_parent(path))goto failed;
    if(!remove(pending)){char backup[1200];snprintf(backup,sizeof backup,"%s.bak",pending);remove(backup);sync_parent(path);}
    return 0;
failed:snprintf(error,128,"Pairing is saved; fix disk/permissions and retry --pair to install the pending credential.");return -1;
}
static int complete_setup(const char *path,const char *pending,PendingOwner *p,const char *reply,char error[128]) {
    int committed=setup_reply(p,reply);char body[160]="action=server_pair_commit",response[512];
    if(committed<0){snprintf(error,128,"Invalid setup response. Pending pairing retained; update the website and retry --pair.");return -1;}
    // Verify the complete credential is durable before revoking its predecessor.
    if(pending_save(pending,p)){snprintf(error,128,"Cannot save pending pairing. Fix disk/permissions and retry --pair; old credential stays usable.");return -1;}
    if(!committed) {
        http_form(body,sizeof body,"attempt",p->attempt);int status=http_request(CLOUD_API,body,response,sizeof response,6000);memset(body,0,sizeof body);
        if(status!=200||setup_reply(p,response)!=1){memset(response,0,sizeof response);snprintf(error,128,"Pairing reply was not confirmed. Pending credential retained; retry --pair to recover.");return -1;}
        memset(response,0,sizeof response);
    }
    return install_pending(pending,path,error);
}
/* 1: no recoverable grant yet (a PIN is needed), -1: retain and retry later. */
int server_owner_resume(const char *path,char error[128]) {
    char pending[1100],body[160]="action=server_pair_resume",reply[512]={0};PendingOwner p;int result=-1;
    if(pending_path(path,pending))return -1;
    int exists=server_owner_pending(path);if(!exists)return 1;
    if(exists<0||pending_load(pending,&p)){snprintf(error,128,"Cannot read private pending pairing file. Fix permissions before retrying --pair.");return -1;}
    if(!http_has_tls()){snprintf(error,128,"Pairing recovery requires HTTPS support.");goto done;}
    http_form(body,sizeof body,"attempt",p.attempt);http_init();int status=http_request(CLOUD_API,body,reply,sizeof reply,6000);memset(body,0,sizeof body);
    if(status==404) {
        // Recovery records expire; a saved complete credential may already be
        // active. This read-only probe never binds a running instance.
        if(p.owner.id[0]&&server_owner_probe(&p.owner,reply)==200)result=install_pending(pending,path,error);
        else result=1;
    } else if(status==200)result=complete_setup(path,pending,&p,reply,error);
    else snprintf(error,128,"Pairing recovery unavailable or cancelled. Pending file retained; retry --pair after checking My servers.");
done:memset(&p,0,sizeof p);memset(body,0,sizeof body);memset(reply,0,sizeof reply);return result;
}
int server_owner_pair(const char *path,const char *pin,char error[128]) {
    PendingOwner p={0};ServerOwner old={0};char pending[1100],body[512]="action=server_pair_prepare",reply[512]={0},code[11]={0},hash[65];uint8_t random[32],digest[32];size_t used=0;int result=-1;
    if(pending_path(path,pending)){snprintf(error,128,"Set an owner_file path before pairing.");return -1;}
    if(!http_has_tls()){snprintf(error,128,"Server pairing requires HTTPS support (libcurl).");return -1;}
    for(size_t i=0;pin&&pin[i];i++){unsigned char c=(unsigned char)pin[i];if(c==' '||c=='-'||c=='\r'||c=='\n')continue;if(c>='a'&&c<='z')c=(unsigned char)(c-'a'+'A');if(used>=10||!strchr("0123456789ABCDEFGHJKMNPQRSTVWXYZ",c))goto invalid;code[used++]=(char)c;}
    if(used!=10)goto invalid;
    int exists=server_owner_pending(path);
    if(exists) {result=server_owner_resume(path,error);if(result!=1)goto done;if(pending_load(pending,&p))goto disk;}
    else {
        struct stat st;if(!lstat(path,&st)){if(server_owner_load(&old,path,error))goto done;snprintf(p.expected,sizeof p.expected,"%s",old.id);}
        else if(errno!=ENOENT)goto disk;
        if(server_secure_random(random,sizeof random))goto entropy;cloud_hex(random,sizeof random,p.attempt);
        if(server_secure_random(random,sizeof random))goto entropy;cloud_hex(random,sizeof random,p.owner.credential);
        if(pending_save(pending,&p))goto disk;
    }
    sha256(p.owner.credential,strlen(p.owner.credential),digest);cloud_hex(digest,sizeof digest,hash);
    http_form(body,sizeof body,"pin",code);http_form(body,sizeof body,"attempt",p.attempt);http_form(body,sizeof body,"credential_hash",hash);if(p.expected[0])http_form(body,sizeof body,"server",p.expected);
    http_init();int status=http_request(CLOUD_API,body,reply,sizeof reply,6000);memset(body,0,sizeof body);
    if(status!=200){snprintf(error,128,"Pairing not confirmed. Pending setup retained; retry --pair (use a fresh PIN if expired).");result=-1;goto done;}
    result=complete_setup(path,pending,&p,reply,error);goto done;
invalid:snprintf(error,128,"Use the 10-character setup PIN from My servers.");goto done;
entropy:snprintf(error,128,"Cannot read secure system randomness; no setup PIN was consumed.");goto done;
disk:snprintf(error,128,"Cannot save private pending pairing. Check disk and service-user permissions before retrying.");
done:memset(&p,0,sizeof p);memset(&old,0,sizeof old);memset(random,0,sizeof random);memset(digest,0,sizeof digest);memset(code,0,sizeof code);memset(body,0,sizeof body);memset(reply,0,sizeof reply);return result==0?0:-1;
}
#ifndef _WIN32
static volatile sig_atomic_t interrupted;
static void owner_interrupt(int signal_number){(void)signal_number;interrupted=1;}
#endif
int server_owner_interactive(const char *path,char error[128]) {
#ifdef _WIN32
    (void)path;snprintf(error,128,"Cloud-owned public servers require the POSIX dedicated server build.");return -1;
#else
    if(!http_has_tls()){snprintf(error,128,"Server pairing requires HTTPS support (libcurl).");return -1;}
    int recovery=server_owner_resume(path,error);if(recovery<=0)return recovery;
    char pin[64]={0};int result=-1,changed=0,have_int=0,have_term=0;
    struct termios before,hidden;int tty=isatty(STDIN_FILENO);struct sigaction action,old_int,old_term;
    memset(&action,0,sizeof action);action.sa_handler=owner_interrupt;sigemptyset(&action.sa_mask);interrupted=0;
    if(sigaction(SIGINT,&action,&old_int)){snprintf(error,128,"Cannot prepare private PIN input.");goto restore;}have_int=1;
    if(sigaction(SIGTERM,&action,&old_term)){snprintf(error,128,"Cannot prepare private PIN input.");goto restore;}have_term=1;
    if(tty){if(tcgetattr(STDIN_FILENO,&before)){snprintf(error,128,"Cannot hide PIN input.");goto restore;}
        hidden=before;hidden.c_lflag&=(tcflag_t)~ECHO;if(tcsetattr(STDIN_FILENO,TCSAFLUSH,&hidden)){snprintf(error,128,"Cannot hide PIN input.");goto restore;}changed=1;}
    fprintf(stderr,"Get a setup PIN at https://openfp.retrocs.org/account/#my-servers\nFor an existing instance choose Pair again to keep its ID and administrators.\nSetup PIN: ");fflush(stderr);
    if(!fgets(pin,sizeof pin,stdin)||interrupted){snprintf(error,128,"Server pairing cancelled.");goto restore;}
    pin[strcspn(pin,"\r\n")]=0;
    if(changed){tcsetattr(STDIN_FILENO,TCSANOW,&before);changed=0;}fprintf(stderr,"\n");
    result=server_owner_pair(path,pin,error);
restore:
    if(changed)tcsetattr(STDIN_FILENO,TCSANOW,&before);
    if(have_int)sigaction(SIGINT,&old_int,NULL);if(have_term)sigaction(SIGTERM,&old_term,NULL);
    memset(pin,0,sizeof pin);return result;
#endif
}
int server_owner_fetch(const ServerOwner *o,const uint8_t sid[16],int bind,ServerOwner *out,char error[128]) {
    char body[512],reply[1800],number[16],key[16];int status,n;ServerOwner next=*o;
    if(!http_has_tls()){snprintf(error,128,"Server ownership requires verified HTTPS.");return -1;}
    snprintf(body,sizeof body,"action=%s",bind?"server_bind":"server_status");server_owner_form(o,sid,body,sizeof body);
    status=http_request(CLOUD_API,body,reply,sizeof reply,3000);memset(body,0,sizeof body);
    if(status!=200){if(!cloud_field(reply,"error",error,128))snprintf(error,128,"Owner service is unavailable.");return status==401||status==403?-2:-1;}
    if(!cloud_field(reply,"owner",next.owner,sizeof next.owner)||!valid_hex(next.owner,16)||!cloud_field(reply,"owner_name",next.name,sizeof next.name)||
       !cloud_field(reply,"admins",number,sizeof number)||!number[0]||strlen(number)>2||strspn(number,"0123456789")!=strlen(number)||(n=atoi(number))>SERVER_CLOUD_ADMINS)goto invalid;
    if(expiry_field(reply,&next.expires,1))goto invalid;
    next.admins=n;
    for(int i=0;i<n;i++){snprintf(key,sizeof key,"admin%d",i);if(!cloud_field(reply,key,next.admin[i],sizeof next.admin[i])||!valid_hex(next.admin[i],16))goto invalid;}
    *out=next;return 0;
invalid:snprintf(error,128,"Invalid server permissions reply. Update the public website.");return -1;
}
