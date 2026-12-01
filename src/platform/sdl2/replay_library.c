/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <ctype.h>
#include <dirent.h>
#include "platform/sdl2/replay_library.h"
#include "platform/sdl2/netui.h"
#include "common/http.h"
/* Only copied paths and file/HTTP data cross the worker boundary. No Game/UI calls. */
typedef struct {
    SDL_Thread *thread; SDL_atomic_t done,cancelled;
    char directory[1100],downloads[1100],last[1100],search[49],map[64],mode[24]; int favorites,page; ReplayLibrary result;
} Scan;
static Scan *scan,*next_scan;
static int before(const ReplayLibraryEntry *a,const ReplayLibraryEntry *b)
{ if(a->last!=b->last)return a->last>b->last;
  if(a->favorite!=b->favorite)return a->favorite>b->favorite;
  if(a->modified!=b->modified)return a->modified>b->modified;
  return strcmp(a->path,b->path)<0; }
static int compare_entry(const void *aa,const void *bb) {
    const ReplayLibraryEntry *a=aa,*b=bb;return before(a,b)?-1:before(b,a)?1:0;
}
static void inspect_entry(ReplayLibraryEntry *e,const char *path,int last)
{
    struct stat st;ReplayMeta meta;const char *base=strrchr(path,'/');char nm[64],world[24];unsigned date,hour;
    memset(e,0,sizeof *e);snprintf(e->path,sizeof e->path,"%s",path);
    if(stat(path,&st)||!S_ISREG(st.st_mode)){e->path[0]=0;return;}
    e->size=(long)st.st_size;e->modified=st.st_mtime;
    base=base?base+1:path;snprintf(nm,sizeof nm,"%.60s",base);char *dot=strstr(nm,".ofprep");if(dot)*dot=0;
    if(sscanf(nm,"%8u-%6u-%23s",&date,&hour,world)==3)snprintf(e->label,sizeof e->label,"%s MATCH",world);
    else snprintf(e->label,sizeof e->label,"%s",nm);
    for(char *p=e->label;*p;p++)if(*p=='-'||*p=='_')*p=' ';
    replay_meta_read(path,&meta);e->favorite=meta.favorite;snprintf(e->title,sizeof e->title,"%s",meta.title);
    if(meta.title[0])snprintf(e->label,sizeof e->label,"%s",meta.title);
    e->last=last;
    if(last){snprintf(e->label,sizeof e->label,"THE LAST MATCH");e->favorite=0;e->when[0]=0;}
}
static int collect(Scan *job,ReplayLibraryEntry **entries,size_t *n,size_t *capacity,const char *path,int last) {
    ReplayLibraryEntry e;ReplayLibrary *out=&job->result;int i;
    inspect_entry(&e,path,last);if(!e.path[0])return 0;
    replay_info_cached(e.path,&e.info);
    if(e.info.map[0]) {for(i=0;i<out->maps_count&&strcmp(out->maps[i],e.info.map);i++){}if(i==out->maps_count&&i<128)snprintf(out->maps[out->maps_count++],64,"%s",e.info.map);}
    if(e.info.mode[0]) {for(i=0;i<out->modes_count&&strcmp(out->modes[i],e.info.mode);i++){}if(i==out->modes_count&&i<16)snprintf(out->modes[out->modes_count++],24,"%s",e.info.mode);}
    if(!replay_library_match(&e,job->search,job->favorites,job->map,job->mode))return 0;
    if(*n==*capacity){size_t cap=*capacity?*capacity*2:128;void *next=realloc(*entries,cap*sizeof e);if(!next)return -1;*entries=next;*capacity=cap;}
    (*entries)[(*n)++]=e;return 0;
}
static int scan_worker(void *arg)
{
    Scan *job=arg;const char *dirs[]={job->directory,job->downloads};ReplayLibrary *out=&job->result;
    ReplayLibraryEntry *entries=NULL;size_t n=0,capacity=0;int failed=0;
    for(int d=0;d<2&&!SDL_AtomicGet(&job->cancelled)&&!failed;d++){
        DIR *dir;struct dirent *de;if(d&&!strcmp(dirs[0],dirs[1]))continue;
        dir=opendir(dirs[d]);if(!dir)continue;
        while(!SDL_AtomicGet(&job->cancelled)&&(de=readdir(dir))!=NULL){
            char path[1100];size_t len=strlen(de->d_name);
            if(len<8||strcmp(de->d_name+len-7,".ofprep"))continue;
            if(snprintf(path,sizeof path,"%s/%s",dirs[d],de->d_name)>=1024||!strcmp(path,job->last))continue;
            if(collect(job,&entries,&n,&capacity,path,0)){failed=1;break;}
        }
        closedir(dir);
    }
    if(!failed&&!SDL_AtomicGet(&job->cancelled))failed=collect(job,&entries,&n,&capacity,job->last,1)!=0;
    if(!failed&&!SDL_AtomicGet(&job->cancelled)) {
        size_t offset; qsort(entries,n,sizeof *entries,compare_entry);out->total=(int)n;
        out->page=job->page;if(out->page<0)out->page=0;
        if(n&&(size_t)out->page>(n-1)/REPLAY_LIBRARY_MAX)out->page=(int)((n-1)/REPLAY_LIBRARY_MAX);
        if(!n)out->page=0;
        offset=(size_t)out->page*REPLAY_LIBRARY_MAX;out->count=(int)(n-offset);
        if(out->count>REPLAY_LIBRARY_MAX)out->count=REPLAY_LIBRARY_MAX;
        if(out->count)memcpy(out->entries,entries+offset,(size_t)out->count*sizeof *entries);
        snprintf(out->status,sizeof out->status,"%d MATCHES  PAGE %d/%d",out->total,out->page+1,out->total?(out->total-1)/REPLAY_LIBRARY_MAX+1:1);
    }else if(failed){out->truncated=1;snprintf(out->status,sizeof out->status,"NO MEMORY FOR REPLAYS - R: RETRY");}
    free(entries);SDL_AtomicSet(&job->done,1);return 0;
}
static int scan_launch(Scan *s){s->thread=SDL_CreateThread(scan_worker,"replay-library",s);if(!s->thread)return -1;scan=s;return 0;}
int replay_library_start(ReplayLibrary *list,const char *directory,const char *downloads,const char *last) {
    return replay_library_query(list,directory,downloads,last,"",0,"","",0);
}
int replay_library_query(ReplayLibrary *list,const char *directory,const char *downloads,const char *last,
                         const char *search,int favorites,const char *map,const char *mode,int page)
{
    Scan *s=calloc(1,sizeof *s);if(!s)return -1;
    snprintf(s->search,sizeof s->search,"%s",search);snprintf(s->map,sizeof s->map,"%s",map);snprintf(s->mode,sizeof s->mode,"%s",mode);s->favorites=favorites;s->page=page;
    snprintf(s->directory,sizeof s->directory,"%s",directory);snprintf(s->downloads,sizeof s->downloads,"%s",downloads);snprintf(s->last,sizeof s->last,"%s",last);
    if(scan){SDL_AtomicSet(&scan->cancelled,1);free(next_scan);next_scan=s;}
    else if(scan_launch(s)){free(s);return -1;}
    list->loading=1;snprintf(list->status,sizeof list->status,"READING REPLAYS... BACK: CANCEL");return 0;
}
void replay_library_cancel(ReplayLibrary *list){if(scan)SDL_AtomicSet(&scan->cancelled,1);free(next_scan);next_scan=NULL;list->loading=0;snprintf(list->status,sizeof list->status,"SCAN CANCELLED - R: RETRY");}
int replay_library_poll(ReplayLibrary *list)
{
    int result=0;
    if(scan&&SDL_AtomicGet(&scan->done)){
        SDL_WaitThread(scan->thread,NULL);
        if(!SDL_AtomicGet(&scan->cancelled)&&!next_scan){*list=scan->result;result=1;}
        free(scan);scan=NULL;
    }
    if(!scan&&next_scan){Scan *s=next_scan;next_scan=NULL;if(scan_launch(s)){free(s);list->loading=0;snprintf(list->status,sizeof list->status,"CANNOT READ REPLAYS - R: RETRY");}}
    return result;
}
void replay_library_shutdown(void){free(next_scan);next_scan=NULL;if(scan){SDL_AtomicSet(&scan->cancelled,1);SDL_WaitThread(scan->thread,NULL);free(scan);scan=NULL;}}
static int contains(const char *s,const char *q)
{
    for(;*s;s++){const char *a=s,*b=q;while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}if(!*b)return 1;}return !*q;
}
int replay_library_match(const ReplayLibraryEntry *e,const char *search,int favorites,const char *map,const char *mode)
{
    return (!favorites||e->favorite)&&(!map[0]||!strcmp(map,e->info.map))&&(!mode[0]||!strcmp(mode,e->info.mode))&&
        (!search[0]||contains(e->label,search)||contains(e->info.map,search)||contains(e->info.mode,search));
}

