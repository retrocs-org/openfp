/* SPDX-License-Identifier: MIT */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#endif
#include <SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#include "common/atomic_file.h"
#include "common/http.h"
#include "platform/sdl2/cloud_maps.h"
#include "platform/sdl2/input.h"
#include "platform/sdl2/map_publish.h"
#include "platform/sdl2/ui.h"
static char directory[1200], path[1200], sent_id[33], publication_message[96];
static const char *map = "OFPMAP 1\nname=Private recovery fixture\ntiles\n....\nend\n";
static SDL_atomic_t gate, entered;
static int response = 200, remote_favorite, save_response = 200, saves;
static char saved_body[601000];
static uint8_t key[32] = {1};
const Rgb UI_WHITE = {255, 255, 255}, UI_GREY = {120, 120, 120};
void ui_text(SDL_Renderer *r, int x, int y, int scale, Rgb c, const char *text) {
    (void)r;
    (void)x;
    (void)y;
    (void)scale;
    (void)c;
    (void)text;
}
void ui_panel(SDL_Renderer *r, int x, int y, int w, int h) {
    (void)r;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
Rgb ui_focus(SDL_Renderer *r, int x, int y, int w, int h, int selected, int enabled) {
    (void)r;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)selected;
    (void)enabled;
    return UI_WHITE;
}
int fixture_session(const uint8_t *k, char session[65]) {
    if (!k)
        return 0;
    memset(session, k[0] == 1 ? 'a' : 'b', 64);
    session[64] = 0;
    return 1;
}
int fixture_account(const uint8_t *k) { return k != NULL; }
char *maps_read(const char *file) {
    FILE *f = fopen(file, "rb");
    if (!f)
        return NULL;
    char *text = calloc(1, 210001);
    assert(text);
    size_t n = fread(text, 1, 210000, f);
    text[n] = 0;
    fclose(f);
    return text;
}
const char *maps_user_dir(void) { return directory; }
int fixture_transport(const char *url, const char *body, char *out, size_t cap, int timeout,
                      HttpCancel cancel, void *ctx) {
    assert(strstr(url, "/account/api/") && strstr(body, "session=") && timeout == 15000);
    SDL_AtomicSet(&entered, 1);
    while (SDL_AtomicGet(&gate)) {
        if (cancel(ctx))
            return HTTP_CANCELLED;
        SDL_Delay(1);
    }
    if (strstr(body, "action=library_save")) {
        saves++;
        snprintf(saved_body, sizeof saved_body, "%s", body);
        if (save_response != 200) {
            snprintf(out, cap, "error=Fixture backup conflict or outage\n");
            return save_response;
        }
    }
    if (response != 200) {
        snprintf(out, cap, "error=Fixture service unavailable\n");
        return response;
    }
    if (strstr(body, "action=map_publish"))
        snprintf(out, cap, "id=10\nseries=9\nrevision=2\n");
    else if (strstr(body, "action=library_get"))
        snprintf(out, cap, "%s", map);
    else if (strstr(body, "action=library_save")) {
        const char *id = strstr(body, "&id=");
        assert(id && strlen(id + 4) >= 32);
        snprintf(sent_id, sizeof sent_id, "%.32s", id + 4);
        snprintf(out, cap, "id=%s\nrevision=1\n", sent_id);
    } else {
        if (strstr(body, "action=library_favorite"))
            remote_favorite = strstr(body, "&favorite=1") != NULL;
        snprintf(out, cap,
                 "favorites=%s\ndraft_count=1\ndraft_0_id=%s\ndraft_0_name="
                 "Private fixture\ndraft_0_revision=1\n",
                 remote_favorite ? "7" : "", sent_id[0] ? sent_id : "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    }
    return response;
}
static void pump(void) {
    SDL_Event ev;
    SDL_PumpEvents();
    while (SDL_PollEvent(&ev))
        if (input_event_allowed(&ev))
            input_handle_event(&ev);
}
static void wait_enter(void) {
    Uint32 at = SDL_GetTicks();
    while (!SDL_AtomicGet(&entered)) {
        SDL_Delay(1);
        assert(SDL_GetTicks() - at < 3000);
    }
}
static void library_finish(Gallery *g) {
    Uint32 at = SDL_GetTicks();
    do {
        cloud_maps_frame(key, "https://openfp.retrocs.org/api/", g);
        SDL_Delay(1);
        assert(SDL_GetTicks() - at < 3000);
    } while (cloud_maps_busy());
}
static void publication_finish(void) {
    Uint32 at = SDL_GetTicks();
    while (map_publish_busy()) {
        map_publish_poll(path, key, publication_message);
        SDL_Delay(1);
        assert(SDL_GetTicks() - at < 3000);
    }
}
static size_t resident(void) {
#ifdef __APPLE__
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS)
        return (size_t)info.resident_size;
#elif defined(__linux__)
    FILE *f = fopen("/proc/self/statm", "r");
    unsigned long pages = 0, unused;
    if (f) {
        int n = fscanf(f, "%lu %lu", &unused, &pages);
        fclose(f);
        if (n == 2)
            return (size_t)pages * (size_t)sysconf(_SC_PAGESIZE);
    }
#endif
    return 0;
}
static void controller_cycle(void) {
    SDL_VirtualJoystickDesc d;
    SDL_zero(d);
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    d.naxes = SDL_CONTROLLER_AXIS_MAX;
    d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    d.name = "Endurance gamepad";
    int index = SDL_JoystickAttachVirtualEx(&d);
    assert(index >= 0);
    pump();
    int devices[] = {DEV_PAD1};
    input_assign(devices, 1);
    assert(input_device_present(DEV_PAD1));
    assert(!input_device(DEV_PAD1));
    SDL_Joystick *j = SDL_JoystickOpen(index);
    assert(j);
    assert(!SDL_JoystickSetVirtualButton(j, SDL_CONTROLLER_BUTTON_A, SDL_PRESSED));
    pump();
    assert(input_device(DEV_PAD1) & IN_FIRE);
    assert(!SDL_JoystickSetVirtualButton(j, SDL_CONTROLLER_BUTTON_A, SDL_RELEASED));
    pump();
    SDL_JoystickClose(j);
    assert(!SDL_JoystickDetachVirtual(index));
    pump();
    assert(!input_device_present(DEV_PAD1) && !input_device(DEV_PAD1));
}
int main(int argc, char **argv) {
    unsigned cycles = 64;
    const char *csv = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--cycles") && i + 1 < argc)
            cycles = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc)
            csv = argv[++i];
        else
            return 2;
    }
    assert(cycles >= 1 && cycles <= 10000000);
    char temp[] = TEST_DIR "/recovery-XXXXXX";
    char *dir = mkdtemp(temp);
    assert(dir);
    snprintf(directory, sizeof directory, "%s/", dir);
    snprintf(path, sizeof path, "%smap.ofpmap", directory);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(map, f);
    fclose(f);
    FILE *report = csv ? fopen(csv, "w") : NULL;
    if (csv)
        assert(report);
    if (report)
        fprintf(report, "cycle,rss_bytes,sdl_allocations,recovered\n");
    assert(!SDL_Init(SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS));
    input_init(NULL);
    Gallery g = {0};
    for (unsigned cycle = 0; cycle < cycles; cycle++) {
        cloud_maps_shutdown();
        response = 503;
        cloud_maps_frame(key, "https://openfp.retrocs.org/api/", &g);
        library_finish(&g);
        response = 200;
        assert(cloud_maps_open());
        library_finish(&g);
        assert(cloud_maps_key(SDLK_ESCAPE, PAD_NONE) == 2);
        /* Idempotent favorite delta survives an outage, then the refreshed list wins. */
        cloud_maps_favorite(7, 1);
        response = 503;
        cloud_maps_frame(key, "https://openfp.retrocs.org/api/", &g);
        library_finish(&g);
        assert(g.nfavs == 1 && g.favs[0] == 7);
        response = 200;
        assert(cloud_maps_open());
        library_finish(&g);
        assert(g.nfavs == 1 && remote_favorite);
        cloud_maps_favorite(7, 0);
        library_finish(&g);
        assert(!g.nfavs);
        /* Cancellation/account replacement must discard a late download. */
        SDL_AtomicSet(&gate, 1);
        SDL_AtomicSet(&entered, 0);
        assert(!cloud_maps_key(SDLK_RETURN, PAD_NONE));
        wait_enter();
        assert(cloud_maps_key(SDLK_ESCAPE, PAD_NONE) == 2);
        Uint32 at = SDL_GetTicks();
        library_finish(&g);
        assert(SDL_GetTicks() - at < 500);
        SDL_AtomicSet(&gate, 0);
        assert(cloud_maps_open());
        assert(!cloud_maps_key(SDLK_RETURN, PAD_NONE));
        library_finish(&g);
        assert(cloud_maps_key(0, PAD_NONE) == 1);
        const char *restored = cloud_maps_restored();
        char *text = maps_read(restored);
        assert(text && !strcmp(text, map));
        free(text);
        char restored_meta[1240];
        snprintf(restored_meta, sizeof restored_meta, "%s.private", restored);
        remove(restored_meta);
        remove(restored);
        assert(cloud_maps_open());
        /* An explicit backup queues behind an unrelated sync and snapshots bytes. */
        SDL_AtomicSet(&gate, 1);
        SDL_AtomicSet(&entered, 0);
        cloud_maps_key(SDLK_r, PAD_NONE);
        cloud_maps_frame(key, "https://openfp.retrocs.org/api/", &g);
        wait_enter();
        int previous_saves = saves;
        cloud_maps_backup(path);
        FILE *changed = fopen(path, "wb");
        assert(changed);
        fputs("later unsaved contents", changed);
        fclose(changed);
        assert(saves == previous_saves);
        SDL_AtomicSet(&gate, 0);
        library_finish(&g);
        assert(saves == previous_saves + 1 && strstr(saved_body, "Private%20recovery%20fixture"));
        changed = fopen(path, "wb");
        assert(changed);
        fputs(map, changed);
        fclose(changed);
        /* Background refresh must not dismiss an actionable backup error. */
        save_response = cycle % 2 ? 401 : 409;
        cloud_maps_backup(path);
        library_finish(&g);
        char conflicted[33];
        snprintf(conflicted, sizeof conflicted, "%s", sent_id);
        save_response = 200;
        assert(!cloud_maps_key(cycle % 2 ? SDLK_r : SDLK_n, PAD_NONE));
        library_finish(&g);
        assert(cycle % 2 ? !strcmp(conflicted, sent_id) : strcmp(conflicted, sent_id) != 0);

        save_response = 409;
        cloud_maps_backup(path);
        library_finish(&g);
        save_response = 200;
        assert(!cloud_maps_key(SDLK_c, PAD_NONE));
        library_finish(&g);
        assert(cloud_maps_key(0, PAD_NONE) == 1);
        char copied[1240];
        snprintf(copied, sizeof copied, "%s", cloud_maps_restored());
        char *copy = maps_read(copied);
        assert(copy && !strcmp(copy, map));
        free(copy);
        char meta[1260];
        snprintf(meta, sizeof meta, "%s.private", copied);
        remove(meta);
        remove(copied);
        assert(cloud_maps_open());
        char origin[1300];
        snprintf(origin, sizeof origin, "%s.private", path);
        assert(!access(origin, F_OK));
        SDL_AtomicSet(&gate, 1);
        SDL_AtomicSet(&entered, 0);
        cloud_maps_backup(path);
        wait_enter();
        uint8_t other[32] = {2};
        cloud_maps_frame(other, "https://openfp.retrocs.org/api/", NULL);
        SDL_AtomicSet(&gate, 0);
        cloud_maps_shutdown();
        /* Failed atomic save preserves complete bytes; retry recovers. */
        char backup[1250];
        snprintf(backup, sizeof backup, "%s.bak", path);
        remove(backup);
        assert(!mkdir(backup, 0700));
        AtomicFile file;
        FILE *out = atomic_file_open(&file, path);
        assert(out);
        fputs("interrupted replacement", out);
        assert(atomic_file_commit(&file));
        text = maps_read(path);
        assert(text && !strcmp(text, map));
        free(text);
        assert(!rmdir(backup));
        out = atomic_file_open(&file, path);
        assert(out);
        fputs(map, out);
        assert(!atomic_file_commit(&file));
        /* Publication failure, in-flight cancellation, then normal retry. */
        char msg[96];
        response = 503;
        assert(!map_publish_start(path, key, "https://openfp.retrocs.org/api/", "Fixture", 0, msg));
        publication_finish();
        response = 200;
        SDL_AtomicSet(&gate, 1);
        SDL_AtomicSet(&entered, 0);
        assert(!map_publish_start(path, key, "https://openfp.retrocs.org/api/", "Fixture", 0, msg));
        wait_enter();
        map_publish_cancel();
        publication_finish();
        SDL_AtomicSet(&gate, 0);
        assert(!map_publish_start(path, key, "https://openfp.retrocs.org/api/", "Fixture", 0, msg));
        publication_finish();
        assert(strstr(publication_message, "PUBLISHED"));
        controller_cycle();
        if (report) {
            fprintf(report, "%u,%zu,%d,1\n", cycle + 1, resident(), SDL_GetNumAllocations());
            fflush(report);
        }
    }
    cloud_maps_shutdown();
    map_publish_shutdown();
    input_shutdown();
    SDL_Quit();
    if (report)
        assert(!fclose(report));
    printf("Recovery endurance: %u cycles of outages, cancellation, private restore, publication, "
           "atomic-save failure and gamepad reconnect passed\n",
           cycles);
    return 0;
}
