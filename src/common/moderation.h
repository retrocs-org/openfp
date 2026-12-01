/* SPDX-License-Identifier: MIT */
#ifndef OFP_MODERATION_H
#define OFP_MODERATION_H
#include <stdint.h>
#include "common/net.h"
typedef struct {uint8_t key[16];uint32_t ip;char account[33],name[NET_NAME],kind[5],reason[160];uint64_t expires;} ModerationEntry;
struct Server;struct SrvClientTag;
int moderation_duration(const char *text,uint32_t *seconds); /* 1m..7d, no ambiguous bare numbers */
int server_moderation_active(struct Server *s,const char *kind,const uint8_t key[16],uint32_t ip);
#endif
