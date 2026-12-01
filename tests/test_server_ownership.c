/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "server/ownership.h"
#include "server/config.h"
#include "common/cloud.h"
#ifndef _WIN32
#include <unistd.h>
#endif
static int tls=1,status=200,requests,delegated=1;
static char sent[1800],prepared[1800];
static int pair_state,lose_prepare,lose_commit,fail_install;
int fixture_http_init(void){return 0;}
int fixture_tls(void){return tls;}
int fixture_request(const char *url,const char *body,char *out,size_t cap,int timeout){
    assert(!strcmp(url,CLOUD_API)&&timeout<=6000);requests++;snprintf(sent,sizeof sent,"%s",body);
    if(strstr(body,"action=server_pair_prepare")){pair_state=1;snprintf(prepared,sizeof prepared,"%s",body);}
    if(strstr(body,"action=server_pair_resume")&&!pair_state)return 404;
    if(strstr(body,"action=server_pair_commit")){pair_state=2;
        if(fail_install){assert(!rename(TEST_DIR "/owner.ini",TEST_DIR "/owner.ini.held"));assert(!mkdir(TEST_DIR "/owner.ini",0700));fail_install=0;}
    }
    if(strstr(body,"action=server_pair_"))snprintf(out,cap,"server=11111111111111111111111111111111\nowner=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nowner_name=Owner\nexpires=4102444800\nstate=%s\n",pair_state==2?"committed":"prepared");
    else snprintf(out,cap,"owner=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nowner_name=Owner\nexpires=4102444800\nadmins=1\nadmin0=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n");
    if(lose_prepare&&strstr(body,"action=server_pair_prepare")){lose_prepare=0;return -1;}
    if(lose_commit&&strstr(body,"action=server_pair_commit")){lose_commit=0;return -1;}
    return status;
}
static int role(void *ctx,const char *id){(void)ctx;return !strcmp(id,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")?2:delegated&&!strcmp(id,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")?1:0;}
static Server server;
static int save_restriction(void *ctx,const char *action,const ModerationEntry *e,const char *id){(void)ctx;(void)action;(void)id;server.moderation[0]=*e;return 1;}
static int audits;static char audit_actor[33],audit_target[33];
static int audit(void *ctx,const char *action,const char *actor,const char *target,const char *reason,uint64_t expires,char event_id[33]){(void)expires;event_id[0]=0;
    (void)ctx;assert(!strcmp(action,"kick")||!strcmp(action,"ban"));assert(reason);audits++;
    snprintf(audit_actor,sizeof audit_actor,"%s",actor);snprintf(audit_target,sizeof audit_target,"%s",target);return 0;
}

