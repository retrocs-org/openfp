/* SPDX-License-Identifier: MIT */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "server/audit.h"
int main(void){
    char directory[]="/tmp/ofp-audit-test-XXXXXX",owner[1200],file[128];assert(mkdtemp(directory));snprintf(owner,sizeof owner,"%s/owner.ini",directory);
    const char *server="11111111111111111111111111111111";AuditQueue q;AuditEvent a,b;memset(&a,0,sizeof a);
    strcpy(a.outcome,"completed");strcpy(a.id,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");strcpy(a.action,"ban");strcpy(a.actor,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");strcpy(a.target,"cccccccccccccccccccccccccccccccc");strcpy(a.reason,"Reason with newline\nand & symbols");a.occurred=1;a.expires=601;
    pid_t child=fork();assert(child>=0);if(!child){if(audit_open(&q,owner,server)||audit_append(&q,&a))_exit(2);_exit(0);}int status;assert(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert(!audit_open(&q,owner,server)&&q.count==1);assert(audit_peek(&q,&b,file)==1&&!memcmp(&a,&b,sizeof a));
    strcpy(a.id,"dddddddddddddddddddddddddddddddd");strcpy(a.action,"unban");a.expires=0;assert(!audit_append(&q,&a));
    AuditQueue restart;assert(!audit_open(&restart,owner,server)&&restart.count==2);assert(audit_peek(&restart,&b,file)==1&&!strcmp(b.action,"ban"));assert(!audit_ack(&restart,file));
    assert(audit_peek(&restart,&b,file)==1&&!strcmp(b.action,"unban"));assert(!audit_ack(&restart,file));assert(audit_peek(&restart,&b,file)==0);
    assert(!audit_append(&restart,&a));char path[1400];assert(audit_peek(&restart,&b,file)==1);snprintf(path,sizeof path,"%s/%s",restart.path,file);assert(!chmod(path,0644));assert(audit_open(&q,owner,server));assert(!chmod(path,0600));assert(!audit_open(&q,owner,server));assert(!audit_ack(&q,file));
    assert(!audit_append(&q,&a));assert(audit_peek(&q,&b,file)==1);snprintf(path,sizeof path,"%s/%s",q.path,file);
    FILE *broken=fopen(path,"r+b");assert(broken);assert(fputc('X',broken)!=EOF);assert(!fclose(broken));
    assert(audit_open(&restart,owner,server));assert(!access(path,F_OK));assert(!unlink(path));assert(!audit_open(&q,owner,server)&&q.count==0);
    assert(!rmdir(q.path));char root[1200];snprintf(root,sizeof root,"%s.events",owner);assert(!rmdir(root));assert(!rmdir(directory));
    puts("audit: abrupt exit recovery, private records, FIFO retries, exact payload and acknowledged cleanup passed");return 0;
}
