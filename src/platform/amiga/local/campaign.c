/* SPDX-License-Identifier: MIT */
#include "platform/amiga/local/internal.h"
#include "common/briefing.h"
#include "common/campaign.h"
#include "common/recovery.h"

#define CAMPAIGN_DIR "PROGDIR:maps/editor/"
static MapEntry *missions;
static int mission_count, roots[MAPS_MAX], root_count, selected_root;
static int campaign_running, empty_briefings, load_result;
static CampaignProgress progress, saved_progress;
static MatchBriefing briefing;
static char description[sizeof ((MapDetails *)0)->description];

const char *maps_editor_dir(void)
{
    BPTR lock = CreateDir((CONST_STRPTR)"PROGDIR:maps/editor");
    if (lock) UnLock(lock);
    return CAMPAIGN_DIR;
}

int campaign_progress_write(const char *path, const char *text)
{
    return recovery_write(path, text);
}

int campaign_progress_read(const char *path, char **out)
{
    size_t capacity = (MAPS_MAX + 2u) * (sizeof missions[0].path + 1u) + 32u;
    char *text = malloc(capacity);
    if (!text) return -1;
    if (recovery_read(path, text, capacity)) {
        *out = text;
        return 0;
    }
    free(text);
    for (int i = 0; i < 3; i++) {
        char slot[1100];
        snprintf(slot, sizeof slot, "%.1070s.%d.draft", path, i);
        BPTR existing = Lock((CONST_STRPTR)slot, ACCESS_READ);
        if (existing) { UnLock(existing); return -1; }
    }
    return 1;
}

static int mission_order(const void *a, const void *b)
{
    return strcmp(((const MapEntry *)a)->path, ((const MapEntry *)b)->path);
}

static void scan_missions(const char *directory)
{
    BPTR lock = Lock((CONST_STRPTR)directory, ACCESS_READ);
    if (!lock) return;
    struct FileInfoBlock *info = AllocDosObject(DOS_FIB, NULL);
    if (info && Examine(lock, info)) {
        while (mission_count < MAPS_MAX && ExNext(lock, info)) {
            const char *name = (const char *)info->fib_FileName;
            size_t len = strlen(name);
            if (info->fib_DirEntryType >= 0 || len <= 7 || strcmp(name + len - 7, ".ofpmap")) continue;
            MapEntry *m = &missions[mission_count++];
            snprintf(m->path, sizeof m->path, "%s/%s", directory, name);
            snprintf(m->name, sizeof m->name, "%.*s", (int)(len - 7), name);
        }
    }
    if (info) FreeDosObject(DOS_FIB, info);
    UnLock(lock);
}

static int has_campaign_link(const char *text)
{
    static const char *const fields[] = {"next_map=", "next_loss=", "next_objective="};
    for (const char *p = text; p && *p; ) {
        for (int i = 0; i < 3; i++)
            if (!strncmp(p, fields[i], strlen(fields[i]))) return 1;
        p = strchr(p, '\n');
        if (p) p++;
    }
    return 0;
}

void amiga_campaign_close(void)
{
    free(missions);
    missions = NULL;
    mission_count = root_count = campaign_running = 0;
}

static void probe_progress(void)
{
    load_result = root_count ? maps_campaign_load(missions, mission_count, roots[selected_root], &saved_progress) : 1;
}

void amiga_campaign_menu(void)
{
    amiga_campaign_close();
    missions = calloc(MAPS_MAX, sizeof *missions);
    if (missions) {
        scan_missions("PROGDIR:maps");
        scan_missions("PROGDIR:maps/catalog");
        qsort(missions, (size_t)mission_count, sizeof *missions, mission_order);
        for (int i = 0; i < mission_count; i++) {
            char *text = maps_read(missions[i].path);
            if (text && has_campaign_link(text)) roots[root_count++] = i;
            free(text);
        }
    }
    selected_root = 0;
    probe_progress();
    menu_change(MENU_CAMPAIGN);
}

void amiga_campaign_select(int direction)
{
    if (!root_count) return;
    selected_root = (selected_root + root_count + direction) % root_count;
    probe_progress();
    online_status[0] = 0;
    online_dirty = 1;
}

