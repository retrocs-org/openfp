/* SPDX-License-Identifier: MIT */
#ifndef OFP_REPLAY_LIBRARY_H
#define OFP_REPLAY_LIBRARY_H
#include <SDL.h>
#include <time.h>
#include "common/replay_meta.h"
#define REPLAY_LIBRARY_MAX 128
typedef struct {
    char path[1024], label[64], title[49], when[24];
    long size; time_t modified; int favorite, last;
    ReplayInfo info;
} ReplayLibraryEntry;
typedef struct {
    ReplayLibraryEntry entries[REPLAY_LIBRARY_MAX];
    int count, loading, truncated, page, total, maps_count, modes_count;
    char maps[128][64], modes[16][24]; char status[80];
} ReplayLibrary;
int replay_library_start(ReplayLibrary *list,const char *directory,const char *downloads,const char *last);
int replay_library_query(ReplayLibrary *list,const char *directory,const char *downloads,const char *last,
                         const char *search,int favorites,const char *map,const char *mode,int page);
int replay_library_poll(ReplayLibrary *list);
void replay_library_cancel(ReplayLibrary *list);
void replay_library_shutdown(void);
int replay_library_match(const ReplayLibraryEntry *entry,const char *search,int favorites,const char *map,const char *mode);
int replay_fetch_start(const char *listing,const char *host,int port,const char *directory);
int replay_fetch_poll(char *path,size_t cap,char status[128]); /* 1 saved, -1 failed, 0 pending/idle */
int replay_fetch_busy(void);
void replay_fetch_cancel(void);
void replay_fetch_shutdown(void);
#endif
