/* SPDX-License-Identifier: MIT */
#include "server/diagnostics.h"
#include "common/atomic_file.h"
#include "common/build_info.h"
#include <stdio.h>
static uint64_t age(uint64_t now,uint64_t then){return then&&now>then?now-then:0;}
static void quote(FILE *f,const char *text) {
    fputc('"',f);
    for(const unsigned char *p=(const unsigned char *)text;*p;p++){
        if(*p=='"'||*p=='\\'){fputc('\\',f);fputc(*p,f);}
        else if(*p<32)fprintf(f,"\\u%04x",*p);else fputc(*p,f);
    }
    fputc('"',f);
}
int diagnostics_write(const char *path,const ServerDiagnostics *d) {
    AtomicFile file;FILE *f=atomic_file_open(&file,path);if(!f)return -1;
    fputs("{\n  \"format\":\"openfp-server-diagnostics-v1\",\n  \"version\":",f);quote(f,OFP_VERSION);
    fputs(",\n  \"revision\":",f);quote(f,OFP_SOURCE_REVISION);
    fprintf(f,",\n  \"match_queued\":%u,\n  \"match_oldest_wait_seconds\":%llu,\n  \"last_match_upload\":%llu,\n  \"maintenance\":%s",d->match_queued,(unsigned long long)d->match_oldest,(unsigned long long)d->match_uploaded,d->maintenance?"true":"false");
    fprintf(f,",\n  \"generated\":%llu,\n  \"uptime_seconds\":%llu,\n  \"public\":%s,\n  \"players\":%d,\n  \"state\":%d,\n  \"audit_queued\":%u,\n  \"audit_unfinished\":%u,\n  \"oldest_event_wait_seconds\":%llu,\n  \"cloud_permissions_fresh\":%s,\n  \"last_cloud_contact\":%llu,\n  \"last_upload_http_status\":%d,\n  \"database_enabled\":%s,\n  \"database_errors\":%u,\n  \"database_last_error_code\":%d,\n  \"database_last_write_activity\":%llu\n}\n",
        (unsigned long long)d->now,(unsigned long long)d->uptime,d->public_server?"true":"false",d->players,d->state,
        d->cloud.queued,d->cloud.unfinished,(unsigned long long)age(d->now,d->cloud.oldest),d->cloud.connected?"true":"false",
        (unsigned long long)d->cloud.contact_at,d->cloud.last_http,d->database.enabled?"true":"false",d->database.errors,d->database.last_error,(unsigned long long)d->database.last_write);
    return atomic_file_commit(&file);
}
void diagnostics_summary(const ServerDiagnostics *d,char *out,size_t cap) {
    snprintf(out,cap,"v%s audit=%u pending=%u oldest=%llus cloud=%s age=%llus db=%s errors=%u(%d)",OFP_VERSION,
        d->cloud.queued,d->cloud.unfinished,(unsigned long long)age(d->now,d->cloud.oldest),
        !d->public_server?"private":d->cloud.connected?"ok":"stale",(unsigned long long)age(d->now,d->cloud.contact_at),
        d->database.enabled?"on":"off",d->database.errors,d->database.last_error);
}
