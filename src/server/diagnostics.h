/* SPDX-License-Identifier: MIT */
#ifndef OFP_DIAGNOSTICS_H
#define OFP_DIAGNOSTICS_H
#include <stddef.h>
#include <stdint.h>
#include "server/cloud_auth.h"
#include "server/db.h"
typedef struct {
    uint64_t now,uptime;int public_server,players,state;
    unsigned match_queued;uint64_t match_oldest,match_uploaded;int maintenance;
    ServerCloudHealth cloud;DatabaseHealth database;
} ServerDiagnostics;
int diagnostics_write(const char *path,const ServerDiagnostics *snapshot);
void diagnostics_summary(const ServerDiagnostics *snapshot,char *out,size_t cap);
#endif
