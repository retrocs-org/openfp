/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "platform/amiga/public_servers.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static char args[160], sent[601024];
static int status = 200;
static const char *map = "OFPMAP 1\nname=Amiga private fixture\ntiles\n....\nend\n";
int amiga_job_start(AmigaPublicList *job, const char *command) {
    snprintf(args, sizeof args, "%s", command);
    job->pending = 1;
    return 0;
}
int amiga_job_ready(AmigaPublicList *job) { return job->pending ? 1 : 0; }
void amiga_job_cleanup(AmigaPublicList *job) { job->pending = 0; }
void amiga_account_cancel(AmigaAccountJob *job) {
    FILE *f = fopen(job->cancel, "wb");
    assert(f);
    fclose(f);
    job->cancelled = 1;
}
int amiga_cloud_request(const char *body, char *out, size_t cap) {
    snprintf(sent, sizeof sent, "%s", body);
    if (status != 200) {
        snprintf(out, cap, "error=Fixture conflict\n");
        return status;
    }
    if (strstr(body, "action=library_save")) {
        const char *id = strstr(body, "&id=");
        assert(id);
        snprintf(out, cap, "id=%.32s\nrevision=2\n", id + 4);
    } else if (strstr(body, "action=library_get"))
        snprintf(out, cap, "%s", map);
    else
        snprintf(out, cap,
                 "draft_count=1\ndraft_0_id=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\ndraft_0_name=Fixture\ndraft_0_"
                 "revision=2\n");
    return status;
}
static void work(AmigaLibrary *job) {
    assert(strstr(args, "--private-library "));
    assert(amiga_library_worker(job->job.input) == 0);
}
static void write_map(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) != EOF);
    assert(!fclose(f));
}
int main(void) {
    AmigaProfile p = {0}, other = {0};
    AmigaLibrary job = {0};
    memset(p.session, 'a', 64);
    p.key[0] = 1;
    other = p;
    other.session[0] = 'b';
    mkdir("PROGDIR:maps", 0700);
    write_map("map.ofpmap", map);
    assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_SAVE, "map.ofpmap", NULL, 0));
    write_map("map.ofpmap", "later local contents");
    work(&job);
    assert(strstr(sent, "Amiga%20private%20fixture"));
    assert(amiga_library_poll(&job, &p));
    assert(strstr(job.message, "BACKUP SAVED"));
    assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_LIST, NULL, NULL, 0));
    work(&job);
    assert(amiga_library_poll(&job, &p));
    assert(job.count == 1 && job.draft[0].revision == 2);
    const char *id = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_GET, NULL, id, 2));
    work(&job);
    assert(amiga_library_poll(&job, &other));
    assert(!job.restored[0]);
    for (int i = 0; i < 2; i++) {
        assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_GET, NULL, id, 2));
        work(&job);
        assert(amiga_library_poll(&job, &p));
        assert(job.restored[0]);
        char expected[160];
        snprintf(expected, sizeof expected, "PROGDIR:maps/private-%s-r2-%d.ofpmap", id, i);
        assert(!strcmp(expected, job.restored));
    }
    assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_GET, NULL, id, 2));
    amiga_account_cancel(&job.job);
    work(&job);
    assert(amiga_library_poll(&job, &p));
    assert(!job.restored[0]);
    status = 409;
    assert(!amiga_library_start(&job, &p, AMIGA_LIBRARY_LIST, NULL, NULL, 0));
    work(&job);
    assert(amiga_library_poll(&job, &p));
    assert(strstr(job.message, "conflict"));
    for (int i = 0; i < 2; i++) {
        char name[200];
        snprintf(name, sizeof name, "PROGDIR:maps/private-%s-r2-%d.ofpmap.private", id, i);
        remove(name);
        snprintf(name, sizeof name, "PROGDIR:maps/private-%s-r2-%d.ofpmap", id, i);
        remove(name);
    }
    remove("map.ofpmap");
    remove("map.ofpmap.private");
    remove("map.ofpmap.private.bak");
    rmdir("PROGDIR:maps");
    puts("Amiga private library: snapshots, copy-only restores, cancellation, account binding and conflicts "
         "passed");
    return 0;
}
