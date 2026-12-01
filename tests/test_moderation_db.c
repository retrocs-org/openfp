/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sqlite3.h>
#include "server/db.h"

int main(void)
{
    char path[]="/tmp/ofp-moderation-XXXXXX";
    int fd=mkstemp(path);assert(fd>=0);close(fd);
    sqlite3 *legacy;
    assert(sqlite3_open(path,&legacy)==SQLITE_OK);
    assert(sqlite3_exec(legacy,"CREATE TABLE bans(id TEXT,ip TEXT,name TEXT,reason TEXT,at TEXT);"
        "INSERT INTO bans VALUES('01000000000000000000000000000000','127.0.0.1','Legacy','Old ban','2026-01-01');",
        NULL,NULL,NULL)==SQLITE_OK);
    sqlite3_close(legacy);
    assert(!db_open(path));
    uint8_t key[16]={1};assert(db_ban_check(key,0));
    ModerationEntry e={0},found,list[2];
    e.key[0]=2;strcpy(e.kind,"mute");strcpy(e.name,"Player");
    strcpy(e.account,"00112233445566778899aabbccddeeff");strcpy(e.reason,"Chat abuse");
    e.expires=(uint64_t)time(NULL)+300;
    assert(db_moderation_change("mute",&e,"")==1);
    db_close();assert(!db_open(path));
    assert(db_moderation_check("mute",e.key,0));
    assert(db_moderation_find("mute","pLaYeR",&found)==1);
    assert(!strcmp(found.account,e.account)&&!strcmp(found.reason,e.reason)&&found.expires==e.expires);
    assert(db_moderation_change("unmute",&found,"")==1);
    assert(!db_moderation_check("mute",e.key,0));
    e.expires=(uint64_t)time(NULL)-1;
    assert(db_moderation_change("mute",&e,"")==1);
    assert(!db_moderation_check("mute",e.key,0));
    assert(!db_moderation_list("mute",list,2,0));
    strcpy(e.kind,"ban");e.expires=(uint64_t)time(NULL)-1;
    assert(db_moderation_change("ban",&e,"")==1);assert(!db_ban_check(e.key,0));
    e.expires=0;
    for(int i=0;i<80;i++) {
        e.key[0]=(uint8_t)(i+2);snprintf(e.name,sizeof e.name,"Player%03d",i);
        assert(db_moderation_change("ban",&e,"")==1);
    }
    assert(db_moderation_list("ban",list,2,70)==2);
    assert(!strcmp(list[0].name,"Player069"));
    assert(db_moderation_find("ban","Player079",&found)==1);
    assert(!strcmp(found.account,e.account));
    assert(db_moderation_change("unban",&found,"")==1);
    assert(!db_ban_check(e.key,0));
    assert(db_moderation_find("ban","Legacy",&found)==1);
    assert(db_moderation_change("unban",&found,"")==1);assert(!db_ban_check(key,0));
    db_close();unlink(path);
    puts("moderation database: legacy upgrade, restart, expiry, pagination, offline lookup and removal passed");
    return 0;
}