int main(void){
    const char *path=TEST_DIR "/owner.ini";char error[128],text[600]={0};ServerOwner o,next;uint8_t sid[16]={7};struct stat st;FILE *f;
    remove(TEST_DIR "/owner.ini.pairing");remove(TEST_DIR "/owner.ini.pairing.bak");remove(path);assert(server_owner_load(&o,path,error));
    int initial=requests;assert(server_owner_pair(TEST_DIR "/missing/owner.ini","ABC23DEF45",error)&&requests==initial);
    assert(!server_owner_pair(path,"abc23-def45",error));assert(strstr(prepared,"pin=ABC23DEF45")&&!strstr(prepared,"password=")&&!strstr(prepared,"username=")&&strstr(prepared,"credential_hash="));
    assert(!server_owner_load(&o,path,error)&&strlen(o.id)==32&&strlen(o.credential)==64&&o.expires==4102444800ULL);assert(!stat(path,&st));
#ifndef _WIN32
    assert((st.st_mode&0777)==0600);assert(!chmod(path,0644));assert(server_owner_load(&o,path,error));assert(!chmod(path,0600));assert(!server_owner_load(&o,path,error));
#endif
    f=fopen(path,"rb");assert(f);fread(text,1,sizeof text-1,f);fclose(f);assert(!strstr(text,"password")&&!strstr(text,"session=")&&!strstr(text,"ABC23DEF45"));
    assert(!server_owner_fetch(&o,sid,1,&next,error)&&next.admins==1&&!strcmp(next.owner,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    assert(strstr(sent,"owner_token=")&&strstr(sent,"server_id=")&&!strstr(sent,"password="));
    tls=0;int before=requests;assert(server_owner_fetch(&o,sid,1,&next,error)&&requests==before);assert(server_owner_pair(path,"ABC23DEF45",error)&&requests==before);tls=1;
    status=401;assert(server_owner_pair(path,"ABC23DEF45",error));ServerOwner saved;assert(!server_owner_load(&saved,path,error)&&!strcmp(saved.credential,o.credential));status=200;
    status=200;
    // Lost responses recover the same durable token/identity without a new PIN.
    remove(TEST_DIR "/owner.ini.pairing");pair_state=0;lose_prepare=1;
    assert(server_owner_pair(path,"ABC23DEF45",error));assert(server_owner_pending(path)==1);
    assert(!server_owner_load(&saved,path,error)&&!strcmp(saved.credential,o.credential));
    assert(!server_owner_resume(path,error)&&!server_owner_pending(path));assert(!server_owner_load(&saved,path,error));
    assert(strcmp(saved.credential,o.credential));o=saved;
    pair_state=0;lose_commit=1;assert(server_owner_pair(path,"ABC23DEF45",error));assert(pair_state==2&&server_owner_pending(path));
    assert(!server_owner_load(&saved,path,error)&&!strcmp(saved.credential,o.credential));
    assert(!server_owner_resume(path,error)&&!server_owner_pending(path));assert(!server_owner_load(&saved,path,error)&&strcmp(saved.credential,o.credential));o=saved;
    pair_state=0;fail_install=1;assert(server_owner_pair(path,"ABC23DEF45",error));
    assert(pair_state==2&&server_owner_pending(path));
    assert(!rmdir(path)&&!rename(TEST_DIR "/owner.ini.held",path));
    assert(!server_owner_load(&saved,path,error)&&!strcmp(saved.credential,o.credential));
    assert(!server_owner_resume(path,error)&&!server_owner_pending(path));assert(!server_owner_load(&saved,path,error)&&strcmp(saved.credential,o.credential));o=saved;
    assert(server_owner_expiry_warning(0,100)==0);
    assert(server_owner_expiry_warning(100,100)==-1);
    assert(server_owner_expiry_warning(100+86400,100)==1);
    assert(server_owner_expiry_warning(100+7*86400,100)==7);
    assert(server_owner_expiry_warning(100+14*86400,100)==14);
    assert(server_owner_expiry_warning(100+15*86400,100)==0);
    before=requests;assert(server_owner_pair(path,"too-short",error)&&requests==before);
    server_default_config(&server.cfg);strcpy(server.cfg.cloud_server,"cloud");server.hooks.cloud_role=role;
    for(int i=0;i<4;i++)server.c[i].used=server.c[i].authed=1;
    strcpy(server.c[0].account_id,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");strcpy(server.c[1].account_id,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");strcpy(server.c[2].name,"Owner");server.c[3].admin=1;
    server_refresh_cloud_roles(&server);assert(server.c[0].admin&&server.c[1].admin&&!server.c[2].admin&&!server.c[3].admin);
    server.hooks.admin_event=audit;server.hooks.moderation_change=save_restriction;strcpy(server.c[0].name,"Owner");strcpy(server.c[1].name,"Admin");strcpy(server.c[2].name,"Player");
    for(int i=0;i<4;i++)server.c[i].slot=-1;
    char reply[256];server_command_as(&server,&server.c[1],"kick Owner",reply,sizeof reply);
    assert(strstr(reply,"cannot kick")&&!server.c[0].gone&&!audits);
    server_command_as(&server,&server.c[1],"ban OWNER reason",reply,sizeof reply);
    assert(strstr(reply,"cannot kick")&&!server.c[0].gone&&!server.nmem_bans&&!audits);
    strcpy(server.c[2].account_id,"cccccccccccccccccccccccccccccccc");
    server_command_as(&server,&server.c[1],"kick Player",reply,sizeof reply);
    assert(server.c[2].gone&&audits==1&&!strcmp(audit_actor,server.c[1].account_id)&&!strcmp(audit_target,server.c[2].account_id));
    delegated=0;server_command_as(&server,&server.c[1],"ban Owner",reply,sizeof reply);
    assert(strstr(reply,"cloud admins")&&!server.c[0].gone&&!server.nmem_bans&&audits==1);
    server_command_as(&server,&server.c[0],"kick Admin",reply,sizeof reply);assert(server.c[1].gone&&audits==2);
    server.c[1].gone=0;server.c[1].used=1;server.c[1].key_id[0]=2;server.c[1].addr.ip=123;
    server_command_as(&server,&server.c[0],"ban Admin reason",reply,sizeof reply);assert(server_moderation_active(&server,"ban",server.c[1].key_id,0)&&!server_moderation_active(&server,"ban",server.c[0].key_id,123)&&audits==3);
    server.c[1].gone=0;server.c[1].used=1;
    delegated=0;server_refresh_cloud_roles(&server);assert(server.c[0].admin&&!server.c[1].admin&&!server.c[2].admin&&!server.c[3].admin);
    ServerSettings settings;ServerConfig config;config_defaults(&settings);strcpy(settings.admin_password,"private-admin");
    settings.public_listed=1;config_to_server(&settings,&config);assert(!config.admin_password[0]&&config.cloud_server[0]);
    settings.public_listed=0;config_to_server(&settings,&config);assert(!strcmp(config.admin_password,"private-admin")&&!config.cloud_server[0]);
    remove(path);remove(TEST_DIR "/owner.ini.bak");puts("Server ownership: private scoped credentials, HTTPS only, failed-pairing preservation, owner/admin grants and live revocation passed");return 0;
}
