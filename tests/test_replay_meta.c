/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/replay_meta.h"
#include "common/amiga_tls.h"
static Game g, verified;
static void write_text(const char *path,const char *text){FILE *f=fopen(path,"wb");assert(f);fputs(text,f);assert(!fclose(f));}
int main(void)
{
    const char *path=TEST_DIR "/20261123-120000-test.ofprep";char sidecar[1200],copy[1200];
    Replay r,loaded;ReplayMeta meta={0},read;ReplayInfo info;MatchSetup setup={0};InputBits in[MAX_TANKS]={0};
    setup.seed=11;setup.biome=BIOME_DESERT;setup.players=2;setup.camp_garages=4;
    assert(!match_start(&g,&setup,NULL));replay_begin(&r,&setup,NULL,g.num_tanks);
    for(int t=0;t<100;t++){game_tick(&g,in);replay_tick(&r,in,&g);}assert(!replay_save(&r,path));
    assert(!replay_load(&loaded,path));assert(loaded.ticks==r.ticks&&!memcmp(loaded.inputs,r.inputs,(size_t)r.ticks*r.tanks));
    assert(replay_verify(&loaded,&verified)==-1);assert(!replay_read_info(path,&info));assert(info.ticks==100&&info.duration_known&&!strcmp(info.result,"UNFINISHED"));
    replay_free(&loaded);r.summary_finished=1;r.summary_winner=1;assert(!replay_save(&r,path));assert(!replay_read_info(path,&info)&&!strcmp(info.result,"FORTRESS WON"));
    assert(replay_prunable(path));strcpy(meta.title,"The final round");meta.favorite=1;assert(!replay_meta_write(path,&meta));
    assert(!replay_meta_read(path,&read)&&read.favorite&&!strcmp(read.title,meta.title));assert(!replay_prunable(path));
    meta.favorite=0;assert(!replay_meta_write(path,&meta)&&!replay_prunable(path));meta.title[0]=0;assert(!replay_meta_write(path,&meta)&&replay_prunable(path));
    snprintf(sidecar,sizeof sidecar,"%s.meta",path);write_text(sidecar,"corrupt metadata");assert(replay_is_kept(path)&&!replay_prunable(path));remove(sidecar);
    assert(!replay_saved_copy(path,TEST_DIR,copy,sizeof copy)&&strcmp(path,copy)&&!replay_prunable(copy));
    assert(!replay_load(&loaded,copy)&&loaded.ticks==100);replay_free(&loaded);remove(copy);
    r.summary=0;assert(!replay_save(&r,path));assert(!replay_read_info(path,&info)&&info.ticks==100&&!strcmp(info.result,"RESULT NOT RECORDED"));
    assert(!replay_load(&loaded,path)&&replay_verify(&loaded,&verified)==-1);replay_free(&loaded);
    r.summary=1;r.summary_finished=1;r.summary_winner=100;r.summary_extras=EXTRA_ANNIHILATION;
    assert(!replay_save(&r,path)&&!replay_read_info(path,&info)&&!strcmp(info.mode,"ANNIHILATION")&&!strcmp(info.result,"TANK 1 WON"));
    /* A cache is disposable and must invalidate after source changes or damage. */
    assert(!replay_info_cached(path,&info)&&!strcmp(info.mode,"ANNIHILATION"));
    assert(!replay_info_cached(path,&info)&&!strcmp(info.mode,"ANNIHILATION"));
    r.summary_extras=EXTRA_TDM;assert(!replay_save(&r,path));assert(!replay_info_cached(path,&info)&&!strcmp(info.mode,"TEAM DEATHMATCH"));
    snprintf(sidecar,sizeof sidecar,"%s.ofpinfo",path);write_text(sidecar,"partial cache");
    assert(!replay_info_cached(path,&info)&&!strcmp(info.mode,"TEAM DEATHMATCH"));remove(sidecar);
    ReplayMeta marks={0};assert(!replay_mark_set(&marks,90,"Final push")&&!replay_mark_set(&marks,10,"First contact"));assert(marks.marks==2&&marks.mark[0].tick==10);
    assert(!replay_mark_set(&marks,10,"Opening")&&marks.marks==2);assert(!replay_meta_write(path,&marks)&&!replay_meta_read(path,&read)&&read.marks==2&&!strcmp(read.mark[0].label,"Opening"));assert(replay_is_kept(path));
    assert(!replay_saved_copy(path,TEST_DIR,copy,sizeof copy)&&!replay_meta_read(copy,&read)&&read.marks==2);snprintf(sidecar,sizeof sidecar,"%s.meta",copy);remove(sidecar);remove(copy);
    assert(!replay_mark_remove(&marks,0)&&marks.marks==1&&replay_mark_remove(&marks,9)==-1);
    memset(&marks,0,sizeof marks);for(unsigned i=0;i<REPLAY_MARKS_MAX;i++)assert(!replay_mark_set(&marks,i,"Moment"));assert(marks.marks==REPLAY_MARKS_MAX&&replay_mark_set(&marks,500,"Overflow")==-1);
    snprintf(sidecar,sizeof sidecar,"%s.meta",path);write_text(sidecar,"OFPREPLAYMETA 1\nfavorite=1\nname=Old title\n");assert(!replay_meta_read(path,&read)&&read.favorite&&!read.marks);
    write_text(sidecar,"OFPREPLAYMETA 2\nfavorite=0\nname=\nmarks=99\n");assert(replay_meta_read(path,&read)==-1&&replay_is_kept(path));remove(sidecar);
    /* Every transport failure has a distinct actionable message, without caller secrets. */
    for(int i=AT_STACK;i<=AT_IO;i++){assert(amiga_tls_message(i)&&strlen(amiga_tls_message(i))<96);for(int j=i+1;j<=AT_IO;j++)assert(strcmp(amiga_tls_message(i),amiga_tls_message(j)));}
    replay_free(&r);remove(path);puts("Replay library: compatible inputs/checksums, summary, retained metadata and copied last match passed");return 0;
}
