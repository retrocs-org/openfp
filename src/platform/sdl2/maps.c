/* SPDX-License-Identifier: MIT */
#include "platform/sdl2/maps.h"
#include "common/atomic_file.h"
#include "core/world.h"
#include "core/match.h"
#include "platform/sdl2/pref_path.h"
#include "platform/sdl2/theme.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

const char *maps_user_dir(void)
{
    static char dir[1024];
    if (!dir[0]) {
        char *pref = ofp_pref_path();
#ifdef _WIN32
        snprintf(dir, sizeof dir, "%smaps\\", pref ? pref : ".\\");
        _mkdir(dir);
#else
        snprintf(dir, sizeof dir, "%smaps/", pref ? pref : "./");
        mkdir(dir, 0755);
#endif
        SDL_free(pref);
    }
    return dir;
}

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

const char *maps_editor_dir(void) {
    static char dir[1100];
    if (!dir[0]) {
        snprintf(dir, sizeof dir, "%seditor/", maps_user_dir());
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
    }
    return dir;
}
int maps_write(const char *path, const char *text) {
    AtomicFile file;
    FILE *f = atomic_file_open(&file, path);
    if (!f)
        return -1;
    size_t n = strlen(text);
    if (fwrite(text, 1, n, f) != n) {
        atomic_file_abort(&file);
        return -1;
    }
    return atomic_file_commit(&file);
}

/* the name= and biome= lines near the top of a map file */
/* the modes a map's made for: "flag", "conquest", "annihilation", "deathmatch", "warlord" (bits as LOCAL GAME's modes) */
static int mode_bits(const char *v)
{
    int m = 0;
    if (strstr(v, "flag")) m |= 1;
    if (strstr(v, "conquest")) m |= 2;
    if (strstr(v, "annihilation")) m |= 4;
    if (strstr(v, "deathmatch")) m |= 8;
    if (strstr(v, "warlord")) m |= 16;
    if (strstr(v, "killconfirmed")) m |= 8;              /* (kill confirmed: team deathmatch's arenas) */
    if (strstr(v, "hardpoint")) m |= 2;                  /* (hardpoint: conquest's points) */
    return m;
}

static int read_modes;                      /* (read_name's: the modes it saw, or -1) */
static int read_arena, read_spawns, read_players, read_size, read_custom;

static void read_name(const char *path, char *name, size_t cap, int *biome, int *tod, int *weather, int *extras)
{
    char line[256];
    FILE *f = fopen(path, "rb");
    int k;
    const char *base = strrchr(path, '/');
    snprintf(name, cap, "%.63s", base ? base + 1 : path);
    if (!f) return;
    *biome = 0;
    *tod = TIME_DAY;
    *weather = *extras = -1;
    read_modes = -1; read_arena = 0; read_spawns = 0; read_players = 0; read_size = SIZE_LARGE; read_custom = 0;
    for (k = 0; k < 128 && fgets(line, sizeof line, f); k++) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (!strncmp(line, "name=", 5)) snprintf(name, cap, "%.63s", line + 5);
        if (!strncmp(line, "biome=", 6)) *biome = (int)biome_from_name(line + 6);
        if (!strncmp(line, "time=", 5)) *tod = time_from_name(line + 5);
        if (!strncmp(line, "weather=", 8)) *weather = weather_from_name(line + 8);
        if (!strncmp(line, "extras=", 7)) *extras = (strstr(line + 7, "pickups") ? 1 : 0) | (strstr(line + 7, "hill") ? 2 : 0);
        if (!strncmp(line, "modes=", 6)) read_modes = mode_bits(line + 6);
        if (!strcmp(line, "bases=custom")) read_custom = 1;
        if (!strncmp(line, "arena=yes", 9)) read_arena = 1;
        if (!strncmp(line, "players=", 8)) read_players = atoi(line + 8);
        if (!strncmp(line, "size=", 5)) {                /* (its size: small, medium, large, huge) */
            int z;
            for (z = 0; z < MAP_SIZES; z++) if (!strncmp(line + 5, map_size_name[z], strlen(map_size_name[z]))) read_size = z;
        }
        if (!strncmp(line, "spawns=", 7)) { const char *q = line + 7; read_spawns = 0; while (*q) { if (*q == ',') read_spawns++; q++; } }
        if (!strcmp(line, "tiles")) break;
    }
    fclose(f);
}