static MatchSetup mission_setup(const char *text, int index)
{
    MatchSetup setup = {0};
    setup.seed = (uint32_t)(31001 + index);
    setup.biome = (uint8_t)mapfile_biome(text);
    setup.camp_garages = 4;
    setup.players = 1;
    setup.cls[0] = TANK_MEDIUM;
    setup.steer[0] = (uint8_t)menu_steer;
    setup.ai_level = AI_NORMAL;
    setup.bot_commands = 1;
    setup.lives = 5;
    setup.time_limit = 600;
    return setup;
}

static int prepare_mission(int index)
{
    char *text = maps_read(missions[index].path);
    if (!text) return -1;
    MatchSetup setup = mission_setup(text, index);
    int result = briefing_build(&briefing, &setup, text, missions[index].name) ||
                 match_start(&game, &setup, text);
    free(text);
    if (result) return -1;
    strcpy(description, game.map.details.description);
    menu_change(MENU_CAMPAIGN_BRIEF);
    return 0;
}

static void launch_mission(void)
{
    int index = progress.next;
    char *text = maps_read(missions[index].path);
    if (!text) {
        strcpy(online_status, "COULD NOT READ MISSION MAP");
        return;
    }
    MatchSetup setup = mission_setup(text, index);
    if (match_start(&game, &setup, text)) {
        free(text);
        strcpy(online_status, "COULD NOT START MISSION");
        return;
    }
    rec_begin(&setup, text);
    free(text);
    solo = campaign_running = local_playing = 1;
    paused = training_on = original_look = 0;
    recorded = 1;
    reset_match_view();
    local_tick = local_draw = net_ms();
    memset(keys, 0, sizeof keys);
    ModifyIDCMP(window, RAW_EVENTS);
}

static void campaign_validate(int first)
{
    char error[96];
    if (maps_campaign_validate(missions, mission_count, first, &empty_briefings, error)) {
        snprintf(online_status, sizeof online_status, "%.38s", error);
    } else {
        snprintf(online_status, sizeof online_status, "VALID; %d MISSING BRIEFINGS", empty_briefings);
    }
}

void amiga_campaign_action(void)
{
    if (menu_page == MENU_CAMPAIGN_BRIEF) {
        if (menu_row == 0) launch_mission();
        else amiga_campaign_menu();
        return;
    }
    if (menu_row == 4) {
        amiga_campaign_close();
        menu_change(MENU_PLAY);
        return;
    }
    if (!root_count) return;
    if (menu_row == 0) { amiga_campaign_select(1); return; }
    int first = roots[selected_root];
    if (menu_row == 3) { campaign_validate(first); return; }
    if (menu_row == 2 && (load_result || saved_progress.next < 0)) {
        strcpy(online_status, load_result < 0 ? "SAVED PROGRESS IS INVALID" : "NO UNFINISHED CAMPAIGN");
        return;
    }
    char error[96];
    if (maps_campaign_validate(missions, mission_count, first, &empty_briefings, error)) {
        snprintf(online_status, sizeof online_status, "%.38s", error);
        return;
    }
    progress = menu_row == 2 ? saved_progress : (CampaignProgress){.first = first, .next = first};
    if (prepare_mission(progress.next)) strcpy(online_status, "COULD NOT OPEN MISSION");
    else if (maps_campaign_save(missions, mission_count, &progress)) strcpy(online_status, "PROGRESS SAVE FAILED");
}

int amiga_campaign_active(void)
{
    return campaign_running;
}

void amiga_campaign_result(void)
{
    int completed = progress.next;
    int won = game.winner == (game.tanks[0].team & 1);
    const char *branch = maps_campaign_branch(&game.map, game.trig_count, won);
    local_playing = campaign_running = 0;
    online_set_playing(0);
    rec_end();
    if (!won && !branch[0]) {
        menu_change(MENU_CAMPAIGN_RESULT);
        strcpy(online_status, "MISSION FAILED; RETRY AVAILABLE");
        return;
    }
    int next = branch[0] ? maps_campaign_next(missions, mission_count, completed, branch) : -1;
    if (branch[0] && next < 0) {
        menu_change(MENU_CAMPAIGN_RESULT);
        strcpy(online_status, "NEXT MISSION IS MISSING");
        return;
    }
    for (int i = 0; i < progress.count; i++) {
        if (progress.route[i] == next || progress.route[i] == completed) {
            menu_change(MENU_CAMPAIGN_RESULT);
            strcpy(online_status, "CAMPAIGN LINK LOOPS BACK");
            return;
        }
    }
    if (next == completed || progress.count == mission_count) {
        menu_change(MENU_CAMPAIGN_RESULT);
        strcpy(online_status, "CAMPAIGN LINK LOOPS BACK");
        return;
    }
    progress.route[progress.count++] = completed;
    progress.next = next;
    menu_change(MENU_CAMPAIGN_RESULT);
    if (maps_campaign_save(missions, mission_count, &progress)) strcpy(online_status, "PROGRESS SAVE FAILED");
}

