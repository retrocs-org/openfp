/* SPDX-License-Identifier: MIT */
#ifndef OFP_REPLAY_META_H
#define OFP_REPLAY_META_H
#include "common/replay.h"
#define REPLAY_MARKS_MAX 16
typedef struct { uint32_t tick; char label[49]; } ReplayMark;
typedef struct { char title[49]; int favorite; unsigned marks; ReplayMark mark[REPLAY_MARKS_MAX]; } ReplayMeta;
int replay_mark_set(ReplayMeta *meta,uint32_t tick,const char *label);
int replay_mark_remove(ReplayMeta *meta,unsigned index);
typedef struct { char map[64], mode[24], result[32]; uint32_t ticks; int valid, duration_known; } ReplayInfo;
int replay_meta_read(const char *path, ReplayMeta *meta); /* missing: defaults; corrupt: -1 */
int replay_meta_write(const char *path, const ReplayMeta *meta);
int replay_is_kept(const char *path);
int replay_prunable(const char *path); /* only auto recordings; named/favorite/corrupt metadata stay */
int replay_saved_copy(const char *source, const char *directory, char *out, size_t cap);
int replay_info_cached(const char *path, ReplayInfo *info); /* disposable .ofpinfo cache; original unchanged */
int replay_read_info(const char *path, ReplayInfo *info);
const char *replay_mode_name(unsigned extras);
#endif
