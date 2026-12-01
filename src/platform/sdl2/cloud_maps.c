/* SPDX-License-Identifier: MIT */
#include "platform/sdl2/cloud_maps.h"
#include "common/atomic_file.h"
#include "common/cloud.h"
#include "common/http.h"
#include "common/sha256.h"
#include "platform/sdl2/input.h"
#include "platform/sdl2/maps.h"
#include "platform/sdl2/ui.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    char id[33], name[65];
    int revision;
} Draft;
typedef struct {
    int id, value;
} Delta;
typedef struct {
    SDL_Thread *thread;
    SDL_atomic_t done, cancel;
    int action, id, value, revision, status;
    char draft[33], path[1100], owner[33], *body, *reply;
} Job;
static struct {
    uint8_t key[32];
    int bound, open, sel, n, confirm, ready, restore;
    Draft draft[20];
    Delta pending[64];
    int npending, favs[64], nfavs;
    char owner[33], service[257], cache[1200], message[96], restored[1200];
    Uint32 retry, due;
    Job *job;
    char *backup_text;
    char backup_path[1100], backup_id[33];
    int backup_queued, backup_new, backup_error, sticky;
} lib;
static void start_backup(const char *path, const char *snapshot, int new_copy);
static void backup_clear(void) {
    free(lib.backup_text);
    lib.backup_text = NULL;
    lib.backup_queued = lib.backup_new = lib.backup_error = 0;
    lib.backup_path[0] = lib.backup_id[0] = 0;
}

