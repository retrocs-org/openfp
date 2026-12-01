/* SPDX-License-Identifier: MIT */
#ifndef OFP_MAP_ORIGIN_H
#define OFP_MAP_ORIGIN_H
#include <stdio.h>
#include <string.h>
#ifndef __amigaos__
#include "common/atomic_file.h"
#endif
typedef struct {int series,id,revision;char service[256];} MapOrigin;
static inline int map_origin_read(const char *path,MapOrigin *o){
    char file[1200];memset(o,0,sizeof *o);snprintf(file,sizeof file,"%s.origin",path);FILE *f=fopen(file,"rb");if(!f)return 0;
    int ok=fscanf(f,"OFPORIGIN 1\n%d %d %d\n%255[^\n]",&o->series,&o->id,&o->revision,o->service)==4;fclose(f);
    return ok&&o->series>0&&o->id>0&&o->revision>0;
}
static inline int map_origin_write(const char *path,const MapOrigin *o){
    char file[1200];snprintf(file,sizeof file,"%s.origin",path);
#ifndef __amigaos__
    AtomicFile out;FILE *f=atomic_file_open(&out,file);if(!f)return -1;
    if(fprintf(f,"OFPORIGIN 1\n%d %d %d\n%s\n",o->series,o->id,o->revision,o->service)<0){atomic_file_abort(&out);return -1;}
    return atomic_file_commit(&out);
#else
    char tmp[1208],backup[1208];snprintf(tmp,sizeof tmp,"%s.part",file);snprintf(backup,sizeof backup,"%s.bak",file);FILE *f=fopen(tmp,"wb");if(!f)return -1;
    int ok=fprintf(f,"OFPORIGIN 1\n%d %d %d\n%s\n",o->series,o->id,o->revision,o->service)>0;if(fclose(f))ok=0;
    if(!ok){remove(tmp);return -1;}
    if(rename(tmp,file)){remove(backup);if(rename(file,backup)||rename(tmp,file)){rename(backup,file);remove(tmp);return -1;}}
    return 0;
#endif
}
#endif