void amiga_campaign_result_action(void)
{
    if (menu_row == 0 && progress.next >= 0) {
        if (prepare_mission(progress.next)) strcpy(online_status, "COULD NOT OPEN NEXT MISSION");
    } else amiga_campaign_menu();
}

int amiga_campaign_editor_check(const char *path, char error[96])
{
    if (!path[0]) { strcpy(error, "SAVE THE CAMPAIGN MAP FIRST"); return -1; }
    amiga_campaign_close();
    missions = calloc(MAPS_MAX, sizeof *missions);
    if (!missions) { strcpy(error, "NOT ENOUGH MEMORY"); return -1; }
    scan_missions("PROGDIR:maps");
    scan_missions("PROGDIR:maps/catalog");
    int first = maps_find(missions, mission_count, path);
    int result = maps_campaign_validate(missions, mission_count, first, &empty_briefings, error);
    if (!result) snprintf(error, 96, "VALID; %d MISSING BRIEFINGS", empty_briefings);
    amiga_campaign_close();
    return result;
}

static void draw_description(void)
{
    const char *p = description;
    for (int y = 124; *p && y <= 178; y += 12) {
        size_t n = strlen(p);
        if (n > 36) {
            n = 36;
            while (n > 0 && p[n] != ' ') n--;
            if (!n) n = 36;
        }
        char line[37];
        snprintf(line, sizeof line, "%.*s", (int)n, p);
        label(18, y, WHITE, line);
        p += n;
        while (*p == ' ') p++;
    }
}

void amiga_campaign_draw(void)
{
    fill(PANEL, 8, 24, 311, 236);
    if (menu_page == MENU_CAMPAIGN) {
        label(18, 49, GOLD, "MAP CAMPAIGNS");
        char name[24];
        snprintf(name, sizeof name, "%.23s", root_count ? missions[roots[selected_root]].name : "NONE FOUND");
        menu_option_row(menu_row == 0, 15, 304, 78, "CAMPAIGN", name);
        menu_option_row(menu_row == 1, 15, 304, 104, "START FROM FIRST MISSION", NULL);
        menu_option_row(menu_row == 2, 15, 304, 130, "RESUME",
                        load_result == 0 && saved_progress.next < 0 ? "COMPLETE" : NULL);
        menu_option_row(menu_row == 3, 15, 304, 156, "VALIDATE CHAIN", NULL);
        menu_option_row(menu_row == 4, 15, 304, 182, "BACK", NULL);
    } else if (menu_page == MENU_CAMPAIGN_BRIEF) {
        char rule[64];
        label(18, 49, GOLD, briefing.name);
        snprintf(rule, sizeof rule, "%.35s", briefing_goal(&briefing));
        label(18, 78, WHITE, rule);
        briefing_rule(&briefing, rule, sizeof rule);
        rule[36] = 0;
        label(18, 98, WHITE, rule);
        draw_description();
        menu_option_row(menu_row == 0, 15, 304, 195, "START MISSION", NULL);
        menu_option_row(menu_row == 1, 15, 304, 214, "BACK", NULL);
    } else {
        label(18, 49, GOLD, progress.next < 0 ? "CAMPAIGN COMPLETE" : "MISSION RESULT");
        if (progress.next >= 0) {
            char next[38];
            snprintf(next, sizeof next, "%.37s", missions[progress.next].name);
            label(18, 78, WHITE, next);
        }
        menu_option_row(menu_row == 0, 15, 304, 151, progress.next < 0 ? "FINISH" : "CONTINUE", NULL);
        menu_option_row(menu_row == 1, 15, 304, 182, "CAMPAIGNS", NULL);
    }
    if (online_status[0]) {
        char line[39];
        snprintf(line, sizeof line, "%.38s", online_status);
        label(12, 231, GOLD, line);
    }
}
