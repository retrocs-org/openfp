/* SPDX-License-Identifier: MIT */
#if defined(__linux__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#ifdef __amigaos__
#include <proto/dos.h>
#endif
#include "common/replay_meta.h"

const char *replay_mode_name(unsigned e)
{
    return e&EXTRA_ANNIHILATION?"ANNIHILATION":e&EXTRA_TDM?"TEAM DEATHMATCH":e&EXTRA_CONQUEST?"CONQUEST":e&EXTRA_HARDPOINT?"HARDPOINT":e&EXTRA_KILLCONF?"KILL CONFIRMED":e&EXTRA_WARLORD?"WARLORD":e&EXTRA_HILL?"FLAG / HILL":"CAPTURE THE FLAG";
}
static void clean(char *out,size_t cap,const char *in)
{
    size_t n=0;while(*in&&*in!='\n'&&*in!='\r'&&n+1<cap){unsigned c=(unsigned char)*in++;out[n++]=c>=32&&c<127?(char)c:'?';}out[n]=0;
}
int replay_meta_read(const char *path,ReplayMeta *m)
{
    char name[1200],line[128];FILE *f;int valid=0;memset(m,0,sizeof *m);
    if(snprintf(name,sizeof name,"%s.meta",path)>=(int)sizeof name)return -1;
    f=fopen(name,"rb");if(!f)return errno==ENOENT?0:-1;
    int version=0;
    if(fgets(line,sizeof line,f)&&(!strcmp(line,"OFPREPLAYMETA 1\n")||!strcmp(line,"OFPREPLAYMETA 2\n"))){
        version=!strcmp(line,"OFPREPLAYMETA 2\n")?2:1;
        if(fgets(line,sizeof line,f)&&(!strcmp(line,"favorite=0\n")||!strcmp(line,"favorite=1\n"))&&(m->favorite=line[9]-'0',1)&&fgets(line,sizeof line,f)&&!strncmp(line,"name=",5)){clean(m->title,sizeof m->title,line+5);valid=1;}
        if(valid&&version==2){unsigned count=0;int end=0;valid=fgets(line,sizeof line,f)&&sscanf(line,"marks=%u%n",&count,&end)==1&&line[end]=='\n'&&line[end+1]==0&&count<=REPLAY_MARKS_MAX;
            for(unsigned i=0;valid&&i<count;i++){unsigned tick;int used=0;valid=fgets(line,sizeof line,f)&&sscanf(line,"mark=%u %n",&tick,&used)==1&&used>0&&tick<=REPLAY_MAX_TICKS;
                if(valid){m->mark[i].tick=tick;clean(m->mark[i].label,sizeof m->mark[i].label,line+used);if(!m->mark[i].label[0]||(i&&tick<=m->mark[i-1].tick))valid=0;else m->marks++;}}
        }
    }
    fclose(f);if(!valid){memset(m,0,sizeof *m);return -1;}return 0;
}
int replay_meta_write(const char *path,const ReplayMeta *m)
{
    char name[1200],temp[1210],backup[1210],title[49];FILE *f;int ok,had=0;
    if(snprintf(name,sizeof name,"%s.meta",path)>=(int)sizeof name)return -1;
    snprintf(temp,sizeof temp,"%s.tmp",name);snprintf(backup,sizeof backup,"%s.bak",name);clean(title,sizeof title,m->title);
    f=fopen(temp,"wb");if(!f)return -1;
    if(m->marks>REPLAY_MARKS_MAX){fclose(f);remove(temp);return -1;}
    ok=fprintf(f,"OFPREPLAYMETA 2\nfavorite=%d\nname=%s\nmarks=%u\n",!!m->favorite,title,m->marks)>0;
    for(unsigned i=0;i<m->marks;i++){char label[49];clean(label,sizeof label,m->mark[i].label);if(!label[0]||m->mark[i].tick>REPLAY_MAX_TICKS||(i&&m->mark[i].tick<=m->mark[i-1].tick)||fprintf(f,"mark=%u %s\n",(unsigned)m->mark[i].tick,label)<0)ok=0;}
    if(fclose(f))ok=0;
    if(!ok){remove(temp);return -1;}
    f=fopen(name,"rb");if(f){fclose(f);remove(backup);if(rename(name,backup)){remove(temp);return -1;}had=1;}
    if(rename(temp,name)){if(had)rename(backup,name);remove(temp);return -1;}
    if(had)remove(backup);
    return 0;
}
int replay_mark_set(ReplayMeta *m,uint32_t tick,const char *label){
    if(tick>REPLAY_MAX_TICKS||m->marks>REPLAY_MARKS_MAX)return -1;
    char safe[49];clean(safe,sizeof safe,label);if(!safe[0])return -1;
    unsigned i;for(i=0;i<m->marks&&m->mark[i].tick<tick;i++){}
    if(i==m->marks||m->mark[i].tick!=tick){if(m->marks==REPLAY_MARKS_MAX)return -1;memmove(m->mark+i+1,m->mark+i,(m->marks-i)*sizeof *m->mark);m->marks++;}
    m->mark[i].tick=tick;snprintf(m->mark[i].label,sizeof m->mark[i].label,"%s",safe);return 0;
}
int replay_mark_remove(ReplayMeta *m,unsigned i){if(i>=m->marks||m->marks>REPLAY_MARKS_MAX)return -1;memmove(m->mark+i,m->mark+i+1,(--m->marks-i)*sizeof *m->mark);return 0;}
int replay_is_kept(const char *path) { ReplayMeta m;return replay_meta_read(path,&m)!=0||m.favorite||m.title[0]||m.marks; }
int replay_prunable(const char *path)
{
    const char *name=strrchr(path,'/');int i;size_t n;
    name=name?name+1:path;n=strlen(name);
    if(n<24||name[8]!='-'||name[15]!='-'||strcmp(name+n-7,".ofprep"))return 0;
    for(i=0;i<15;i++)if(i!=8&&!isdigit((unsigned char)name[i]))return 0;
    return !replay_is_kept(path);
}
int replay_saved_copy(const char *source,const char *directory,char *out,size_t cap)
{
    FILE *in,*f;char temp[1250],buffer[8192];int i,ok;size_t n;
    for(i=0;i<1000;i++){
        if(snprintf(out,cap,"%s/saved-%lu-%d.ofprep",directory,(unsigned long)time(NULL),i)>=(int)cap)return -1;
        f=fopen(out,"rb");if(!f)break;fclose(f);
    }
    if(i==1000)return -1;
    in=fopen(source,"rb");if(!in)return -1;snprintf(temp,sizeof temp,"%s.part",out);f=fopen(temp,"wb");if(!f){fclose(in);return -1;}
    ok=1;while((n=fread(buffer,1,sizeof buffer,in))!=0)if(fwrite(buffer,1,n,f)!=n){ok=0;break;}
    if(ferror(in))ok=0;
    fclose(in);if(fclose(f))ok=0;
    if(!ok||rename(temp,out)){remove(temp);return -1;}
    ReplayMeta meta;if(replay_meta_read(source,&meta)==0&&(meta.favorite||meta.title[0]||meta.marks)&&replay_meta_write(out,&meta)){remove(out);return -1;}return 0;
}
int replay_read_info(const char *path,ReplayInfo *info)
{
    FILE *f=fopen(path,"rb");char line[512];unsigned biome=0,e=0;int summary=0,winner=-1,finished=0,ticks=0;long count=0;
    memset(info,0,sizeof *info);snprintf(info->result,sizeof info->result,"RESULT NOT RECORDED");if(!f)return -1;
    if(!fgets(line,sizeof line,f)||strncmp(line,"OFPREPLAY ",10))goto fail;
    while(fgets(line,sizeof line,f)&&++count<10000){
        unsigned seed,t,ex;int w,fin;
        if(sscanf(line,"seed=%u biome=%u",&seed,&biome)==2){}
        else if(sscanf(line,"summary ticks=%u extras=%u winner=%d finished=%d",&t,&ex,&w,&fin)==4&&t<=REPLAY_MAX_TICKS&&ex<=255&&(w==-1||w==0||w==1||(w>=100&&w<100+MAX_TANKS))&&(fin==0||fin==1)){
            info->ticks=t;info->duration_known=1;e=ex;winner=w;finished=fin;summary=1;
        }else if(!summary&&sscanf(line,"extras=%u",&ex)==1)e=ex;
        else if(!strncmp(line,"map=",4)){
            unsigned length=(unsigned)strtoul(line+4,NULL,10);long start=ftell(f);char mapline[512];
            if(!length||length>1000000)goto fail;
            while(ftell(f)-start<(long)length&&ftell(f)-start<4096&&fgets(mapline,sizeof mapline,f))if(!strncmp(mapline,"name=",5))clean(info->map,sizeof info->map,mapline+5);
            if(fseek(f,start+(long)length,SEEK_SET))goto fail;
        }else if(!strcmp(line,"ticks\n")||!strcmp(line,"ticks\r\n")){ticks=1;break;}
    }
    if(!ticks)goto fail;
    if(!info->map[0])snprintf(info->map,sizeof info->map,"%s BATTLEFIELD",biome<BIOME_COUNT?biome_name((Biome)biome):"UNKNOWN");
    snprintf(info->mode,sizeof info->mode,"%s",replay_mode_name(e));
    if(summary){
        if(!finished)snprintf(info->result,sizeof info->result,"UNFINISHED");
        else if(winner>=100)snprintf(info->result,sizeof info->result,"TANK %d WON",winner-99);
        else snprintf(info->result,sizeof info->result,"%s",winner==0?"CAMP WON":winner==1?"FORTRESS WON":"DRAW");
    }else{
        uint32_t total=0;int ended=0;
        while(fgets(line,sizeof line,f)&&++count<400000){
            unsigned run;if(!strncmp(line,"end",3)){ended=1;break;}
            if(sscanf(line,"%u ",&run)==1){if(run>REPLAY_MAX_TICKS-total)goto fail;total+=run;}
        }
        if(ended){info->ticks=total;info->duration_known=1;}
    }
    info->valid=1;fclose(f);return 0;
fail:fclose(f);return -1;
}

