/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "server/diagnostics.h"
int main(void) {
    char path[]="/tmp/ofp-diagnostics-XXXXXX",text[2048];int fd=mkstemp(path);assert(fd>=0);close(fd);
    ServerDiagnostics d={0};d.now=1000;d.uptime=600;d.public_server=1;d.cloud.queued=3;d.cloud.unfinished=1;d.cloud.oldest=900;d.cloud.contact_at=950;d.database.enabled=1;d.database.errors=2;d.database.last_error=8;d.match_queued=4;d.match_oldest=60;d.match_uploaded=950;d.maintenance=1;
    assert(!diagnostics_write(path,&d));FILE *f=fopen(path,"rb");assert(f);size_t n=fread(text,1,sizeof text-1,f);text[n]=0;fclose(f);
    assert(strstr(text,"\"audit_queued\":3")&&strstr(text,"\"audit_unfinished\":1")&&strstr(text,"\"oldest_event_wait_seconds\":100"));
    assert(strstr(text,"\"match_queued\":4")&&strstr(text,"\"last_match_upload\":950")&&strstr(text,"\"maintenance\":true"));
    const char *private_fields[]={"password","credential","token","email","username","owner_id","player_key","database_path"};
    for(unsigned i=0;i<sizeof private_fields/sizeof private_fields[0];i++)assert(!strstr(text,private_fields[i]));
    struct stat st;assert(!stat(path,&st)&&!(st.st_mode&077));
    diagnostics_summary(&d,text,sizeof text);assert(strstr(text,"audit=3 pending=1")&&strstr(text,"oldest=100s")&&strstr(text,"errors=2(8)"));
    assert(diagnostics_write("/no-such-ofp-directory/diagnostics.json",&d));
    unlink(path);char backup[128];snprintf(backup,sizeof backup,"%s.bak",path);unlink(backup);
    puts("diagnostics: explicit private fields, safe permissions, queue/contact/error values and write failure passed");return 0;
}
