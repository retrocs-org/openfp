/* SPDX-License-Identifier: MIT */
#include "server/outbox.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void){
    char owner[512],path[1200];snprintf(owner,sizeof owner,"%s/owner",TEST_DIR);MatchOutbox a,b;OutboxRecord r;struct stat st;
    assert(!outbox_inspect(&a,owner));assert(stat(a.path,&st));assert(!outbox_open(&a,owner));
    const char *id="11111111111111111111111111111111",*server="22222222222222222222222222222222",*url="https://example.invalid/api/";
    assert(!outbox_add(&a,id,server,url,"action=match_delivery&event_id=1"));assert(a.count==1);
    assert(!outbox_add(&a,id,server,url,"action=match_delivery&event_id=1"));assert(a.count==1);
    assert(outbox_add(&a,id,server,url,"action=match_delivery&event_id=2"));
    assert(outbox_add(&a,"33333333333333333333333333333333",server,url,"action=match_delivery&owner_token=secret"));
    // A restart and arbitrary failed attempts do not consume the report.
    assert(!outbox_open(&b,owner));for(int i=0;i<3;i++){assert(outbox_peek(&b,&r)==1);assert(!strcmp(r.event,id)&&!strcmp(r.server,server));outbox_record_free(&r);}
    snprintf(path,sizeof path,"%s/%s.match",b.path,id);assert(!stat(path,&st)&&(st.st_mode&0777)==0600);
    assert(!chmod(path,0644));assert(outbox_inspect(&a,owner));assert(!chmod(path,0600));
    assert(!outbox_ack(&b,id)&&b.count==0);assert(!outbox_ack(&b,id));
    FILE *f=fopen(path,"w");assert(f);fputs("corrupt\n",f);fclose(f);chmod(path,0600);assert(outbox_inspect(&a,owner));remove(path);
    // Unsafe/symlink queues fail closed; inspecting them never creates state.
    rmdir(b.path);assert(!symlink("missing",b.path));assert(outbox_inspect(&a,owner));unlink(b.path);
    puts("match outbox: durable restart/retry, dedup identity, private permissions and corruption checks passed");return 0;
}
