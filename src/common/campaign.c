/* SPDX-License-Identifier: MIT */
#include "common/campaign.h"
#include "core/match.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *maps_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 4 * 1024 * 1024 || (buf = (char *)malloc((size_t)n + 1)) == NULL) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    buf[n] = 0;
    fclose(f);
    return buf;
}

int maps_find(const MapEntry *maps, int n, const char *path)
{
    int i;
    for (i = 0; path && path[0] && i < n; i++)
        if (!strcmp(maps[i].path, path)) return i;
    return -1;
}


static const char *map_basename(const char *path)
{
    const char *name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') name = path + 1;
    return name;
}

int maps_campaign_next(const MapEntry *maps, int n, int current, const char *name)
{
    int found = CAMPAIGN_MISSING, matches = 0, same = CAMPAIGN_MISSING, local = 0;
    if (!name[0] || strcmp(name, map_basename(name))) return CAMPAIGN_BAD_LINK;
    for (int i = 0; i < n; i++) {
        const char *path = maps[i].path, *base = map_basename(path);
        if (strcmp(base, name)) continue;
        if (current >= 0 && current < n) {
            const char *peer = maps[current].path;
            size_t directory = (size_t)(map_basename(peer) - peer);
            if ((size_t)(base - path) == directory && !strncmp(path, peer, directory)) {
                same = i;
                local++;
            }
        }
        found = i;
        matches++;
    }
    if (local) return local == 1 ? same : CAMPAIGN_AMBIGUOUS;
    return matches > 1 ? CAMPAIGN_AMBIGUOUS : found;
}

const char *maps_campaign_branch(const Map *map, const uint8_t fired[MAP_TRIGGERS], int won)
{
    int trigger;
    const MapDetails *details = &map->details;
    const char *objective = map_campaign_objective(details, &trigger);
    if (objective && trigger <= map->num_triggers && fired[trigger - 1]) return objective;
    return won ? details->next_map : details->next_loss;
}

typedef struct {
    const MapEntry *maps;
    int n, empty;
    Game *game;
    uint8_t seen[MAPS_MAX];    /* 1: on the current DFS path, 2: already checked */
    char *error;
} CampaignCheck;

/* Reject dependency cycles and conditions whose referenced objects cannot exist. */
static int campaign_objective_reachable(const Map *m, int trigger)
{
    uint32_t seen = 0;
    while (trigger >= 1 && trigger <= m->num_triggers) {
        uint32_t bit = UINT32_C(1) << (trigger - 1);
        if (seen & bit) return 0;
        seen |= bit;
        const MapTrigger *t = &m->triggers[trigger - 1];
        if (t->cond == TRIG_AFTER) { trigger = t->cval; continue; }
        if (t->cond == TRIG_ENTER)
            return t->cval >= 1 && t->cval <= MAP_ZONES && m->zones[t->cval - 1].used;
        if (t->cond == TRIG_DESTROYED) {
            int id = t->cx < m->w && t->cy < m->h ? m->sid[t->cy][t->cx] : 0;
            return id && !(struct_info[m->st[id - 1].type].flags & SF_INDESTRUCTIBLE);
        }
        return 1;
    }
    return 0;
}

static int campaign_mission_links(CampaignCheck *check, int index, int edges[3])
{
    const MapEntry *maps = check->maps;
    char *text = maps_read(maps[index].path);
    MatchSetup setup = {0};
    setup.seed = (uint32_t)(31001 + index);
    setup.biome = text ? (uint8_t)mapfile_biome(text) : BIOME_CLASSIC;
    setup.camp_garages = 4;
    setup.players = 1;
    setup.cls[0] = TANK_MEDIUM;
    int valid = text && !match_start(check->game, &setup, text);
    free(text);
    if (!valid) {
        snprintf(check->error, 96, "CANNOT LOAD MISSION %.60s", maps[index].name);
        return -1;
    }
    const MapDetails *details = &check->game->map.details;
    if (!details->description[strspn(details->description, " \t")]) check->empty++;
    int trigger;
    const char *objective = map_campaign_objective(details, &trigger);
    if (details->next_objective[0] && (!objective || trigger > check->game->map.num_triggers)) {
        snprintf(check->error, 96, "%.48s: INVALID OBJECTIVE TRIGGER", maps[index].name);
        return -1;
    }
    if (objective && !campaign_objective_reachable(&check->game->map, trigger)) {
        snprintf(check->error, 96, "%.48s: OBJECTIVE BRANCH CANNOT BE REACHED", maps[index].name);
        return -1;
    }
    const char *links[] = {details->next_map, details->next_loss, objective};
    const char *labels[] = {"WIN", "LOSS", "OBJECTIVE"};
    for (int i = 0; i < 3; i++) {
        edges[i] = -1;
        if (!links[i] || !links[i][0]) continue;
        int next = maps_campaign_next(maps, check->n, index, links[i]);
        if (next < 0) {
            const char *reason = next == CAMPAIGN_AMBIGUOUS ? "AMBIGUOUS" :
                                 next == CAMPAIGN_BAD_LINK ? "INVALID" : "MISSING";
            snprintf(check->error, 96, "%.28s: %s %s LINK %.32s", maps[index].name, reason, labels[i], links[i]);
            return -1;
        }
        edges[i] = next;
    }
    return 0;
}

