/* SPDX-License-Identifier: MIT */
#ifndef OFP_SERVER_CLOUD_AUTH_H
#define OFP_SERVER_CLOUD_AUTH_H
#include "common/net.h"
#include "server/ownership.h"
int server_cloud_start(const ServerOwner *owner,const uint8_t server_id[16],const char *owner_file,int (*receipt)(const char *id));
int server_cloud_role(void *ctx,const char *account);
int server_cloud_event(void *ctx,const char *action,const char *actor,const char *target,const char *reason,uint64_t expires,char event_id[33]);
int server_cloud_result(void *ctx,const char *event_id,const char *outcome);
int server_cloud_recover(int (*receipt)(const char *id));
typedef struct {unsigned queued,unfinished;uint64_t oldest,contact_at,expires_at;int connected,last_http;} ServerCloudHealth;
ServerCloudHealth server_cloud_health(void);
int server_cloud_revoked(void);
const char *server_cloud_error(void);
void server_cloud_stop(void);
int server_cloud_verify(void *ctx,const char *ticket,const uint8_t server_id[16],uint64_t nonce,const uint8_t key_id[16],char account[33],char name[NET_NAME]);
#endif