static int cancelled(void *p) { return SDL_AtomicGet(&((Job *)p)->cancel); }
static int worker(void *p) {
    Job *j = p;
    j->status = http_request_cancel(CLOUD_API, j->body, j->reply, 210001, 15000, cancelled, j);
    SDL_AtomicSet(&j->done, 1);
    return 0;
}
static void release(void) {
    Job *j = lib.job;
    if (!j)
        return;
    SDL_WaitThread(j->thread, NULL);
    if (j->body)
        memset(j->body, 0, strlen(j->body));
    free(j->body);
    free(j->reply);
    memset(j, 0, sizeof *j);
    free(j);
    lib.job = NULL;
}
static void set(int id, int value) {
    int i;
    for (i = 0; i < lib.nfavs && lib.favs[i] != id; i++) {
    }
    if (value && i == lib.nfavs && lib.nfavs < 64)
        lib.favs[lib.nfavs++] = id;
    else if (!value && i < lib.nfavs) {
        memmove(lib.favs + i, lib.favs + i + 1, (size_t)(--lib.nfavs - i) * sizeof(int));
    }
}
static void cache_save(void) {
    AtomicFile f;
    FILE *o = atomic_file_open(&f, lib.cache);
    if (!o) {
        snprintf(lib.message, sizeof lib.message, "LOCAL LIBRARY CACHE COULD NOT BE SAVED");
        return;
    }
    fprintf(o, "OFPLIBRARY 1\n");
    for (int i = 0; i < lib.nfavs; i++)
        fprintf(o, "f %d\n", lib.favs[i]);
    for (int i = 0; i < lib.npending; i++)
        fprintf(o, "p %d %d\n", lib.pending[i].id, lib.pending[i].value);
    if (atomic_file_commit(&f))
        snprintf(lib.message, sizeof lib.message, "LOCAL LIBRARY CACHE COULD NOT BE SAVED");
}
static void cache_load(void) {
    char line[80];
    FILE *f = fopen(lib.cache, "rb");
    if (!f)
        return;
    if (!fgets(line, sizeof line, f) || strcmp(line, "OFPLIBRARY 1\n")) {
        fclose(f);
        return;
    }
    int id, v;
    for (int n = 0; n < 128 && fgets(line, sizeof line, f); n++) {
        if (sscanf(line, "f %d", &id) == 1 && id > 0)
            set(id, 1);
        else if (sscanf(line, "p %d %d", &id, &v) == 2 && id > 0 && (v == 0 || v == 1) && lib.npending < 64)
            lib.pending[lib.npending++] = (Delta){id, v};
    }
    fclose(f);
}
static Job *prepare(int action) {
    char session[65];
    if (lib.job || !lib.bound || !cloud_copy_session(lib.key, session)) {
        snprintf(lib.message, sizeof lib.message, "SIGN IN TO A CLOUD PROFILE FIRST");
        return NULL;
    }
    Job *j = calloc(1, sizeof *j);
    if (!j) {
        memset(session, 0, sizeof session);
        return NULL;
    }
    j->reply = calloc(1, 210001);
    j->action = action;
    snprintf(j->owner, sizeof j->owner, "%s", lib.owner);
    size_t cap = 0;
    const char *actions[] = {"library", "library_favorite", "library_save", "library_get", "library_delete"};
    int failed = !j->reply || http_form_grow(&j->body, &cap, "action", actions[action]) ||
                 http_form_grow(&j->body, &cap, "session", session) ||
                 http_form_grow(&j->body, &cap, "service", lib.service);
    memset(session, 0, sizeof session);
    if (failed) {
        free(j->body);
        free(j->reply);
        free(j);
        return NULL;
    }
    return j;
}
static int start(Job *j) {
    if (!j)
        return 0;
    j->thread = SDL_CreateThread(worker, "cloud-maps", j);
    if (!j->thread) {
        memset(j->body, 0, strlen(j->body));
        free(j->body);
        free(j->reply);
        free(j);
        return 0;
    }
    lib.job = j;
    return 1;
}
static int field(Job *j, const char *key, const char *value) {
    size_t cap = strlen(j->body) + 1;
    return http_form_grow(&j->body, &cap, key, value);
}
static void sync_gallery(Gallery *g) {
    if (!g)
        return;
    g->nfavs = lib.nfavs;
    memcpy(g->favs, lib.favs, sizeof lib.favs);
}
static void parse(Job *j) {
    char v[1024], k[40];
    if (cloud_field(j->reply, "favorites", v, sizeof v)) {
        lib.nfavs = 0;
        char *p = v;
        while (*p) {
            char *end = NULL;
            long id = strtol(p, &end, 10);
            if (end == p || (*end && *end != ','))
                break;
            if (id > 0 && id <= 2147483647)
                set((int)id, 1);
            p = *end ? end + 1 : end;
        }
    }
    for (int i = 0; i < lib.npending; i++)
        set(lib.pending[i].id, lib.pending[i].value);
    lib.n = 0;
    if (cloud_field(j->reply, "draft_count", v, sizeof v)) {
        int n = atoi(v);
        if (n < 0)
            n = 0;
        if (n > 20)
            n = 20;
        for (int i = 0; i < n; i++) {
            Draft *d = &lib.draft[lib.n];
            snprintf(k, sizeof k, "draft_%d_id", i);
            if (!cloud_field(j->reply, k, d->id, sizeof d->id) || strlen(d->id) != 32 ||
                strspn(d->id, "0123456789abcdef") != 32)
                continue;
            snprintf(k, sizeof k, "draft_%d_name", i);
            cloud_field(j->reply, k, d->name, sizeof d->name);
            snprintf(k, sizeof k, "draft_%d_revision", i);
            if (!cloud_field(j->reply, k, v, sizeof v) || (d->revision = atoi(v)) < 1)
                continue;
            lib.n++;
        }
    }
    if (lib.sel >= lib.n)
        lib.sel = lib.n ? lib.n - 1 : 0;
    cache_save();
    lib.ready = 1;
}
static int private_origin(const char *path, const char *id, int revision, const char *owner) {
    char name[1240];
    if (snprintf(name, sizeof name, "%s.private", path) >= (int)sizeof name)
        return -1;
    AtomicFile file;
    FILE *out = atomic_file_open(&file, name);
    if (!out)
        return -1;
    fprintf(out, "OFPRIVATE 1\n%s %s %d\n", owner, id, revision);
    return atomic_file_commit(&file);
}
static int restore(Job *j) {
    if (strncmp(j->reply, "OFPMAP 1\n", 9) || !strstr(j->reply, "\ntiles\n") || strlen(j->reply) > 200000)
        return 0;
    char path[1200];
    FILE *exists;
    for (int i = 0; i < 1000; i++) {
        if (snprintf(path, sizeof path, "%sprivate-%.32s-r%d-%d.ofpmap", maps_user_dir(), j->draft,
                     j->revision, i) >= (int)sizeof path)
            return 0;
        exists = fopen(path, "rb");
        if (!exists)
            break;
        fclose(exists);
        if (i == 999)
            return 0;
    }
    AtomicFile f;
    FILE *o = atomic_file_open(&f, path);
    if (!o)
        return 0;
    if (fputs(j->reply, o) == EOF) {
        atomic_file_abort(&f);
        return 0;
    }
    if (atomic_file_commit(&f))
        return 0;
    snprintf(lib.restored, sizeof lib.restored, "%s", path);
    lib.restore = 1;
    return private_origin(path, j->draft, j->revision, lib.owner) ? 2 : 1;
}
static int track(Job *j) {
    char id[33], v[24], path[1200], owner[33];
    uint8_t hash[32];
    sha256(lib.key, 32, hash);
    cloud_hex(hash, 16, owner);
    if (!cloud_field(j->reply, "id", id, sizeof id) || strcmp(id, j->draft) ||
        !cloud_field(j->reply, "revision", v, sizeof v) || atoi(v) < 1)
        return -1;
    if (snprintf(path, sizeof path, "%s.private", j->path) >= (int)sizeof path)
        return -2;
    AtomicFile f;
    FILE *o = atomic_file_open(&f, path);
    if (!o)
        return -2;
    fprintf(o, "OFPRIVATE 1\n%s %s %s\n", owner, id, v);
    return atomic_file_commit(&f) ? -2 : 0;
}
void cloud_maps_frame(const uint8_t *key, const char *service, Gallery *g) {
    int bound = key && cloud_has_account(key);
    char owner[33] = "";
    if (bound) {
        uint8_t hash[32];
        sha256(key, 32, hash);
        cloud_hex(hash, 16, owner);
    }
    if (bound != lib.bound || strcmp(owner, lib.owner) || (bound && strcmp(service, lib.service))) {
        if (lib.job)
            SDL_AtomicSet(&lib.job->cancel, 1);
        backup_clear();
        lib.sticky = 0;
        lib.bound = bound;
        lib.open = lib.n = lib.nfavs = lib.npending = lib.ready = lib.restore = 0;
        lib.message[0] = 0;
        snprintf(lib.owner, sizeof lib.owner, "%s", owner);
        snprintf(lib.service, sizeof lib.service, "%.256s", service);
        if (bound) {
            memcpy(lib.key, key, 32);
            uint8_t hash[32];
            char svc[17];
            sha256(service, strlen(service), hash);
            cloud_hex(hash, 8, svc);
            snprintf(lib.cache, sizeof lib.cache, "%s.cloud-library-%s-%s.cache", maps_user_dir(), owner,
                     svc);
            cache_load();
            lib.retry = lib.due = 0;
            sync_gallery(g);
        } else
            memset(lib.key, 0, sizeof lib.key);
    }
    if (lib.job && SDL_AtomicGet(&lib.job->done)) {
        Job *j = lib.job;
        int current = lib.bound && !strcmp(j->owner, lib.owner) && !cancelled(j);
        if (current) {
            if (j->status == 200) {
                if (j->action == 1) {
                    if (lib.npending && lib.pending[0].id == j->id && lib.pending[0].value == j->value) {
                        memmove(lib.pending, lib.pending + 1, (size_t)(--lib.npending) * sizeof(Delta));
                    }
                    parse(j);
                } else if (j->action == 0 || j->action == 4)
                    parse(j);
                else if (j->action == 2) {
                    int tracked = track(j);
                    if (!tracked)
                        backup_clear();
                    else
                        lib.backup_error = 1;
                    lib.sticky = 1;
                    snprintf(lib.message, sizeof lib.message,
                             tracked == -1   ? "BACKUP NOT CONFIRMED - REFRESH YOUR LIBRARY"
                             : tracked == -2 ? "BACKUP SAVED - RETRY TO SAVE TRACKING"
                                             : "PRIVATE BACKUP SAVED");
                    lib.due = 0;
                } else if (j->action == 3) {
                    int restored = restore(j);
                    if (restored)
                        snprintf(lib.message, sizeof lib.message,
                                 restored == 2 ? "RESTORED COPY; BACKUP TRACKING NOT SAVED"
                                               : "RESTORED A SEPARATE LOCAL COPY");
                    else
                        snprintf(lib.message, sizeof lib.message,
                                 "RESTORE FAILED - YOUR LOCAL FILES ARE SAFE");
                }
                if (j->action != 3 && j->action != 2 && !lib.sticky && !lib.backup_text)
                    snprintf(lib.message, sizeof lib.message,
                             j->action == 2 ? "PRIVATE BACKUP SAVED" : "PRIVATE LIBRARY SYNCED");
                lib.retry = 0;
                sync_gallery(g);
            } else {
                if (!cloud_field(j->reply, "error", lib.message, sizeof lib.message))
                    snprintf(lib.message, sizeof lib.message,
                             "LIBRARY OFFLINE - RETRYING; LOCAL FAVORITES KEPT");
                lib.retry = SDL_GetTicks() + 30000;
                if (j->action == 2) {
                    lib.backup_error = 1;
                    lib.sticky = 1;
                    lib.due = 0;
                    lib.retry = 0;
                }

                if (j->action == 1 && j->status == 400 && lib.npending && lib.pending[0].id == j->id &&
                    lib.pending[0].value == j->value) {
                    memmove(lib.pending, lib.pending + 1, (size_t)(--lib.npending) * sizeof(Delta));
                    set(j->id, 0);
                    cache_save();
                    lib.retry = lib.due = 0;
                }
                if (g)
                    snprintf(g->status, sizeof g->status, "%.95s", lib.message);
            }
        }
        release();
    }
    if (lib.bound && !lib.job && lib.backup_queued) {
        lib.backup_queued = 0;
        start_backup(lib.backup_path, lib.backup_text, lib.backup_new);
    }
    if (lib.bound && !lib.job && (!lib.retry || SDL_TICKS_PASSED(SDL_GetTicks(), lib.retry))) {
        if (lib.npending) {
            Job *j = prepare(1);
            if (j) {
                char n[24];
                j->id = lib.pending[0].id;
                j->value = lib.pending[0].value;
                snprintf(n, sizeof n, "%d", j->id);
                if (field(j, "map_id", n) || field(j, "favorite", j->value ? "1" : "0")) {
                    free(j->body);
                    free(j->reply);
                    free(j);
                } else
                    start(j);
            }
        } else if (!lib.due || SDL_TICKS_PASSED(SDL_GetTicks(), lib.due)) {
            lib.due = SDL_GetTicks() + 60000;
            start(prepare(0));
        }
    }
    if (lib.bound)
        sync_gallery(g);
}
void cloud_maps_favorite(int id, int favorite) {
    if (!lib.bound || id < 1)
        return;
    int i;
    for (i = 0; i < lib.npending && lib.pending[i].id != id; i++) {
    }
    if (i == lib.npending && lib.npending == 64) {
        snprintf(lib.message, sizeof lib.message, "OFFLINE FAVORITE QUEUE FULL - WAIT FOR SYNC");
        return;
    }
    if (i == lib.npending)
        lib.npending++;
    lib.pending[i] = (Delta){id, !!favorite};
    set(id, favorite);
    cache_save();
    lib.retry = 0;
}
int cloud_maps_open(void) {
    if (!lib.bound)
        return 0;
    lib.open = 1;
    lib.confirm = 0;
    lib.retry = lib.due = 0;
    return 1;
}
void cloud_maps_backup(const char *path) {
    if (!lib.bound) {
        snprintf(lib.message, sizeof lib.message, "SIGN IN TO A CLOUD PROFILE FIRST");
        return;
    }
    if (lib.backup_text) {
        snprintf(lib.message, sizeof lib.message, "FINISH OR CANCEL YOUR PENDING BACKUP FIRST");
        return;
    }
    char *text = maps_read(path);
    if (!text || strlen(text) > 200000) {
        free(text);
        snprintf(lib.message, sizeof lib.message, "SAVE A MAP OF AT MOST 200 KB BEFORE BACKUP");
        return;
    }
    lib.backup_text = text;
    snprintf(lib.backup_path, sizeof lib.backup_path, "%s", path);
    lib.backup_queued = 1;
    lib.backup_error = lib.backup_new = 0;
    lib.sticky = 1;
    snprintf(lib.message, sizeof lib.message, "BACKUP QUEUED - BACK CANCELS");
    if (!lib.job) {
        lib.backup_queued = 0;
        start_backup(lib.backup_path, lib.backup_text, 0);
    }
}
static void start_backup(const char *path, const char *snapshot, int new_copy) {
    Job *j = prepare(2);
    if (!j) {
        lib.backup_error = lib.sticky = 1;
        return;
    }
    char *text = malloc(strlen(snapshot) + 1);
    if (!text) {
        free(j->body);
        free(j->reply);
        free(j);
        lib.backup_error = 1;
        snprintf(lib.message, sizeof lib.message, "NOT ENOUGH MEMORY - RETRY BACKUP");
        return;
    }
    strcpy(text, snapshot);
    uint8_t hash[32];
    char seed[1400], origin[1200], owner[33], id[33];
    int revision = 0;
    static unsigned serial;
    snprintf(seed, sizeof seed, "%s:%s:%llu:%u", lib.owner, path,
             (unsigned long long)SDL_GetPerformanceCounter(), ++serial);
    sha256(seed, strlen(seed), hash);
    cloud_hex(hash, 16, j->draft);
    snprintf(origin, sizeof origin, "%s.private", path);
    FILE *f = fopen(origin, "rb");
    if (f && !new_copy) {
        char magic[40];
        if (fgets(magic, sizeof magic, f) && !strcmp(magic, "OFPRIVATE 1\n") &&
            fscanf(f, "%32s %32s %d", owner, id, &revision) == 3 && !strcmp(owner, lib.owner) &&
            strlen(id) == 32 && strspn(id, "0123456789abcdef") == 32 && revision >= 0)
            snprintf(j->draft, sizeof j->draft, "%s", id);
        else
            revision = 0;
        fclose(f);
    }
    if (f && new_copy)
        fclose(f);
    if (!revision) {
        AtomicFile origin_file;
        FILE *out = atomic_file_open(&origin_file, origin);
        if (!out) {
            free(text);
            free(j->body);
            free(j->reply);
            free(j);
            lib.backup_error = 1;
            snprintf(lib.message, sizeof lib.message, "CANNOT SAVE BACKUP TRACKING - TRY AGAIN");
            return;
        }
        fprintf(out, "OFPRIVATE 1\n%s %s 0\n", lib.owner, j->draft);
        if (atomic_file_commit(&origin_file)) {
            lib.backup_error = 1;
            snprintf(lib.message, sizeof lib.message, "CANNOT SAVE BACKUP TRACKING - TRY AGAIN");
            free(text);
            free(j->body);
            free(j->reply);
            free(j);
            return;
        }
    }
    char number[24];
    snprintf(number, sizeof number, "%d", revision);
    snprintf(j->path, sizeof j->path, "%s", path);
    int failed = field(j, "id", j->draft) || field(j, "expected", number) || field(j, "map", text);
    free(text);
    if (failed) {
        lib.backup_error = 1;
        memset(j->body, 0, strlen(j->body));
        free(j->body);
        free(j->reply);
        free(j);
        return;
    }
    snprintf(lib.backup_id, sizeof lib.backup_id, "%s", j->draft);
    if (start(j))
        snprintf(lib.message, sizeof lib.message, "BACKING UP PRIVATELY - BACK CANCELS");
    else
        lib.backup_error = 1;
}
int cloud_maps_busy(void) { return lib.job != NULL || lib.backup_queued; }
int cloud_maps_active(void) { return lib.open; }
const char *cloud_maps_restored(void) { return lib.restored; }
int cloud_maps_key(SDL_Keycode key, int pad) {
    if (!lib.open)
        return 0;
    if (key == SDLK_ESCAPE || pad == PAD_BACK || pad == PAD_B) {
        if (lib.job)
            SDL_AtomicSet(&lib.job->cancel, 1);
        lib.open = 0;
        backup_clear();
        lib.sticky = 0;
        lib.restore = 0;
        return 2;
    }
    if (lib.backup_error) {
        if (key == SDLK_r || pad == PAD_ZOOM) {
            lib.backup_error = 0;
            lib.backup_queued = 1;
            snprintf(lib.message, sizeof lib.message, "RETRY QUEUED - BACK CANCELS");
        } else if (key == SDLK_n || pad == PAD_X) {
            lib.backup_error = 0;
            lib.backup_new = 1;
            lib.backup_queued = 1;
            snprintf(lib.message, sizeof lib.message, "NEW PRIVATE DRAFT QUEUED");
        } else if ((key == SDLK_c || pad == PAD_A) && !lib.job) {
            for (int i = 0; i < lib.n; i++)
                if (!strcmp(lib.draft[i].id, lib.backup_id)) {
                    lib.sel = i;
                    backup_clear();
                    lib.sticky = 0;
                    return cloud_maps_key(SDLK_RETURN, PAD_NONE);
                }
            lib.due = lib.retry = 0;
            snprintf(lib.message, sizeof lib.message, "CLOUD COPY NOT LISTED - REFRESHING; TRY AGAIN");
        }
        return 0;
    }
    if (lib.backup_queued || (lib.job && lib.job->action == 2))
        return 0;
    if (lib.restore) {
        lib.restore = 0;
        lib.open = 0;
        return 1;
    }
    if (key == SDLK_UP || pad == PAD_UP) {
        if (lib.sel > 0)
            lib.sel--;
        lib.confirm = 0;
    }
    if (key == SDLK_DOWN || pad == PAD_DOWN) {
        if (lib.sel + 1 < lib.n)
            lib.sel++;
        lib.confirm = 0;
    }
    if (key == SDLK_r || pad == PAD_ZOOM) {
        lib.sticky = 0;
        lib.retry = lib.due = 0;
        lib.confirm = 0;
    }
    if (!lib.job && lib.n && (key == SDLK_RETURN || pad == PAD_A || key == SDLK_DELETE || pad == PAD_X)) {
        int del = key == SDLK_DELETE || pad == PAD_X;
        if (del && !lib.confirm) {
            lib.confirm = 1;
            snprintf(lib.message, sizeof lib.message, "PRESS REMOVE AGAIN TO DELETE THIS BACKUP");
            return 0;
        }
        lib.confirm = 0;
        Job *j = prepare(del ? 4 : 3);
        if (j) {
            Draft *d = &lib.draft[lib.sel];
            char n[24];
            snprintf(j->draft, sizeof j->draft, "%s", d->id);
            j->revision = d->revision;
            snprintf(n, sizeof n, "%d", d->revision);
            if (field(j, "id", j->draft) || field(j, "expected", n)) {
                free(j->body);
                free(j->reply);
                free(j);
            } else if (start(j))
                snprintf(lib.message, sizeof lib.message,
                         del ? "REMOVING PRIVATE BACKUP..." : "RESTORING SEPARATE LOCAL COPY...");
        }
    }
    return 0;
}
void cloud_maps_draw(SDL_Renderer *r, int w, int h) {
    if (!lib.open)
        return;
    ui_panel(r, 8, 12, w - 16, h - 24);
    ui_text(r, 20, 24, 1, UI_WHITE, "PRIVATE CLOUD MAPS");
    ui_text(r, 20, 39, 1, UI_GREY, "ONLY YOUR ACCOUNT CAN READ THESE DRAFTS");
    if (lib.backup_error) {
        ui_text(r, 20, 65, 1, UI_WHITE, "BACKUP NOT CONFIRMED - LOCAL MAP IS SAFE");
        char message[45];
        snprintf(message, sizeof message, "%.43s", lib.message);
        ui_text(r, 20, 84, 1, UI_GREY, message);
        char hint[80];
        snprintf(hint, sizeof hint, "%s: RETRY SAVED BACKUP",
                 input_active_device() >= DEV_PAD1 ? input_button_name(-1, SDL_CONTROLLER_BUTTON_Y) : "R");
        ui_text(r, 20, 115, 1, UI_WHITE, hint);
        snprintf(hint, sizeof hint, "%s: SAVE AS A NEW DRAFT",
                 input_active_device() >= DEV_PAD1 ? input_button_name(-1, SDL_CONTROLLER_BUTTON_X) : "N");
        ui_text(r, 20, 135, 1, UI_WHITE, hint);
        snprintf(hint, sizeof hint, "%s: RESTORE CLOUD COPY",
                 input_active_device() >= DEV_PAD1 ? input_select_name(-1) : "C");
        ui_text(r, 20, 155, 1, UI_WHITE, hint);
        ui_text(r, 20, 185, 1, UI_GREY, "BACK: CANCEL; CURRENT LOCAL MAP IS KEPT");
        return;
    }
    int top = lib.sel >= 7 ? lib.sel - 6 : 0;
    for (int i = top; i < lib.n && i < top + 7; i++) {
        char line[64];
        snprintf(line, sizeof line, "%.31s  R%d", lib.draft[i].name, lib.draft[i].revision);
        Rgb c = ui_focus(r, 18, 57 + (i - top) * 16, w - 36, 15, i == lib.sel, 1);
        ui_text(r, 22, 60 + (i - top) * 16, 1, c, line);
    }
    if (!lib.n)
        ui_text(r, 20, 65, 1, UI_GREY,
                lib.ready ? "NO BACKUPS YET - USE BACK UP PRIVATELY" : "CONNECTING TO YOUR LIBRARY...");
    char msg[48];
    snprintf(msg, sizeof msg, "%.44s", lib.message);
    ui_text(r, 20, h - 67, 1, UI_WHITE, msg);
    char controls[80];
    if (input_active_device() >= DEV_PAD1) {
        snprintf(controls, sizeof controls, "%s: RESTORE  %s: REMOVE", input_select_name(-1),
                 input_button_name(-1, SDL_CONTROLLER_BUTTON_X));
        ui_text(r, 20, h - 50, 1, UI_GREY, controls);
        snprintf(controls, sizeof controls, "%s: REFRESH  %s: CLOSE",
                 input_button_name(-1, SDL_CONTROLLER_BUTTON_Y), input_back_name(-1));
        ui_text(r, 20, h - 35, 1, UI_GREY, controls);
    } else {
        ui_text(r, 20, h - 50, 1, UI_GREY, "ENTER: RESTORE  DELETE: REMOVE");
        ui_text(r, 20, h - 35, 1, UI_GREY, "R: REFRESH  ESC: CLOSE");
    }
}
void cloud_maps_shutdown(void) {
    if (lib.job)
        SDL_AtomicSet(&lib.job->cancel, 1);
    release();
    backup_clear();
    memset(&lib, 0, sizeof lib);
}
