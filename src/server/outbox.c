/* SPDX-License-Identifier: MIT */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "server/outbox.h"
#include "common/atomic_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#ifndef _WIN32
#include <unistd.h>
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
static int hexid(const char *s){return strlen(s)==32 && strspn(s,"0123456789abcdef")==32;}
static int record_name(const char *name){char id[33];if(strlen(name)!=38||strcmp(name+32,".match"))return 0;memcpy(id,name,32);id[32]=0;return hexid(id);}
static int private_path(const char *path,int directory){
    struct stat st;
#ifndef _WIN32
    if(lstat(path,&st)||S_ISLNK(st.st_mode)||(st.st_mode&077))return -1;
#else
    if(stat(path,&st))return -1;
#endif
    return directory?(!S_ISDIR(st.st_mode)?-1:0):(!S_ISREG(st.st_mode)?-1:0);
}
static int load_record(const char *path,const char *event,OutboxRecord *r);
static int scan(MatchOutbox *b,char first[39],int verify){
    DIR *d;struct dirent *entry;b->count=0;b->bytes=0;b->oldest=0;b->failed=0;if(first)first[0]=0;
    if(private_path(b->path,1))return b->failed=1,-1;
    d=opendir(b->path);if(!d)return b->failed=1,-1;
    while((entry=readdir(d))!=NULL){char path[1200];struct stat st;
        if(!strcmp(entry->d_name,".")||!strcmp(entry->d_name,".."))continue;
        /* AtomicFile's private temporary/backup copies are never submitted. */
        if(entry->d_name[0]=='.'||strstr(entry->d_name,".bak"))continue;
        if(!record_name(entry->d_name)){b->failed=1;break;}
        snprintf(path,sizeof path,"%s/%s",b->path,entry->d_name);
        if(private_path(path,0)||stat(path,&st)||st.st_size<1||(uint64_t)st.st_size>OUTBOX_RECORD_MAX){b->failed=1;break;}
        if(verify){OutboxRecord record;char event[33];memcpy(event,entry->d_name,32);event[32]=0;if(load_record(path,event,&record)){b->failed=1;break;}outbox_record_free(&record);}
        if(!b->oldest||(uint64_t)st.st_mtime<b->oldest)b->oldest=(uint64_t)st.st_mtime;
        b->count++;b->bytes+=(size_t)st.st_size;
        if(first&&(!first[0]||strcmp(entry->d_name,first)<0))snprintf(first,39,"%s",entry->d_name);
    }
    closedir(d);return b->failed?-1:0;
}
int outbox_inspect(MatchOutbox *b,const char *owner_file){
    memset(b,0,sizeof *b);if(!owner_file||strlen(owner_file)+9>=sizeof b->path)return -1;
    snprintf(b->path,sizeof b->path,"%s.matches",owner_file);
    struct stat st;if(lstat(b->path,&st)&&errno==ENOENT)return 0;
    return scan(b,NULL,1);
}
int outbox_open(MatchOutbox *b,const char *owner_file){
    int result=outbox_inspect(b,owner_file);if(result)return result;
#ifndef _WIN32
    if(mkdir(b->path,0700)&&errno!=EEXIST)return -1;
#else
    return -1;
#endif
    return scan(b,NULL,0);
}
static int load_record(const char *path,const char *event,OutboxRecord *r){
    FILE *f;char header[32],id[64],server[64],url[300],length[40],*end;unsigned long size;
    memset(r,0,sizeof *r);if(private_path(path,0)||(f=fopen(path,"rb"))==NULL)return -1;
    int ok=fgets(header,sizeof header,f)&&!strcmp(header,"OFP MATCH OUTBOX 1\n")&&fgets(id,sizeof id,f)&&fgets(server,sizeof server,f)&&fgets(url,sizeof url,f)&&fgets(length,sizeof length,f);
    if(!ok){fclose(f);return -1;}
    id[strcspn(id,"\n")]=0;server[strcspn(server,"\n")]=0;url[strcspn(url,"\n")]=0;
    errno=0;size=strtoul(length,&end,10);
    if(errno||strcmp(end,"\n")||!size||size>OUTBOX_RECORD_MAX||!hexid(id)||strcmp(id,event)||!hexid(server)||strncmp(url,"https://",8)||strpbrk(url,"\r\n@")){fclose(f);return -1;}
    r->body=malloc((size_t)size+1);if(!r->body){fclose(f);return -1;}
    size_t n=fread(r->body,1,size,f);int trailing=fgetc(f);int failed=ferror(f);if(fclose(f))failed=1;r->body[n]=0;
    if(n!=size||trailing!=EOF||failed||strlen(r->body)!=size){outbox_record_free(r);return -1;}
    snprintf(r->event,sizeof r->event,"%s",id);snprintf(r->server,sizeof r->server,"%s",server);snprintf(r->url,sizeof r->url,"%s",url);return 0;
}
int outbox_target(const MatchOutbox *b,const char *server,const char *url){
    DIR *d=opendir(b->path);if(!d)return errno==ENOENT?0:-1;struct dirent *e;int result=0;
    while((e=readdir(d))!=NULL){if(!record_name(e->d_name))continue;char path[1200],id[33];OutboxRecord r;
        memcpy(id,e->d_name,32);id[32]=0;snprintf(path,sizeof path,"%s/%s",b->path,e->d_name);
        if(load_record(path,id,&r)){result=-1;break;}int mismatch=strcmp(r.server,server)||strcmp(r.url,url);outbox_record_free(&r);if(mismatch){result=-1;break;}
    }
    closedir(d);return result;
}
int outbox_add(MatchOutbox *b,const char *event,const char *server,const char *url,const char *body){
    char path[1200];AtomicFile file;FILE *f;OutboxRecord old;struct stat st;
    if(!hexid(event)||!hexid(server)||!url||strlen(url)>255||strncmp(url,"https://",8)||strpbrk(url,"\r\n@")||!body)return -1;
    size_t size=strlen(body);if(!size||size+700>OUTBOX_RECORD_MAX)return -1;
    /* Auth is attached at delivery, never saved in the queued report. */
    const char *keys[]={"owner_token=","owner_server=","server_id="};
    for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++){const char *at=body;while((at=strstr(at,keys[i]))){if(at==body||at[-1]=='&')return -1;at++;}}
    snprintf(path,sizeof path,"%s/%s.match",b->path,event);
    if(!stat(path,&st)){
        if(load_record(path,event,&old))return -1;
        int same=!strcmp(old.server,server)&&!strcmp(old.url,url)&&!strcmp(old.body,body);outbox_record_free(&old);return same?0:-1;
    }
    if(scan(b,NULL,0)||b->count>=OUTBOX_COUNT_MAX||b->bytes+size+700>OUTBOX_BYTES_MAX)return -1;
    f=atomic_file_open(&file,path);if(!f)return -1;
    fprintf(f,"OFP MATCH OUTBOX 1\n%s\n%s\n%s\n%zu\n",event,server,url,size);fwrite(body,1,size,f);
    if(atomic_file_commit(&file))return -1;
#ifndef _WIN32
    int fd=open(b->path,O_RDONLY);if(fd<0)return -1;int bad=fsync(fd);close(fd);if(bad)return -1;
#endif
    return scan(b,NULL,0);
}
int outbox_peek(MatchOutbox *b,OutboxRecord *r){
    char first[39],path[1200],id[33];memset(r,0,sizeof *r);if(scan(b,first,0))return -1;if(!first[0])return 0;
    memcpy(id,first,32);id[32]=0;snprintf(path,sizeof path,"%s/%s",b->path,first);
    return load_record(path,id,r)?-1:1;
}
int outbox_ack(MatchOutbox *b,const char *event){
    char path[1200];if(!hexid(event))return -1;snprintf(path,sizeof path,"%s/%s.match",b->path,event);
    if(remove(path)&&errno!=ENOENT)return -1;
#ifndef _WIN32
    int fd=open(b->path,O_RDONLY);if(fd<0)return -1;int error=fsync(fd);close(fd);if(error)return -1;
#endif
    return scan(b,NULL,0);
}
void outbox_record_free(OutboxRecord *r){free(r->body);memset(r,0,sizeof *r);}
