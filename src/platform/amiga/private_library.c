/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "common/sha256.h"
#include "platform/amiga/public_servers.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef OFP_AMIGA_LIBRARY_TEST
static void *FindTask(void *unused) {
    (void)unused;
    return (void *)1;
}
#else
#include <proto/exec.h>
#endif
extern int amiga_cloud_request(const char *body, char *out, size_t cap);
/* Private library jobs snapshot saved bytes before launching the HTTPS worker. */
typedef struct {
    char session[65], id[33], cancel[56], result[56];
    int action, revision;
    unsigned size;
} PrivateRequest;
typedef struct {
    int status;
    unsigned size;
} PrivateReply;
static int private_write(const char *path, const char *text) {
    char temp[192], backup[192];
    FILE *f;
    int ok, had = 0;
    if (snprintf(temp, sizeof temp, "%s.tmp", path) >= (int)sizeof temp ||
        snprintf(backup, sizeof backup, "%s.bak", path) >= (int)sizeof backup)
        return -1;
    f = fopen(temp, "wb");
    if (!f)
        return -1;
    ok = fputs(text, f) != EOF;
    if (fclose(f))
        ok = 0;
    if (!ok) {
        remove(temp);
        return -1;
    }
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
        remove(backup);
        if (rename(path, backup)) {
            remove(temp);
            return -1;
        }
        had = 1;
    }
    if (rename(temp, path)) {
        if (had)
            rename(backup, path);
        remove(temp);
        return -1;
    }
    return 0;
}
static int private_track(const char *path, const char *owner, const char *id, int revision) {
    char name[176], text[112];
    if (snprintf(name, sizeof name, "%s.private", path) >= (int)sizeof name)
        return -1;
    snprintf(text, sizeof text, "OFPRIVATE 1\n%s %s %d\n", owner, id, revision);
    return private_write(name, text);
}
int amiga_library_worker(const char *path) {
    PrivateRequest r;
    PrivateReply out = {-1, 0};
    char expected[64], *map = NULL, *body = NULL, *reply = NULL;
    FILE *f;
    int ok = 0;
    if (strncmp(path, "T:ofp-lib-", 10))
        return 20;
    memset(&r, 0, sizeof r);
    f = fopen(path, "rb");
    if (!f)
        return 20;
    if (fread(&r, sizeof r, 1, f) != 1 || r.session[64] || strlen(r.session) != 64 || r.id[32] ||
        r.cancel[55] || r.result[55] || r.action < 0 || r.action > 3 || r.size > 200000)
        goto done;
    snprintf(expected, sizeof expected, "%s.cancel", path);
    if (strcmp(expected, r.cancel))
        goto done;
    snprintf(expected, sizeof expected, "%s.result", path);
    if (strcmp(expected, r.result))
        goto done;
    map = calloc(1, r.size + 1);
    body = malloc(601024);
    reply = calloc(1, 210001);
    if (!map || !body || !reply)
        goto done;
    if (r.size && fread(map, 1, r.size, f) != r.size)
        goto done;
    fclose(f);
    f = NULL;
    remove(path);
    static const char *actions[] = {"library", "library_save", "library_get", "library_delete"};
    int used = snprintf(body, 601024, "action=%s&session=%s&id=%s&expected=%d", actions[r.action], r.session,
                        r.id, r.revision);
    if (r.action == AMIGA_LIBRARY_SAVE) {
        strcpy(body + used, "&map=");
        used += 5;
        const char hex[] = "0123456789ABCDEF";
        for (unsigned i = 0; i < r.size; i++) {
            unsigned char c = map[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
                body[used++] = c;
            else {
                body[used++] = '%';
                body[used++] = hex[c >> 4];
                body[used++] = hex[c & 15];
            }
        }
        body[used] = 0;
    }
    out.status = amiga_cloud_request(body, reply, 210001);
    out.size = (unsigned)strlen(reply);
    f = fopen(r.cancel, "rb");
    if (f) {
        fclose(f);
        f = NULL;
        remove(r.cancel);
        ok = 1;
        goto done;
    }
    f = fopen(r.result, "wb");
    ok = f && fwrite(&out, sizeof out, 1, f) == 1 && fwrite(reply, 1, out.size, f) == out.size;
    if (f && fclose(f))
        ok = 0;
    f = NULL;
    f = fopen(r.cancel, "rb");
    if (f) {
        fclose(f);
        f = NULL;
        remove(r.cancel);
        remove(r.result);
        ok = 1;
    }
done:
    if (f)
        fclose(f);
    remove(path);
    if (body) {
        memset(body, 0, 601024);
        free(body);
    }
    free(map);
    free(reply);
    memset(&r, 0, sizeof r);
    return ok ? 0 : 20;
}
int amiga_library_start(AmigaLibrary *job, const AmigaProfile *profile, int action, const char *path,
                        const char *id, int revision) {
    static unsigned serial;
    PrivateRequest r;
    char args[80], origin[176], old_owner[33], old_id[33], magic[40], seed[256];
    uint8_t digest[32];
    FILE *f;
    char *text = NULL;
    int ok;
    if (job->job.job.pending) {
        strcpy(job->message, "WAIT FOR THE CURRENT REQUEST");
        return -1;
    }
    if (strlen(profile->session) != 64 || action < 0 || action > 3) {
        strcpy(job->message, "SIGN IN TO A CLOUD PROFILE FIRST");
        return -1;
    }
    memset(&r, 0, sizeof r);
    strcpy(r.session, profile->session);
    strcpy(job->session, profile->session);
    sha256(profile->key, 32, digest);
    cloud_hex(digest, 16, job->owner);
    job->action = r.action = action;
    job->restored[0] = 0;
    if (action == AMIGA_LIBRARY_SAVE) {
        if (!path || strlen(path) > 159)
            goto fail;
        strcpy(job->path, path);
        text = calloc(1, 200001);
        f = fopen(path, "rb");
        if (!text || !f) {
            if (f)
                fclose(f);
            goto fail;
        }
        r.size = fread(text, 1, 200000, f);
        ok = !ferror(f) && fgetc(f) == EOF;
        fclose(f);
        if (!ok || !r.size || strncmp(text, "OFPMAP 1\n", 9))
            goto fail;
        snprintf(origin, sizeof origin, "%s.private", path);
        f = fopen(origin, "rb");
        if (f) {
            if (fgets(magic, sizeof magic, f) && !strcmp(magic, "OFPRIVATE 1\n") &&
                fscanf(f, "%32s %32s %d", old_owner, old_id, &revision) == 3 &&
                !strcmp(old_owner, job->owner) && strlen(old_id) == 32 &&
                strspn(old_id, "0123456789abcdef") == 32 && revision >= 0) {
                strcpy(r.id, old_id);
                r.revision = revision;
            }
            fclose(f);
        }
        if (!r.id[0]) {
            snprintf(seed, sizeof seed, "%s:%lu:%lu:%u", job->owner, (unsigned long)FindTask(NULL),
                     (unsigned long)net_ms(), ++serial);
            sha256(seed, strlen(seed), digest);
            cloud_hex(digest, 16, r.id);
            if (private_track(path, job->owner, r.id, 0))
                goto fail;
        }
    } else if (action != AMIGA_LIBRARY_LIST) {
        if (!id || strlen(id) != 32 || strspn(id, "0123456789abcdef") != 32 || revision < 1)
            goto fail;
        strcpy(r.id, id);
        r.revision = revision;
    }
    strcpy(job->id, r.id);
    job->revision = r.revision;
    snprintf(job->job.input, sizeof job->job.input, "T:ofp-lib-%lx-%x.in", (unsigned long)FindTask(NULL),
             ++serial);
    snprintf(job->job.cancel, sizeof job->job.cancel, "%s.cancel", job->job.input);
    snprintf(job->job.result, sizeof job->job.result, "%s.result", job->job.input);
    strcpy(r.cancel, job->job.cancel);
    strcpy(r.result, job->job.result);
    job->job.cancelled = 0;
    remove(r.cancel);
    remove(r.result);
    f = fopen(job->job.input, "wb");
    if (!f)
        goto fail;
    ok = fwrite(&r, sizeof r, 1, f) == 1 && (!r.size || fwrite(text, 1, r.size, f) == r.size);
    if (fclose(f))
        ok = 0;
    free(text);
    text = NULL;
    memset(&r, 0, sizeof r);
    if (!ok) {
        remove(job->job.input);
        goto fail;
    }
    snprintf(args, sizeof args, "--private-library %s", job->job.input);
    if (amiga_job_start(&job->job.job, args)) {
        remove(job->job.input);
        goto fail;
    }
    strcpy(job->message,
           action == AMIGA_LIBRARY_SAVE ? "BACKING UP PRIVATELY..." : "CONNECTING TO PRIVATE LIBRARY...");
    return 0;
fail:
    free(text);
    memset(&r, 0, sizeof r);
    strcpy(job->message, "REQUEST FAILED; LOCAL MAP IS SAFE");
    return -1;
}
int amiga_library_poll(AmigaLibrary *job, const AmigaProfile *profile) {
    int ready = amiga_job_ready(&job->job.job), ok = 0;
    PrivateReply r;
    char *reply = NULL, value[96], field[48];
    FILE *f = NULL;
    if (!ready)
        return 0;
    memset(&r, 0, sizeof r);
    if (ready == 1 && !job->job.cancelled && !strcmp(job->session, profile->session) &&
        (f = fopen(job->job.result, "rb")) != NULL && fread(&r, sizeof r, 1, f) == 1 && r.size <= 200000) {
        reply = calloc(1, r.size + 1);
        ok = reply && fread(reply, 1, r.size, f) == r.size;
    }
    if (f)
        fclose(f);
    if (!ok)
        strcpy(job->message, "CANCELLED OR UNCONFIRMED; RETRY");
    else if (r.status != 200) {
        if (!cloud_field(reply, "error", job->message, sizeof job->message))
            strcpy(job->message, "LIBRARY OFFLINE; LOCAL MAP IS SAFE");
    } else if (job->action == AMIGA_LIBRARY_LIST || job->action == AMIGA_LIBRARY_DELETE) {
        job->count = 0;
        if (cloud_field(reply, "draft_count", value, sizeof value)) {
            int count = atoi(value);
            if (count > 20)
                count = 20;
            for (int i = 0; i < count; i++) {
                AmigaPrivateDraft *d = &job->draft[job->count];
                memset(d, 0, sizeof *d);
                snprintf(field, sizeof field, "draft_%d_id", i);
                if (!cloud_field(reply, field, d->id, sizeof d->id) || strlen(d->id) != 32 ||
                    strspn(d->id, "0123456789abcdef") != 32)
                    continue;
                snprintf(field, sizeof field, "draft_%d_name", i);
                cloud_field(reply, field, d->name, sizeof d->name);
                snprintf(field, sizeof field, "draft_%d_revision", i);
                if (!cloud_field(reply, field, value, sizeof value) || (d->revision = atoi(value)) < 1)
                    continue;
                job->count++;
            }
        }
        strcpy(job->message, job->count ? "FIRE: RESTORE A SEPARATE LOCAL COPY" : "NO PRIVATE BACKUPS YET");
    } else if (job->action == AMIGA_LIBRARY_SAVE) {
        if (!cloud_field(reply, "id", value, sizeof value) || strcmp(value, job->id) ||
            !cloud_field(reply, "revision", value, sizeof value) || atoi(value) < 1 ||
            private_track(job->path, job->owner, job->id, atoi(value)))
            strcpy(job->message, "BACKUP UNCONFIRMED; CHECK LIBRARY");
        else
            strcpy(job->message, "PRIVATE BACKUP SAVED");
    } else {
        if (strncmp(reply, "OFPMAP 1\n", 9) || !strstr(reply, "\ntiles\n"))
            strcpy(job->message, "INVALID CLOUD COPY; LOCAL MAP KEPT");
        else {
            int restored = 0;
            for (int i = 0; i < 1000; i++) {
                snprintf(job->restored, sizeof job->restored, "PROGDIR:maps/private-%.32s-r%d-%d.ofpmap",
                         job->id, job->revision, i);
                int fd = open(job->restored, O_WRONLY | O_CREAT | O_EXCL, 0600);
                if (fd < 0) {
                    if (errno == EEXIST)
                        continue;
                    break;
                }
                f = fdopen(fd, "wb");
                if (!f) {
                    close(fd);
                    remove(job->restored);
                    break;
                }
                int written = fputs(reply, f) != EOF;
                if (fclose(f))
                    written = 0;
                if (!written) {
                    remove(job->restored);
                    break;
                }
                restored = 1;
                private_track(job->restored, job->owner, job->id, job->revision);
                break;
            }
            if (!restored)
                job->restored[0] = 0;
            strcpy(job->message,
                   restored ? "COPY SAVED; OPEN FROM FILE MENU" : "RESTORE FAILED; LOCAL MAP IS SAFE");
        }
    }
    free(reply);
    remove(job->job.input);
    remove(job->job.cancel);
    remove(job->job.result);
    amiga_job_cleanup(&job->job.job);
    memset(job->session, 0, sizeof job->session);
    return 1;
}