static int campaign_check_chain(CampaignCheck *check, int first)
{
    struct CampaignFrame { int mission, edges[3], edge; } stack[MAPS_MAX];
    int depth = 1;
    stack[0].mission = first;
    while (depth) {
        struct CampaignFrame *frame = &stack[depth - 1];
        int mission = frame->mission;
        if (!check->seen[mission]) {
            if (campaign_mission_links(check, mission, frame->edges)) return -1;
            check->seen[mission] = 1;
            frame->edge = 0;
        }
        if (frame->edge == 3) {
            check->seen[mission] = 2;
            depth--;
            continue;
        }
        int next = frame->edges[frame->edge++];
        if (next < 0 || check->seen[next] == 2) continue;
        if (check->seen[next] == 1) {
            snprintf(check->error, 96, "CAMPAIGN LOOP AT %.55s", check->maps[next].name);
            return -1;
        }
        stack[depth++].mission = next;
    }
    return 0;
}

int maps_campaign_validate(const MapEntry *maps, int n, int first, int *empty, char error[96])
{
    *empty = 0;
    error[0] = 0;
    if (first < 0 || first >= n || n > MAPS_MAX) {
        snprintf(error, 96, "FIRST CAMPAIGN MAP IS MISSING");
        return -1;
    }
    CampaignCheck check = {0};
    check.maps = maps;
    check.n = n;
    check.error = error;
    check.game = malloc(sizeof *check.game);
    if (!check.game) { snprintf(error, 96, "NOT ENOUGH MEMORY TO CHECK CAMPAIGN"); return -1; }
    int result = campaign_check_chain(&check, first);
    *empty = check.empty;
    free(check.game);
    return result;
}


static void campaign_save_path(char path[1200], const char *root)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)root; *p; p++)
        hash = (hash ^ *p) * UINT64_C(1099511628211);
    snprintf(path, 1200, "%.1100scampaign-%016llx.progress", maps_editor_dir(), (unsigned long long)hash);
}

static int campaign_progress_valid(const MapEntry *maps, int n, const CampaignProgress *p)
{
    uint8_t seen[MAPS_MAX] = {0};
    if (n > MAPS_MAX || p->first < 0 || p->first >= n || p->next < -1 || p->next >= n ||
        p->count < 0 || p->count > n || (p->count ? p->route[0] != p->first : p->next != p->first))
        return 0;
    for (int i = 0; i < p->count; i++) {
        int at = p->route[i];
        if (at < 0 || at >= n || seen[at] || strpbrk(maps[at].path, "\r\n")) return 0;
        seen[at] = 1;
    }
    return p->next < 0 || (!seen[p->next] && !strpbrk(maps[p->next].path, "\r\n"));
}

int maps_campaign_save(const MapEntry *maps, int n, const CampaignProgress *p)
{
    if (!campaign_progress_valid(maps, n, p)) return -1;
    size_t cap = (size_t)(p->count + 2) * (sizeof maps[0].path + 1) + 32;
    char *text = malloc(cap);
    if (!text) return -1;
    size_t used = (size_t)snprintf(text, cap, "OFPCAMPAIGN 1\n%s\n%s\n",
                                   maps[p->first].path, p->next < 0 ? "-" : maps[p->next].path);
    for (int i = 0; i < p->count; i++)
        used += (size_t)snprintf(text + used, cap - used, "%s\n", maps[p->route[i]].path);
    char path[1200];
    campaign_save_path(path, maps[p->first].path);
    int result = campaign_progress_write(path, text);
    free(text);
    return result;
}

static char *campaign_read_line(char **next)
{
    if (!*next || !**next) return NULL;
    char *line = *next, *end = strchr(line, '\n');
    if (!end) { *next = NULL; return line; }
    *end = 0;
    *next = end + 1;
    return line;
}

int maps_campaign_load(const MapEntry *maps, int n, int first, CampaignProgress *out)
{
    if (first < 0 || first >= n || n > MAPS_MAX) return -1;
    char path[1200];
    campaign_save_path(path, maps[first].path);
    char *text = NULL;
    int loaded = campaign_progress_read(path, &text);
    if (loaded) return loaded;
    int result = -1;
    CampaignProgress p = {0};
    char *rest = text, *header = campaign_read_line(&rest), *root = campaign_read_line(&rest);
    char *next = campaign_read_line(&rest);
    if (!header || strcmp(header, "OFPCAMPAIGN 1") || !root || strcmp(root, maps[first].path) || !next) goto done;
    p.first = first;
    p.next = !strcmp(next, "-") ? -1 : maps_find(maps, n, next);
    if (p.next < 0 && strcmp(next, "-")) goto done;
    char *line;
    while ((line = campaign_read_line(&rest))) {
        if (p.count >= MAPS_MAX || (p.route[p.count] = maps_find(maps, n, line)) < 0) goto done;
        p.count++;
    }
    if (!campaign_progress_valid(maps, n, &p)) goto done;
    *out = p;
    result = 0;
done:
    free(text);
    return result;
}
