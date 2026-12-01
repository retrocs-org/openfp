/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "server/audit.h"
#include "common/atomic_file.h"
#include "common/cloud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#ifndef _WIN32
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
static int private_dir(const char *path) {
    struct stat st;if(mkdir(path,0700)&&errno!=EEXIST)return -1;
    return lstat(path,&st)||!S_ISDIR(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&077)?-1:0;
}
static int sync_dir(const AuditQueue *q){int fd=open(q->path,O_RDONLY|O_DIRECTORY);if(fd<0)return -1;int rc=fsync(fd);close(fd);return rc;}
static int filename(const char *name,uint64_t *number) {
    char prefix[21];if(strlen(name)!=59||name[20]!='-'||strcmp(name+53,".event"))return 0;
    memcpy(prefix,name,20);prefix[20]=0;if(strspn(prefix,"0123456789")!=20)return 0;
    char id[33];uint8_t raw[16];memcpy(id,name+21,32);id[32]=0;if(cloud_unhex(id,raw,16))return 0;
    *number=strtoull(prefix,NULL,10);return *number>0 && *number<UINT64_MAX;
}
static int read_record(const AuditQueue *q,const char *name,AuditEvent *event) {
    char path[1400],text[1300],value[321];struct stat st;uint8_t id[16];
    if(snprintf(path,sizeof path,"%s/%s",q->path,name)>=(int)sizeof path || lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&077))return -1;
    FILE *f=fopen(path,"rb");if(!f)return -1;size_t n=fread(text,1,sizeof text-1,f);int bad=ferror(f)||!feof(f);fclose(f);if(bad)return -1;text[n]=0;memset(event,0,sizeof *event);
    int version=!strncmp(text,"OFP AUDIT 2\n",12)?2:!strncmp(text,"OFP AUDIT 1\n",12)?1:0;
    if(!version||!cloud_field(text,"id",event->id,sizeof event->id)||cloud_unhex(event->id,id,16)||strncmp(name+21,event->id,32)||
       !cloud_field(text,"action",event->action,sizeof event->action)||(strcmp(event->action,"kick")&&strcmp(event->action,"ban")&&strcmp(event->action,"mute")&&strcmp(event->action,"unmute")&&strcmp(event->action,"unban")))return -1;
    if(!cloud_field(text,"actor",value,sizeof value))return -1;
    if(strcmp(value,"-")){if(cloud_unhex(value,id,16))return -1;memcpy(event->actor,value,33);}
    if(!cloud_field(text,"target",value,sizeof value))return -1;
    if(strcmp(value,"-")){if(cloud_unhex(value,id,16))return -1;memcpy(event->target,value,33);}
    if(!cloud_field(text,"occurred",value,sizeof value)||strspn(value,"0123456789")!=strlen(value))return -1;
    event->occurred=strtoull(value,NULL,10);
    if(!cloud_field(text,"expires",value,sizeof value)||strspn(value,"0123456789")!=strlen(value))return -1;
    event->expires=strtoull(value,NULL,10);
    if(!cloud_field(text,"reason",value,sizeof value))return -1;
    if(strcmp(value,"-")){n=strlen(value)/2;if(n>=sizeof event->reason||cloud_unhex(value,event->reason,n))return -1;event->reason[n]=0;}
    if(version==1)strcpy(event->outcome,"reported");
    else if(!cloud_field(text,"outcome",event->outcome,sizeof event->outcome)||
            (strcmp(event->outcome,"pending")&&strcmp(event->outcome,"completed")&&strcmp(event->outcome,"failed")&&strcmp(event->outcome,"interrupted")))return -1;
    return 0;
}
static int save_record(AuditQueue *q,const char *path,const AuditEvent *event) {
    char reason[321];AtomicFile a;FILE *f=atomic_file_open(&a,path);if(!f)return -1;
    cloud_hex(event->reason,strlen(event->reason),reason);
    fprintf(f,"OFP AUDIT 2\nid=%s\naction=%s\nactor=%s\ntarget=%s\noccurred=%llu\nexpires=%llu\nreason=%s\noutcome=%s\n",event->id,event->action,event->actor[0]?event->actor:"-",event->target[0]?event->target:"-",(unsigned long long)event->occurred,(unsigned long long)event->expires,reason[0]?reason:"-",event->outcome);
    if(atomic_file_commit(&a))return -1;
    char backup[1440];snprintf(backup,sizeof backup,"%s.bak",path);unlink(backup);
    return sync_dir(q)?-2:0;
}
int audit_open(AuditQueue *q,const char *owner_file,const char *server) {
    char root[1200];uint8_t id[16];memset(q,0,sizeof *q);q->next=1;
    if(!owner_file||!*owner_file||cloud_unhex(server,id,16)||snprintf(root,sizeof root,"%s.events",owner_file)>=(int)sizeof root||private_dir(root)||
       snprintf(q->path,sizeof q->path,"%s/%s",root,server)>=(int)sizeof q->path||private_dir(q->path))return -1;
    DIR *d=opendir(q->path);if(!d)return -1;struct dirent *e;AuditEvent event;int rc=0;
    while((e=readdir(d))) {uint64_t seq;if(!filename(e->d_name,&seq)){size_t n=strlen(e->d_name);if(n>=6&&!strcmp(e->d_name+n-6,".event")){rc=-1;break;}continue;}
        if(++q->count>4096||read_record(q,e->d_name,&event)){rc=-1;break;}if(!strcmp(event.outcome,"pending"))q->pending++;if(seq>=q->next)q->next=seq+1;
    }
    closedir(d);if(rc)return rc;
    int fd=open(root,O_RDONLY|O_DIRECTORY);if(fd<0)return -1;rc=fsync(fd);close(fd);if(rc)return -1;
    char parent[1200];snprintf(parent,sizeof parent,"%s",root);char *slash=strrchr(parent,'/');if(slash){if(slash==parent)slash[1]=0;else *slash=0;}else strcpy(parent,".");
    fd=open(parent,O_RDONLY|O_DIRECTORY);if(fd<0)return -1;rc=fsync(fd);close(fd);return rc;
}
int audit_append(AuditQueue *q,const AuditEvent *event) {
    char path[1400];uint8_t raw[16];
    if(!q->path[0]||q->count>=4096||q->next==UINT64_MAX||cloud_unhex(event->id,raw,16)||
       (strcmp(event->outcome,"pending")&&strcmp(event->outcome,"completed")&&strcmp(event->outcome,"failed")&&strcmp(event->outcome,"interrupted")))return -1;
    if(snprintf(path,sizeof path,"%s/%020llu-%s.event",q->path,(unsigned long long)q->next,event->id)>=(int)sizeof path)return -1;
    if(save_record(q,path,event)){if(unlink(path)&&errno!=ENOENT){q->count++;q->next++;q->pending+=!strcmp(event->outcome,"pending");}sync_dir(q);return -1;}
    q->count++;q->next++;if(!strcmp(event->outcome,"pending"))q->pending++;
    return 0;
}
int audit_finish(AuditQueue *q,const char *id,const char *outcome) {
    if(strlen(id)!=32)return -1;
    if(strcmp(outcome,"completed")&&strcmp(outcome,"failed")&&strcmp(outcome,"interrupted"))return -1;
    DIR *d=opendir(q->path);if(!d)return -1;struct dirent *entry;int result=-1;
    while((entry=readdir(d))) {
        uint64_t seq;if(!filename(entry->d_name,&seq)||strncmp(entry->d_name+21,id,32))continue;
        AuditEvent event;char path[1400];if(read_record(q,entry->d_name,&event))break;
        if(strcmp(event.outcome,"pending")){result=strcmp(event.outcome,outcome)?-1:0;break;}
        snprintf(event.outcome,sizeof event.outcome,"%s",outcome);
        if(snprintf(path,sizeof path,"%s/%s",q->path,entry->d_name)>=(int)sizeof path)break;
        result=save_record(q,path,&event);if((!result||result==-2)&&q->pending)q->pending--;break;
    }
    closedir(d);return result;
}
int audit_recover(AuditQueue *q,int (*receipt)(const char *id)) {
    DIR *d=opendir(q->path);if(!d)return -1;struct dirent *entry;int rc=0;
    while((entry=readdir(d))) {
        uint64_t seq;if(!filename(entry->d_name,&seq))continue;AuditEvent event;
        if(read_record(q,entry->d_name,&event)){rc=-1;break;}
        if(strcmp(event.outcome,"pending"))continue;
        int applied=strcmp(event.action,"kick")&&receipt?receipt(event.id):0;
        if(applied<0||audit_finish(q,event.id,applied?"completed":"interrupted")){rc=-1;break;}
    }
    closedir(d);if(!rc)q->pending=0;return rc;
}
int audit_peek(AuditQueue *q,AuditEvent *event,char file[128]) {
    DIR *d=opendir(q->path);if(!d)return -1;struct dirent *e;uint64_t best=UINT64_MAX;file[0]=0;
    while((e=readdir(d))){uint64_t seq;if(filename(e->d_name,&seq)&&seq<best){best=seq;snprintf(file,128,"%s",e->d_name);}}
    closedir(d);if(!file[0])return q->count?-1:0;return read_record(q,file,event)?-1:1;
}
int audit_ack(AuditQueue *q,const char *file) {
    AuditEvent event;if(read_record(q,file,&event)||!strcmp(event.outcome,"pending"))return -1;
    uint64_t seq;char path[1400];if(!filename(file,&seq)||snprintf(path,sizeof path,"%s/%s",q->path,file)>=(int)sizeof path||unlink(path))return -1;
    if(q->count)q->count--;
    return sync_dir(q);
}
#else
int audit_open(AuditQueue *q,const char *p,const char *s){(void)q;(void)p;(void)s;return -1;}
int audit_append(AuditQueue *q,const AuditEvent *e){(void)q;(void)e;return -1;}
int audit_peek(AuditQueue *q,AuditEvent *e,char f[128]){(void)q;(void)e;(void)f;return -1;}
int audit_finish(AuditQueue *q,const char *id,const char *outcome){(void)q;(void)id;(void)outcome;return -1;}
int audit_recover(AuditQueue *q,int (*receipt)(const char *id)){(void)q;(void)receipt;return -1;}
int audit_ack(AuditQueue *q,const char *f){(void)q;(void)f;return -1;}
#endif
