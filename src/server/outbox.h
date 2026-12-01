/* SPDX-License-Identifier: MIT */
#ifndef OFP_SERVER_OUTBOX_H
#define OFP_SERVER_OUTBOX_H
#include <stddef.h>
#include <stdint.h>
#define OUTBOX_RECORD_MAX (12u*1024u*1024u)
#define OUTBOX_BYTES_MAX (128u*1024u*1024u)
#define OUTBOX_COUNT_MAX 128u
typedef struct {char path[1100];unsigned count;size_t bytes;uint64_t oldest;int failed;} MatchOutbox;
typedef struct {char event[33],server[33],url[256];char *body;} OutboxRecord;
int outbox_target(const MatchOutbox *box,const char *server,const char *url);
int outbox_open(MatchOutbox *box,const char *owner_file);
int outbox_inspect(MatchOutbox *box,const char *owner_file); /* never creates files */
int outbox_add(MatchOutbox *box,const char *event,const char *server,const char *url,const char *body);
int outbox_peek(MatchOutbox *box,OutboxRecord *record); /* 1 entry, 0 empty, -1 error */
int outbox_ack(MatchOutbox *box,const char *event);
void outbox_record_free(OutboxRecord *record);
#endif