static void add(MapEntry *out, int *n, int max, const char *dir, const char *file, int user)
{
    size_t len = strlen(file);
    int i;
    if (*n >= max || len < 8 || strcmp(file + len - 7, ".ofpmap")) return;
    snprintf(out[*n].path, sizeof out[*n].path, "%s%s", dir, file);
    read_name(out[*n].path, out[*n].name, sizeof out[*n].name, &out[*n].biome, &out[*n].time,
              &out[*n].weather, &out[*n].extras);
    /* (no modes= line: with camps, every mode but every-tank-for-itself; an arena, that one only) */
    out[*n].modes = read_modes >= 0 ? read_modes : read_arena ? 4 : 1 | 2 | 8 | 16;
    out[*n].room = read_arena && read_spawns ? (read_spawns > 8 ? 8 : read_spawns) : 8;   /* (camps: 4 a side) */
    if (read_players >= 2 && read_players < out[*n].room) out[*n].room = read_players;   /* (made for fewer) */
    out[*n].size = read_size;
    out[*n].custom = read_custom;
    out[*n].user = user;
    out[*n].original = strstr(dir, "/maps/classic/") != NULL;
    for (i = 0; i < *n; i++)                          /* imported twice (tool and game): list it once */
        if (!strcmp(out[i].name, out[*n].name) && !strncmp(out[i].name, "Original", 8)) return;
    (*n)++;
}

static void scan_dir(MapEntry *out, int *n, int max, const char *dir, int user)
{
    int first = *n, i, j;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    char pat[1100];
    HANDLE h;
    snprintf(pat, sizeof pat, "%s*.ofpmap", dir);
    h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do add(out, n, max, dir, fd.cFileName, user); while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir);
    struct dirent *e;
    if (d) {
        while ((e = readdir(d)) != NULL) add(out, n, max, dir, e->d_name, user);
        closedir(d);
    }
#endif
    for (i = first + 1; i < *n; i++)                 /* by name within each folder */
        for (j = i; j > first && strcmp(out[j - 1].name, out[j].name) > 0; j--) {
            MapEntry t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
        }
}

int maps_scan(MapEntry *out, int max)
{
    char dir[1100];
    int n = 0;
    snprintf(dir, sizeof dir, "%.1000s/maps/", theme_data_dir());
    scan_dir(out, &n, max, dir, 0);
    snprintf(dir, sizeof dir, "%.1000s/maps/classic/", theme_data_dir());
    scan_dir(out, &n, max, dir, 0);
    scan_dir(out, &n, max, maps_user_dir(), 1);
    {   /* and maps downloaded from the web site's gallery */
        const char *home = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");   /* (Windows: USERPROFILE) */
        if (home) {
            snprintf(dir, sizeof dir, "%.1000s/Downloads/", home);
            scan_dir(out, &n, max, dir, 0);
        }
    }
    return n;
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

static int campaign_check_mission(CampaignCheck *check, int index)
{
    const MapEntry *maps = check->maps;
    if (check->seen[index] == 2) return 0;
    if (check->seen[index] == 1) {
        snprintf(check->error, 96, "CAMPAIGN LOOP AT %.55s", maps[index].name);
        return -1;
    }
    check->seen[index] = 1;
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
    MapDetails details = check->game->map.details;
    if (!details.description[strspn(details.description, " \t")]) check->empty++;
    int trigger;
    const char *objective = map_campaign_objective(&details, &trigger);
    if (details.next_objective[0] && (!objective || trigger > check->game->map.num_triggers)) {
        snprintf(check->error, 96, "%.48s: INVALID OBJECTIVE TRIGGER", maps[index].name);
        return -1;
    }
    if (objective && !campaign_objective_reachable(&check->game->map, trigger)) {
        snprintf(check->error, 96, "%.48s: OBJECTIVE BRANCH CANNOT BE REACHED", maps[index].name);
        return -1;
    }
    const char *links[] = {details.next_map, details.next_loss, objective};
    const char *labels[] = {"WIN", "LOSS", "OBJECTIVE"};
    for (int i = 0; i < 3; i++) {
        if (!links[i] || !links[i][0]) continue;
        int next = maps_campaign_next(maps, check->n, index, links[i]);
        if (next < 0) {
            const char *reason = next == CAMPAIGN_AMBIGUOUS ? "AMBIGUOUS" :
                                 next == CAMPAIGN_BAD_LINK ? "INVALID" : "MISSING";
            snprintf(check->error, 96, "%.28s: %s %s LINK %.32s", maps[index].name, reason, labels[i], links[i]);
            return -1;
        }
        if (campaign_check_mission(check, next)) return -1;
    }
    check->seen[index] = 2;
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
    int result = campaign_check_mission(&check, first);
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
    int result = maps_write(path, text);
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
    char *text = maps_read(path);
    if (!text) {
        FILE *f = fopen(path, "rb");
        if (!f) return 1;
        fclose(f);
        return -1;
    }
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