/* Cache only derived information. A missing, stale, foreign or partial cache is
 * ignored. Never trust it for playback / checksum verification. */
typedef struct { uint64_t size,modified,changed,device,inode; uint32_t mn,cn; } ReplayStamp;
static int replay_stamp(const char *path,ReplayStamp *v) {
    struct stat st;memset(v,0,sizeof *v);if(stat(path,&st))return -1;
    v->size=(uint64_t)st.st_size;v->modified=(uint64_t)st.st_mtime;v->changed=(uint64_t)st.st_ctime;
    v->device=(uint64_t)st.st_dev;v->inode=(uint64_t)st.st_ino;
#if defined(__APPLE__)
    v->mn=(uint32_t)st.st_mtimespec.tv_nsec;v->cn=(uint32_t)st.st_ctimespec.tv_nsec;
#elif !defined(_WIN32) && !defined(__amigaos__)
    v->mn=(uint32_t)st.st_mtim.tv_nsec;v->cn=(uint32_t)st.st_ctim.tv_nsec;
#elif defined(_WIN32)
    { WIN32_FILE_ATTRIBUTE_DATA data;
      if(GetFileAttributesExA(path,GetFileExInfoStandard,&data)) {
          v->modified=((uint64_t)data.ftLastWriteTime.dwHighDateTime<<32)|data.ftLastWriteTime.dwLowDateTime;
          v->changed=((uint64_t)data.ftCreationTime.dwHighDateTime<<32)|data.ftCreationTime.dwLowDateTime;
      } }
#elif defined(__amigaos__)
    { BPTR lock=Lock((CONST_STRPTR)path,ACCESS_READ);struct FileInfoBlock *fib=AllocDosObject(DOS_FIB,NULL);
      if(lock&&fib&&Examine(lock,fib))v->mn=(uint32_t)fib->fib_Date.ds_Tick;
      if(fib)FreeDosObject(DOS_FIB,fib);
      if(lock)UnLock(lock); }
#endif
    return 0;
}
int replay_info_cached(const char *path,ReplayInfo *info) {
    struct { char magic[8];ReplayStamp stamp;ReplayInfo info; } c;
    ReplayStamp before,after;char name[1200];FILE *f;int rc;
    if(replay_stamp(path,&before))return replay_read_info(path,info);
    if(snprintf(name,sizeof name,"%s.ofpinfo",path)>=(int)sizeof name)return replay_read_info(path,info);
    f=fopen(name,"rb");
    if(f) {
        int valid=fread(&c,sizeof c,1,f)==1&&!memcmp(c.magic,"OFPINFO2",8)&&!memcmp(&c.stamp,&before,sizeof before)&&
            memchr(c.info.map,0,sizeof c.info.map)&&memchr(c.info.mode,0,sizeof c.info.mode)&&memchr(c.info.result,0,sizeof c.info.result)&&c.info.valid==1;
        fclose(f);if(valid){*info=c.info;return 0;}
    }
    rc=replay_read_info(path,info);
    if(!rc&&info->valid&&!replay_stamp(path,&after)&&!memcmp(&before,&after,sizeof before)) {
        memset(&c,0,sizeof c);memcpy(c.magic,"OFPINFO2",8);c.stamp=before;c.info=*info;
        f=fopen(name,"wb");if(f){fwrite(&c,sizeof c,1,f);fclose(f);}
    }
    return rc;
}
