/* SPDX-License-Identifier: MIT */
#include "server/doctor.h"
#include "server/outbox.h"
#include "common/cloud.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int tls=1,dns=1,code=200,requests;
int fixture_tls(void){return tls;}
int fixture_http_init(void){return 0;}
int fixture_resolve(const char *name,uint16_t port,NetAddr *addr){(void)name;(void)port;memset(addr,0,sizeof *addr);return dns?0:-1;}
int fixture_request(const char *url,const char *body,char *out,size_t cap,int timeout){
    assert(timeout==6000);requests++;
    if(body){assert(!strcmp(url,CLOUD_API)&&strstr(body,"action=server_doctor")&&!strstr(body,"server_id="));snprintf(out,cap,"status=valid\nexpires=4102444800\nlisted=1\n");}
    else snprintf(out,cap,"{\"servers\":0}");return code;
}
int main(void){
    ServerSettings s;config_defaults(&s);s.public_listed=1;s.database[0]=s.log_file[0]=s.status_file[0]=s.metrics_file[0]=0;snprintf(s.owner_file,sizeof s.owner_file,"%s/doctor-owner",TEST_DIR);strcpy(s.listing_url,"https://example.invalid/api/");
    FILE *f=fopen(s.owner_file,"w");assert(f);fprintf(f,"OFP SERVER OWNER 1\nserver=11111111111111111111111111111111\ncredential=2222222222222222222222222222222222222222222222222222222222222222\nowner=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nexpires=4102444800\n");fclose(f);chmod(s.owner_file,0600);
    assert(!server_doctor(&s,1,1,0));struct stat st;char path[600];snprintf(path,sizeof path,"%s.matches",s.owner_file);assert(stat(path,&st));
    assert(server_doctor(&s,0,0,0));tls=0;assert(server_doctor(&s,1,1,0));tls=1;
    code=403;assert(server_doctor(&s,1,1,0));code=503;assert(server_doctor(&s,1,1,0));code=200;
    dns=0;assert(server_doctor(&s,1,1,0));dns=1;chmod(s.owner_file,0644);assert(server_doctor(&s,1,1,0));chmod(s.owner_file,0600);
    MatchOutbox box;assert(!outbox_open(&box,s.owner_file));assert(!outbox_add(&box,"33333333333333333333333333333333","44444444444444444444444444444444",s.listing_url,"action=match_delivery"));assert(server_doctor(&s,1,1,0));assert(box.count==1);
    assert(!outbox_ack(&box,"33333333333333333333333333333333"));rmdir(box.path);remove(s.owner_file);
    s.public_listed=0;int before=requests;assert(!server_doctor(&s,1,1,0)&&requests==before);
    puts("doctor: read-only checks surface TLS/DNS/API/expiry/privacy/queue-target failures; private mode stays offline");return 0;
}
