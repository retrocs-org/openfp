/* SPDX-License-Identifier: MIT */
#ifndef OFP_SERVER_AUDIT_H
#define OFP_SERVER_AUDIT_H
#include <stdint.h>
typedef struct {char id[33],action[12],actor[33],target[33],reason[160],outcome[16];uint64_t occurred,expires;} AuditEvent;
typedef struct {char path[1200];uint64_t next;unsigned count,pending;} AuditQueue;
int audit_open(AuditQueue *q,const char *owner_file,const char *server);
int audit_append(AuditQueue *q,const AuditEvent *event);
int audit_peek(AuditQueue *q,AuditEvent *event,char file[128]); /* 1 record, 0 empty, -1 error */
int audit_finish(AuditQueue *q,const char *id,const char *outcome);
int audit_recover(AuditQueue *q,int (*receipt)(const char *id));
int audit_ack(AuditQueue *q,const char *file);
#endif