typedef struct {
    SDL_Thread *thread;SDL_atomic_t done,cancelled,phase;
    char listing[400],host[64],directory[1100],error[128];int port,id;char *body;
} Fetch;
static Fetch *fetch,*next_fetch;
static int transfer_cancelled(void *ctx) { return SDL_AtomicGet((SDL_atomic_t *)ctx); }
static int fetch_worker(void *arg)
{
    Fetch *f=arg;char url[700],q[160]="",where[100];char *json=malloc(65536);int status;
    SDL_AtomicSet(&f->phase,1);
    if(!json){strcpy(f->error,"NO MEMORY");goto done;}
    snprintf(where,sizeof where,"%.63s:%d",f->host,f->port);http_form(q,sizeof q,"server",where);
    snprintf(url,sizeof url,"%s%saction=matches&limit=20&%s",f->listing,strchr(f->listing,'?')?"&":"?",q);
    status=http_request_cancel(url,NULL,json,65536,5000,transfer_cancelled,&f->cancelled);if(status==200)f->id=browser_replay_id(json);free(json);
    if(SDL_AtomicGet(&f->cancelled))goto done;
    if(status!=200){strcpy(f->error,"REPLAY SERVICE UNAVAILABLE - RETRY");goto done;}
    if(!f->id){strcpy(f->error,"NO RECORDED MATCH FOR THIS SERVER");goto done;}
    f->body=calloc(1,3200000);if(!f->body){strcpy(f->error,"NO MEMORY");goto done;}
    SDL_AtomicSet(&f->phase,2);snprintf(url,sizeof url,"%s%saction=replay&id=%d",f->listing,strchr(f->listing,'?')?"&":"?",f->id);
    status=http_request_cancel(url,NULL,f->body,3200000,15000,transfer_cancelled,&f->cancelled);
    if(status!=200||(strncmp(f->body,"OFPREPLAY 1\n",12)&&strncmp(f->body,"OFPREPLAY 2\n",12)&&strncmp(f->body,"OFPREPLAY 1\r\n",13)&&strncmp(f->body,"OFPREPLAY 2\r\n",13)))strcpy(f->error,"REPLAY DOWNLOAD FAILED - RETRY");
done:SDL_AtomicSet(&f->done,1);return 0;
}
static void fetch_free(Fetch *f){if(f){free(f->body);free(f);}}
static int fetch_launch(Fetch *f){f->thread=SDL_CreateThread(fetch_worker,"replay-download",f);if(!f->thread)return -1;fetch=f;return 0;}
int replay_fetch_start(const char *listing,const char *host,int port,const char *directory)
{
    Fetch *f=calloc(1,sizeof *f);if(!f)return -1;snprintf(f->listing,sizeof f->listing,"%s",listing);snprintf(f->host,sizeof f->host,"%s",host);f->port=port;snprintf(f->directory,sizeof f->directory,"%s",directory);http_init();
    if(fetch){SDL_AtomicSet(&fetch->cancelled,1);fetch_free(next_fetch);next_fetch=f;}
    else if(fetch_launch(f)){fetch_free(f);return -1;}
    return 0;
}
int replay_fetch_busy(void){return next_fetch||(fetch&&!SDL_AtomicGet(&fetch->cancelled));}
void replay_fetch_cancel(void){if(fetch)SDL_AtomicSet(&fetch->cancelled,1);fetch_free(next_fetch);next_fetch=NULL;}
int replay_fetch_poll(char *path,size_t cap,char status[128])
{
    int result=0;
    if(fetch&&SDL_AtomicGet(&fetch->done)){
        Fetch *f=fetch;SDL_WaitThread(f->thread,NULL);
        if(!SDL_AtomicGet(&f->cancelled)&&!next_fetch){
            if(f->error[0]){snprintf(status,128,"%s",f->error);result=-1;}
            else{
                char host[64],temp[1200];FILE *out;int suffix,ok=0;
                snprintf(host,sizeof host,"%s",f->host);for(char *p=host;*p;p++)if(!isalnum((unsigned char)*p))*p='-';
                for(suffix=0;suffix<1000;suffix++){snprintf(path,cap,"%.950s/openfirepower-%s-%d-%d.ofprep",f->directory,host,f->id,suffix);out=fopen(path,"rb");if(!out)break;fclose(out);}
                if(suffix<1000){snprintf(temp,sizeof temp,"%s.part",path);out=fopen(temp,"wb");if(out){size_t n=strlen(f->body);ok=fwrite(f->body,1,n,out)==n;if(fclose(out))ok=0;}
                    if(ok){Replay r={0};ok=replay_load(&r,temp)==0;replay_free(&r);}
                    if(ok)ok=rename(temp,path)==0;
                    if(!ok)remove(temp);
                }
                if(!ok){snprintf(status,128,"CANNOT SAVE OR READ DOWNLOADED REPLAY");result=-1;}else result=1;
            }
        }
        fetch_free(f);fetch=NULL;
    }
    if(!fetch&&next_fetch){Fetch *f=next_fetch;next_fetch=NULL;if(fetch_launch(f)){fetch_free(f);snprintf(status,128,"CANNOT START REPLAY DOWNLOAD");result=-1;}}
    if(replay_fetch_busy())snprintf(status,128,fetch&&SDL_AtomicGet(&fetch->phase)==2?"DOWNLOADING REPLAY... BACK: CANCEL":"FINDING REPLAY... BACK: CANCEL");
    return result;
}
void replay_fetch_shutdown(void){replay_fetch_cancel();if(fetch){SDL_WaitThread(fetch->thread,NULL);fetch_free(fetch);fetch=NULL;}}
