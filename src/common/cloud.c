/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "common/cloud.h"
#ifndef __amigaos__
#include "common/http.h"
#endif
#ifdef __amigaos__
/* The native port does not link the generic HTTP transport. */
static void http_form(char *out,size_t cap,const char *key,const char *value) {
    static const char hex[]="0123456789ABCDEF";size_t n=strlen(out);const unsigned char *p;
    if(n&&n+1<cap)out[n++]='&';
    for(p=(const unsigned char *)key;*p&&n+1<cap;p++)out[n++]=(char)*p;
    if(n+1<cap)out[n++]='=';
    for(p=(const unsigned char *)value;*p;p++){
        if((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_'||*p=='.') {if(n+1>=cap)break;out[n++]=(char)*p;}
        else {if(n+3>=cap)break;out[n++]='%';out[n++]=hex[*p>>4];out[n++]=hex[*p&15];}
    }
    out[n]=0;
}
#endif
#ifdef __amigaos__
#include "common/amiga_tls.h"
int amiga_cloud_request(const char *body, char *out, size_t cap);
#endif
static struct { uint8_t key[32]; char session[65];int nfriends;char friends[24][16]; } credentials[16];
void cloud_hex(const void *data, size_t n, char *out) {
    static const char h[]="0123456789abcdef"; const uint8_t *b=(const uint8_t *)data; size_t i;
    for(i=0;i<n;i++){out[i*2]=h[b[i]>>4];out[i*2+1]=h[b[i]&15];}out[n*2]=0;
}
int cloud_unhex(const char *hex, void *out, size_t n) {
    static const char digits[]="0123456789abcdef";
    uint8_t *b=(uint8_t *)out; size_t i; if(strlen(hex)!=n*2)return -1;
    for(i=0;i<n;i++){const char *a=strchr(digits,hex[i*2]),*c=strchr(digits,hex[i*2+1]);
        if(!a||!c||!*a||!*c)return -1;
        b[i]=(uint8_t)((a-digits)*16+c-digits);} return 0;
}
int cloud_field(const char *text,const char *name,char *out,size_t cap) {
    size_t n=strlen(name); const char *p=text; if(!cap)return 0; out[0]=0;
    while(*p){const char *e=strchr(p,'\n');size_t len=e?(size_t)(e-p):strlen(p);
        if(len>n&&!strncmp(p,name,n)&&p[n]=='='){size_t z=len-n-1;if(!z||z>=cap)return 0;memcpy(out,p+n+1,z);out[z]=0;return 1;}
        if(!e)break;
        p=e+1;}return 0;
}
static int request_cancel(const char *body,char *out,size_t cap,char error[96],CloudCancel cancel,void *ctx) {
    int status;out[0]=0;
#ifdef __amigaos__
    (void)cancel;(void)ctx;
    status=amiga_cloud_request(body,out,cap);
    if(status<=-AT_STACK && status>=-AT_IO){snprintf(error,96,"%s",amiga_tls_message(status));return CLOUD_ERROR;}
#else
    if(!http_has_tls()){snprintf(error,96,"Cloud accounts need HTTPS support in this build.");return -1;}
    status=cancel?http_request_cancel(CLOUD_API,body,out,cap,6000,cancel,ctx):http_request(CLOUD_API,body,out,cap,6000);
#endif
    if(status==200||status==202)return status;
    if(!cloud_field(out,"error",error,96))snprintf(error,96,"Cloud account service unavailable. Try again.");
    return status==401 ? CLOUD_SIGNIN_REQUIRED : status==409 ? CLOUD_CONFLICT : CLOUD_ERROR;
}
static int request(const char *body,char *out,size_t cap,char error[96]) { return request_cancel(body,out,cap,error,NULL,NULL); }
static int account_reply(const char *reply,CloudAccount *a,char error[96]) {
    CloudAccount next;char hex[65];memset(&next,0,sizeof next);
    if(!cloud_field(reply,"username",next.name,sizeof next.name)||!cloud_field(reply,"session",next.session,sizeof next.session)||
       !cloud_field(reply,"key",hex,sizeof hex)||cloud_unhex(hex,next.key,32)||cloud_unhex(next.session,hex,32)){
        snprintf(error,96,"Invalid account reply.");return -1;}
    if(cloud_field(reply,"preferences",hex,sizeof hex) && strcmp(hex,"0")) {
        char tank[4],avatar[4],steer[4];
        if(strcmp(hex,"1") || !cloud_field(reply,"favorite_tank",tank,sizeof tank) ||
           !cloud_field(reply,"avatar",avatar,sizeof avatar) || !cloud_field(reply,"steering",steer,sizeof steer) ||
           strlen(tank)!=1 || tank[0]<'0' || tank[0]>'3' || strlen(avatar)!=1 || avatar[0]<'0' || avatar[0]>'9' ||
           strlen(steer)!=1 || steer[0]<'0' || steer[0]>'1') {
            snprintf(error,96,"Invalid profile preferences.");return -1;
        }
        next.has_preferences=1; next.preferences.tank=tank[0]-'0';
        next.preferences.avatar=avatar[0]-'0';next.preferences.steer=steer[0]-'0';
        next.has_steering=1; /* Older services return the single steering preference. */
        if(cloud_field(reply,"steering_saved",hex,sizeof hex)) {
            if(strcmp(hex,"0")&&strcmp(hex,"1")) {snprintf(error,96,"Invalid profile preferences.");return -1;}
            next.has_steering=hex[0]=='1';
        }
    }
    if (!cloud_field(reply,"revision",next.revision,sizeof next.revision) || cloud_unhex(next.revision,hex,32)) {
        snprintf(error,96,"Update the account service before syncing.");return -1;
    }
    if(cloud_field(reply,"friends",hex,sizeof hex)) {
        if(strlen(hex)>2 || strspn(hex,"0123456789")!=strlen(hex) || (next.nfriends=atoi(hex))>24){snprintf(error,96,"Invalid cloud friends reply.");return -1;}
        next.has_friends=1;
        for(int i=0;i<next.nfriends;i++){char field[24];snprintf(field,sizeof field,"friend%d",i);if(!cloud_field(reply,field,next.friends[i],16)){snprintf(error,96,"Invalid cloud friend.");return -1;}}
    }
    *a=next;return 0;
}
void cloud_password_mask(const char *password,char *out,size_t cap) {
    size_t n=0;const unsigned char *p=(const unsigned char *)password;if(!cap)return;
    for(;*p&&n+1<cap;p++) {
#ifdef __amigaos__
        n++;
#else
        if((*p&0xc0)!=0x80)n++; /* UTF-8: one star per character, not per byte. */
#endif
    }
    memset(out,'*',n);out[n]=0;
}
int cloud_profile_load_cancel(const char *session,CloudAccount *account,char error[96],CloudCancel cancel,void *ctx) {
    char body[128]="action=profile",reply[2048];int status;
    http_form(body,sizeof body,"session",session);http_form(body,sizeof body,"client",CLOUD_CLIENT_TYPE);http_form(body,sizeof body,"friends","1");status=request_cancel(body,reply,sizeof reply,error,cancel,ctx);
    memset(body,0,sizeof body);return status==200?account_reply(reply,account,error):status;
}
int cloud_profile_load(const char *session,CloudAccount *account,char error[96]) { return cloud_profile_load_cancel(session,account,error,NULL,NULL); }
int cloud_profile_save_cancel(const char *session,const CloudPreferences *p,const char *expected,char revision[65],char error[96],CloudCancel cancel,void *ctx) {
    char body[384]="action=profile_save",reply[256],number[8],scratch[32];int status;
    if (!expected || cloud_unhex(expected,scratch,32)) {snprintf(error,96,"Refresh cloud profile before saving.");return CLOUD_CONFLICT;}
    if(p->tank<0||p->tank>3||p->avatar<0||p->avatar>9||p->steer<0||p->steer>1) {
        snprintf(error,96,"Invalid profile preferences.");return -1;
    }
    http_form(body,sizeof body,"session",session);http_form(body,sizeof body,"revision",expected);
    snprintf(number,sizeof number,"%d",p->tank);http_form(body,sizeof body,"favorite_tank",number);
    snprintf(number,sizeof number,"%d",p->avatar);http_form(body,sizeof body,"avatar",number);
    snprintf(number,sizeof number,"%d",p->steer);http_form(body,sizeof body,"steering",number);
    http_form(body,sizeof body,"client",CLOUD_CLIENT_TYPE);http_form(body,sizeof body,"friends","1");
    status=request_cancel(body,reply,sizeof reply,error,cancel,ctx);memset(body,0,sizeof body);
    if(status!=200)return status;
    if(!cloud_field(reply,"revision",revision,65)||cloud_unhex(revision,scratch,32)) {
        snprintf(error,96,"Invalid saved profile revision.");return -1;
    }
    return 0;
}
int cloud_profile_save(const char *session,const CloudPreferences *p,const char *expected,char revision[65],char error[96]) { return cloud_profile_save_cancel(session,p,expected,revision,error,NULL,NULL); }
int cloud_login_cancel(CloudAccount *a,const char *name,const char *email,const char *password,int create,char error[96],CloudCancel cancel,void *ctx) {
    char body[1600]="",reply[2048];int status;
    http_form(body,sizeof body,"action",create?"register":"login");http_form(body,sizeof body,"username",name);
    http_form(body,sizeof body,"email",create || !*name ? email : "");http_form(body,sizeof body,"password",password);
    http_form(body,sizeof body,"client",CLOUD_CLIENT_TYPE);http_form(body,sizeof body,"friends","1");
    status=request_cancel(body,reply,sizeof reply,error,cancel,ctx);memset(body,0,sizeof body);
    if(status==202) {
        if(!cloud_field(reply,"message",error,96))snprintf(error,96,"Check your email to activate your account, then sign in.");
        return -1;
    }
    return status==200?account_reply(reply,a,error):-1;
}
int cloud_login(CloudAccount *a,const char *name,const char *email,const char *password,int create,char error[96]) { return cloud_login_cancel(a,name,email,password,create,error,NULL,NULL); }
int cloud_device_start_cancel(CloudDevice *d,char error[96],CloudCancel cancel,void *ctx) {
    char reply[2048],scratch[32];memset(d,0,sizeof *d);
    if(request_cancel("action=device_start",reply,sizeof reply,error,cancel,ctx)!=200)return -1;
    if (!cloud_field(reply,"device",d->secret,sizeof d->secret) || cloud_unhex(d->secret,scratch,32) ||
        !cloud_field(reply,"pin",d->pin,sizeof d->pin) || strlen(d->pin)!=8 ||
        strspn(d->pin,"ABCDEFGHJKLMNPQRSTUVWXYZ23456789")!=8) {
        snprintf(error,96,"Invalid pairing reply."); return -1;
    }
    return 0;
}
int cloud_device_start(CloudDevice *d,char error[96]) { return cloud_device_start_cancel(d,error,NULL,NULL); }
int cloud_device_poll_cancel(const CloudDevice *d,CloudAccount *a,char error[96],CloudCancel cancel,void *ctx) {
    char body[160]="action=device_poll",reply[2048];int status;
    http_form(body,sizeof body,"device",d->secret);http_form(body,sizeof body,"client",CLOUD_CLIENT_TYPE);http_form(body,sizeof body,"friends","1");status=request_cancel(body,reply,sizeof reply,error,cancel,ctx);
    if(status==202)return 0;
    if(status!=200)return -1;
    return account_reply(reply,a,error)?-1:1;
}
int cloud_device_poll(const CloudDevice *d,CloudAccount *a,char error[96]) { return cloud_device_poll_cancel(d,a,error,NULL,NULL); }
void cloud_register(const uint8_t key[32],const char *session) {
    int i,free_slot=-1;if(!key||!session||strlen(session)!=64)return;
    for(i=0;i<16;i++){if(!memcmp(credentials[i].key,key,32)){free_slot=i;break;}if(!credentials[i].session[0])free_slot=i;}
    if(free_slot>=0){memcpy(credentials[free_slot].key,key,32);snprintf(credentials[free_slot].session,65,"%s",session);}
}
void cloud_forget(const uint8_t key[32]) {int i;for(i=0;i<16;i++)if(!memcmp(credentials[i].key,key,32))memset(&credentials[i],0,sizeof credentials[i]);}
int cloud_join_ticket(const uint8_t key[32],const char *server,const uint8_t sid[16],uint64_t nonce,const uint8_t kid[16],char ticket[65],char error[96]) {
    int i;char body[640]="action=ticket",reply[256],hex[65];const char *token=NULL;
    for(i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(credentials[i].key,key,32)){token=credentials[i].session;break;}
    if(!token){snprintf(error,96,"Public servers require a cloud profile. Sign in first.");return -1;}
    http_form(body,sizeof body,"session",token);http_form(body,sizeof body,"server",server);
    cloud_hex(sid,16,hex);http_form(body,sizeof body,"server_id",hex);
    snprintf(hex,sizeof hex,"%08x%08x",(unsigned)(nonce>>32),(unsigned)nonce);http_form(body,sizeof body,"nonce",hex);
    cloud_hex(kid,16,hex);http_form(body,sizeof body,"key_id",hex);
    if(request(body,reply,sizeof reply,error)!=200)return -1;
    if(!cloud_field(reply,"ticket",ticket,65)||cloud_unhex(ticket,hex,32)){snprintf(error,96,"Invalid login ticket.");return -1;}return 0;
}

/* Resolve only preferences for the authenticated identity; writes still use a fresh revision. */
int cloud_resolve_preferences(const uint8_t key[32],const CloudAccount *latest,int keep_local,
                              CloudPreferences *preferences,char revision[65],char error[96])
{
    uint8_t decoded[32];
    if(memcmp(key,latest->key,32)){snprintf(error,96,"Account identity changed. Sign in again.");return CLOUD_SIGNIN_REQUIRED;}
    if(cloud_unhex(latest->revision,decoded,32)){snprintf(error,96,"Cannot read the current cloud revision. Retry.");return CLOUD_ERROR;}
    if(!keep_local&&latest->has_preferences){
        preferences->tank=latest->preferences.tank;preferences->avatar=latest->preferences.avatar;
        if(latest->has_steering)preferences->steer=latest->preferences.steer;
    }
    snprintf(revision,65,"%s",latest->revision);return 0;
}

int cloud_cached_friends(const uint8_t key[32],char friends[24][16]) {
    for(int i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(credentials[i].key,key,32)){memcpy(friends,credentials[i].friends,sizeof credentials[i].friends);return credentials[i].nfriends;}
    return 0;
}
void cloud_cache_friends(const uint8_t key[32],const char friends[24][16],int count) {
    if(count<0||count>24)return;
    for(int i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(credentials[i].key,key,32)){memset(credentials[i].friends,0,sizeof credentials[i].friends);memcpy(credentials[i].friends,friends,(size_t)count*16);credentials[i].nfriends=count;return;}
}
static int social_count(const char *reply,const char *field,int max,int *out){char n[8];if(!cloud_field(reply,field,n,sizeof n)||strspn(n,"0123456789")!=strlen(n)||strlen(n)>2||atoi(n)>max)return -1;*out=atoi(n);return 0;}
static int social_field(const char *reply,const char *key,int i,char *out,size_t cap){char field[32];snprintf(field,sizeof field,"%s%d",key,i);return cloud_field(reply,field,out,cap);}
int cloud_social_parse(const char *reply,CloudSocial *social,char error[96]) {
    CloudSocial next;char n[32];uint8_t raw[16];memset(&next,0,sizeof next);
    if(social_count(reply,"friends",24,&next.nfriends)||social_count(reply,"requests",24,&next.nrequests)||social_count(reply,"invites",12,&next.ninvites))goto bad;
    for(int i=0;i<next.nfriends;i++)if(!social_field(reply,"friend",i,next.friends[i],16))goto bad;
    for(int i=0;i<next.nrequests;i++){if(!social_field(reply,"request",i,next.requests[i],16)||!social_field(reply,"incoming",i,n,sizeof n)||(strcmp(n,"0")&&strcmp(n,"1")))goto bad;next.incoming[i]=n[0]=='1';}
    for(int i=0;i<next.ninvites;i++){
        CloudInvite *v=&next.invites[i];
        if(!social_field(reply,"invite",i,v->id,sizeof v->id)||cloud_unhex(v->id,raw,16)||!social_field(reply,"sender",i,v->sender,sizeof v->sender)||
           !social_field(reply,"host",i,v->host,sizeof v->host)||strspn(v->host,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-:")!=strlen(v->host)||
           !social_field(reply,"server_name",i,v->name,sizeof v->name)||!social_field(reply,"server",i,v->server,sizeof v->server)||cloud_unhex(v->server,raw,16)||
           !social_field(reply,"kind",i,v->kind,sizeof v->kind)||(strcmp(v->kind,"join")&&strcmp(v->kind,"watch"))||
           !social_field(reply,"port",i,n,sizeof n)||strspn(n,"0123456789")!=strlen(n)||strlen(n)>5||(v->port=atoi(n))<1||v->port>65535)goto bad;
        if(!social_field(reply,"password",i,n,sizeof n)||(strcmp(n,"0")&&strcmp(n,"1")))goto bad;
        v->password=n[0]=='1';
        if(!social_field(reply,"expires",i,n,sizeof n)||strlen(n)>11||strspn(n,"0123456789")!=strlen(n))goto bad;
        v->expires=strtoull(n,NULL,10);
    }
    if(cloud_field(reply,"blocked",n,sizeof n)) {
        if(social_count(reply,"blocked",32,&next.nblocked))goto bad;
        for(int i=0;i<next.nblocked;i++)if(!social_field(reply,"blocked",i,next.blocked[i],16))goto bad;
    }
    cloud_field(reply,"notice",next.notice,sizeof next.notice);
    *social=next;return 0;
bad:snprintf(error,96,"Invalid cloud friends reply. Update the website.");return CLOUD_ERROR;
}
int cloud_social_request(const uint8_t key[32],const char *action,const char *username,const char *server,const char *kind,const char *invite,CloudSocial *social,char error[96],CloudCancel cancel,void *ctx) {
    char body[768]="",reply[8192];const char *session=NULL;
    for(int i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(key,credentials[i].key,32)){session=credentials[i].session;break;}
    if(!session){snprintf(error,96,"Sign in to a cloud profile first.");return CLOUD_SIGNIN_REQUIRED;}
    http_form(body,sizeof body,"action",action);http_form(body,sizeof body,"social_extended","1");http_form(body,sizeof body,"session",session);http_form(body,sizeof body,"username",username?username:"");
    http_form(body,sizeof body,"server",server?server:"");http_form(body,sizeof body,"kind",kind?kind:"");http_form(body,sizeof body,"invite",invite?invite:"");
    int status=request_cancel(body,reply,sizeof reply,error,cancel,ctx);memset(body,0,sizeof body);
    return status==200?cloud_social_parse(reply,social,error):status;
}

int cloud_has_account(const uint8_t key[32]){for(int i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(credentials[i].key,key,32))return 1;return 0;}

int cloud_copy_session(const uint8_t key[32],char session[65]){session[0]=0;if(!key)return 0;for(int i=0;i<16;i++)if(credentials[i].session[0]&&!memcmp(credentials[i].key,key,32)){memcpy(session,credentials[i].session,65);return 1;}return 0;}
