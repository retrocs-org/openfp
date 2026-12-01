/* SPDX-License-Identifier: MIT */
#ifndef OFP_SERVER_OWNERSHIP_H
#define OFP_SERVER_OWNERSHIP_H
#include "common/http.h"
#include <stdint.h>
#define SERVER_CLOUD_ADMINS 32
typedef struct { char id[33],credential[65],owner[33],name[16];int admins;char admin[SERVER_CLOUD_ADMINS][33];uint64_t expires; } ServerOwner;
int server_owner_load(ServerOwner *owner,const char *path,char error[128]);
int server_secure_random(void *out,size_t size);
int server_owner_pending(const char *path);
int server_owner_resume(const char *path,char error[128]);
int server_owner_probe(const ServerOwner *owner,char reply[512]);
int server_owner_pair(const char *path,const char *pin,char error[128]);
int server_owner_expiry_warning(uint64_t expires,uint64_t now);
int server_owner_interactive(const char *path,char error[128]);
int server_owner_fetch(const ServerOwner *owner,const uint8_t sid[16],int bind,ServerOwner *out,char error[128]);
int server_owner_form(const ServerOwner *owner,const uint8_t sid[16],char *body,size_t cap);
int server_owner_form_grow(const ServerOwner *owner,const uint8_t sid[16],char **body,size_t *cap);
#endif
