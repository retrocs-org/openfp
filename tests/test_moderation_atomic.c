/* SPDX-License-Identifier: MIT */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <sqlite3.h>
#include "server/audit.h"
#include "server/db.h"
static const char *applied="11111111111111111111111111111111",*interrupted="22222222222222222222222222222222";
static AuditEvent event(const char *id) {
    AuditEvent e={0};strcpy(e.id,id);strcpy(e.action,"ban");strcpy(e.outcome,"pending");e.occurred=1;return e;
}
int main(int argc,char **argv) {
    if(argc==3&&!strcmp(argv[1],"child")) {
        char owner[512],database[512];snprintf(owner,sizeof owner,"%s/owner",argv[2]);snprintf(database,sizeof database,"%s/database",argv[2]);
        AuditQueue q;if(audit_open(&q,owner,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")||db_open(database))_exit(2);
        AuditEvent e=event(applied);if(audit_append(&q,&e))_exit(3);
        ModerationEntry restriction={0};strcpy(restriction.kind,"ban");strcpy(restriction.name,"Pilot");restriction.key[0]=7;
        if(db_moderation_change("ban",&restriction,applied)!=1)_exit(4);
        e=event(interrupted);if(audit_append(&q,&e))_exit(5);
        _exit(0); /* after commit, before journal completion; another intent never ran */
    }
    char dir[]="/tmp/ofp-atomic-moderation-XXXXXX",owner[512],database[512],file[128];assert(mkdtemp(dir));
    snprintf(owner,sizeof owner,"%s/owner",dir);snprintf(database,sizeof database,"%s/database",dir);
    assert(!db_open(database));db_close();
    // Start a fresh process: Apple's system SQLite must not inherit initialized
    // library state across fork. The abrupt exit still exercises real WAL recovery.
    pid_t child=fork();assert(child>=0);
    if(!child){execl(argv[0],argv[0],"child",dir,(char *)NULL);_exit(9);}
    int status;assert(waitpid(child,&status,0)==child&&WIFEXITED(status)&&!WEXITSTATUS(status));
    AuditQueue q;assert(!db_open(database));assert(!audit_open(&q,owner,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")&&q.pending==2);
    assert(!audit_recover(&q,db_moderation_receipt)&&!q.pending);
    uint8_t persisted_key[16]={7};assert(db_ban_check(persisted_key,0));
    AuditEvent e;assert(audit_peek(&q,&e,file)==1&&!strcmp(e.id,applied)&&!strcmp(e.outcome,"completed"));assert(!audit_ack(&q,file));
    assert(audit_peek(&q,&e,file)==1&&!strcmp(e.id,interrupted)&&!strcmp(e.outcome,"interrupted"));assert(!audit_ack(&q,file));
    // A receipt failure rolls back the restriction itself; it cannot produce
    // a completed outcome on recovery.
    sqlite3 *raw;assert(sqlite3_open(database,&raw)==SQLITE_OK);
    assert(sqlite3_exec(raw,"CREATE TRIGGER fail_receipt BEFORE INSERT ON moderation_receipts BEGIN SELECT RAISE(ABORT,'fixture failure'); END",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(raw);
    ModerationEntry restriction={0};strcpy(restriction.kind,"mute");strcpy(restriction.name,"Pilot");restriction.key[0]=8;
    assert(db_moderation_change("mute",&restriction,"33333333333333333333333333333333")==-1);
    assert(!db_moderation_check("mute",restriction.key,0)&&!db_moderation_receipt("33333333333333333333333333333333"));
    assert(db_health().errors>0&&db_health().last_error);
    db_close();assert(!db_health().enabled);assert(!rmdir(q.path));char path[600];snprintf(path,sizeof path,"%s.events",owner);assert(!rmdir(path));unlink(database);snprintf(path,sizeof path,"%s-wal",database);unlink(path);snprintf(path,sizeof path,"%s-shm",database);unlink(path);assert(!rmdir(dir));
    puts("moderation atomicity: crash after commit, unapplied intent, receipt rollback and database diagnostics passed");return 0;
}
