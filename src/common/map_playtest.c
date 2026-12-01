/* SPDX-License-Identifier: MIT */
#include "common/map_playtest.h"
#include "common/map_edit.h"
#include "common/map_report_html.h"
#include "common/mapcheck.h"
#include "common/sha256.h"
#include "core/match.h"
#include <stdlib.h>
#include <string.h>
struct MapPlaytest {
    Game *game;
    Map initial;
    MapCheck check;
    MapCheckJob *validation;
    MapPlaytestStats stats;
    char *snapshot;
    unsigned seconds, started, tick;
    int running, done;
    int players;
    char name[64];
    unsigned born[MAX_TANKS], stalled[MAX_TANKS];
    uint8_t alive[MAX_TANKS];
    fx anchor_x[MAX_TANKS], anchor_y[MAX_TANKS];
    uint16_t deaths[MAP_H][MAP_W], early[MAP_H][MAP_W], stationary[MAP_H][MAP_W];
};
/* Legacy maps advertise modes in metadata; the core only stores custom-map modes. */
int map_playtest_mode(const Map *map, const char *snapshot) {
    if (map->custom_bases)
        return map->mode;
    if (map->has_extras) {
        unsigned extras = map->extras;
        if (extras & EXTRA_CONQUEST)
            return MAP_MODE_CONQUEST;
        if (extras & EXTRA_HARDPOINT)
            return MAP_MODE_HARDPOINT;
        if (extras & EXTRA_KILLCONF)
            return MAP_MODE_KILLCONF;
        if (extras & EXTRA_ANNIHILATION)
            return MAP_MODE_ANNIHILATION;
        if (extras & EXTRA_WARLORD)
            return MAP_MODE_WARLORD;
        if (extras & EXTRA_TDM)
            return MAP_MODE_TDM;
        return MAP_MODE_FLAG;
    }
    for (const char *line = snapshot; line && *line;) {
        if (!strncmp(line, "tiles", 5))
            break;
        if (!strncmp(line, "modes=", 6)) {
            char mode[24];
            size_t n = strcspn(line + 6, ",\r\n");
            if (n < sizeof mode) {
                memcpy(mode, line + 6, n);
                mode[n] = 0;
                int id = map_mode_from_name(mode);
                if (id >= 0)
                    return id;
            }
        }
        line = strchr(line, '\n');
        if (line)
            line++;
    }
    return map->arena ? MAP_MODE_TDM : map->num_points ? MAP_MODE_CONQUEST : MAP_MODE_FLAG;
}
static int start_match(MapPlaytest *t) {
    MatchSetup s = {0};
    s.seed = 77u + (t->started / 2) * 7919u;
    s.versus = 1;
    s.players = (uint8_t)t->players;
    s.camp_garages = 4;
    s.time_limit = (uint16_t)t->seconds;
    s.lives = MATCH_UNLIMITED_LIVES;
    s.ai_level = AI_NORMAL;
    s.bot_commands = 1;
    static const uint8_t extras[MAP_MODE_COUNT] = {
        0, 0, EXTRA_CONQUEST, EXTRA_TDM, EXTRA_ANNIHILATION, EXTRA_WARLORD, EXTRA_HARDPOINT, EXTRA_KILLCONF};
    s.extras = extras[t->stats.mode];
    for (int i = 0; i < t->players; i++) {
        s.cls[i] = (uint8_t)(i / 2 % 3);
        s.team[i] = (uint8_t)((i & 1) ^ (t->started & 1));
        s.steer[i] = STEER_TANK;
        s.bot[i] = AI_NORMAL;
    }
    if (match_start(t->game, &s, t->snapshot)) {
        t->stats.failed = 1;
        strcpy(t->stats.error, "This map cannot start the requested bot roster.");
        t->done = 1;
        return -1;
    }
    t->started++;
    t->tick = 0;
    t->running = 1;
    memset(t->alive, 0, sizeof t->alive);
    memset(t->stalled, 0, sizeof t->stalled);
    return 0;
}
MapPlaytest *map_playtest_begin(const char *snapshot, unsigned pairs, unsigned seconds) {
    if (!snapshot || pairs < 1 || pairs > 25 || seconds < 1 || seconds > 300 || strlen(snapshot) > 200000)
        return NULL;
    MapPlaytest *t = calloc(1, sizeof *t);
    if (!t)
        return NULL;
    t->game = calloc(1, sizeof *t->game);
    t->snapshot = malloc(strlen(snapshot) + 1);
    if (!t->game || !t->snapshot) {
        map_playtest_free(t);
        return NULL;
    }
    strcpy(t->snapshot, snapshot);
    t->seconds = seconds;
    t->stats.total = pairs * 2;
    uint8_t hash[32];
    sha256(snapshot, strlen(snapshot), hash);
    for (int i = 0; i < 32; i++)
        snprintf(t->stats.sha256 + i * 2, 3, "%02x", hash[i]);
    Biome biome;
    if (mapfile_load(&t->initial, t->game->bases, &biome, t->name, sizeof t->name, snapshot, 77)) {
        map_playtest_free(t);
        return NULL;
    }
    t->players = t->initial.players ? t->initial.players : 2;
    if (t->players < 2 || t->players > MATCH_PLAYERS || (t->players & 1)) {
        map_playtest_free(t);
        return NULL;
    }
    t->stats.mode = map_playtest_mode(&t->initial, snapshot);
    if (t->stats.mode == MAP_MODE_ANNIHILATION || t->stats.mode == MAP_MODE_WARLORD) {
        t->stats.failed = 1;
        strcpy(t->stats.error, "Paired bot tests require a team mode.");
        t->done = 1;
        return t;
    }
    if (start_match(t)) {
        return t;
    }
    t->validation = map_check_begin(t->game, &t->check, t->stats.mode);
    if (!t->validation) {
        t->stats.failed = 1;
        strcpy(t->stats.error, "Not enough memory to validate this map.");
        t->done = 1;
    }
    return t;
}
#ifdef __amigaos__
static InputBits bounded_bot(void *unused, Game *g, int tank) {
    (void)unused;
    return ai_think_local(g, tank, 256);
}
#endif
int map_playtest_step(MapPlaytest *t, unsigned ticks) {
    if (!t || t->done)
        return 1;
    if (t->validation) {
        if (map_check_step(t->validation, 256)) {
            map_check_cancel(t->validation);
            t->validation = NULL;
            if (t->check.errors) {
                t->stats.failed = 1;
                strcpy(t->stats.error, "Fix the map's blocked starts or unreachable objectives first.");
                t->done = 1;
            }
        }
        return t->done;
    }
    while (ticks-- && !t->done) {
        if (!t->running && start_match(t))
            break;
        Game *g = t->game;
        InputBits inputs[MAX_TANKS] = {0};
        uint8_t was[MAX_TANKS];
        int px[MAX_TANKS], py[MAX_TANKS];
        for (int i = 0; i < g->num_tanks; i++) {
            Tank *v = &g->tanks[i];
            was[i] = (uint8_t)(v->active && !v->out && !v->respawn && v->armor);
            px[i] = (int)(v->x / FX(TILE_SIZE));
            py[i] = (int)(v->y / FX(TILE_SIZE));
            if (was[i] && !t->alive[i]) {
                t->born[i] = t->tick;
                t->anchor_x[i] = v->x;
                t->anchor_y[i] = v->y;
            }
            t->alive[i] = was[i];
        }
#ifdef __amigaos__
        game_tick_controlled(g, inputs, bounded_bot, NULL);
#else
        game_tick_controlled(g, inputs, NULL, NULL);
#endif
        t->tick++;
        for (int i = 0; i < g->num_tanks; i++) {
            Tank *v = &g->tanks[i];
            int alive = v->active && !v->out && !v->respawn && v->armor;
            int team = v->team > 1 ? 0 : v->team;
            if (was[i] && !alive) {
                t->stats.deaths[team]++;
                int x = px[i], y = py[i], early = t->tick - t->born[i] <= 10 * TICK_RATE;
                if (early)
                    t->stats.early[team]++;
                if (x >= 0 && y >= 0 && x < g->map.w && y < g->map.h) {
                    if (t->deaths[y][x] < 65535)
                        t->deaths[y][x]++;
                    if (early && t->early[y][x] < 65535)
                        t->early[y][x]++;
                }
                t->stalled[i] = 0;
            }
            if (alive) {
                if (abs(v->x - t->anchor_x[i]) >= FX(TILE_SIZE) ||
                    abs(v->y - t->anchor_y[i]) >= FX(TILE_SIZE)) {
                    t->anchor_x[i] = v->x;
                    t->anchor_y[i] = v->y;
                    t->stalled[i] = 0;
                } else if (inputs[i] & (IN_UP | IN_DOWN)) {
                    if (t->stalled[i] < 8 * TICK_RATE && ++t->stalled[i] == 8 * TICK_RATE) {
                        t->stats.stationary[team]++;
                        int x = (int)(v->x / FX(TILE_SIZE)), y = (int)(v->y / FX(TILE_SIZE));
                        if (x >= 0 && y >= 0 && x < g->map.w && y < g->map.h && t->stationary[y][x] < 65535)
                            t->stationary[y][x]++;
                    }
                } else
                    t->stalled[i] = 0;
            }
            t->alive[i] = (uint8_t)alive;
        }
        if (g->winner >= 0 || g->time_up || t->tick >= t->seconds * TICK_RATE) {
            if (g->winner >= 0 && g->winner < 2)
                t->stats.wins[g->winner]++;
            else
                t->stats.draws++;
            for (int i = 0; i < g->num_tanks; i++) {
                Tank *v = &g->tanks[i];
                if (v->team < 2) {
                    t->stats.captures[v->team] += v->flags_captured + v->cp_captures;
                    t->stats.objective_ticks[v->team] += v->objective_ticks;
                }
            }
            t->stats.completed++;
            t->running = 0;
            if (t->stats.completed == t->stats.total)
                t->done = 1;
        }
    }
    if (t->done) {
        free(t->game);
        t->game = NULL;
    }
    return t->done;
}
void map_playtest_stats(const MapPlaytest *t, MapPlaytestStats *out) {
    memset(out, 0, sizeof *out);
    if (t) {
        *out = t->stats;
        out->done = t->done;
    }
}
void map_playtest_cancel(MapPlaytest *t) {
    if (t && !t->done) {
        t->done = 1;
        t->stats.cancelled = 1;
        free(t->game);
        t->game = NULL;
        map_check_cancel(t->validation);
        t->validation = NULL;
    }
}
void map_playtest_free(MapPlaytest *t) {
    if (t) {
        map_check_cancel(t->validation);
        free(t->game);
        free(t->snapshot);
        free(t);
    }
}
static void quoted(FILE *out, const char *s) {
    fputc('"', out);
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '"' || c == '\\')
            fprintf(out, "\\%c", c);
        else if (c < 32 || c == '<' || c == '>' || c == '&')
            fprintf(out, "\\u%04x", c);
        else
            fputc(c, out);
    }
    fputc('"', out);
}
static int report_object(const MapPlaytest *t, FILE *out, const char *prefix) {
    if (!t || !out)
        return -1;
    const Map *m = &t->initial;
    const MapPlaytestStats *s = &t->stats;
    fputs("{\"mode\":", out);
    quoted(out, map_mode_names[s->mode]);
    fputs(",\"name\":", out);
    char title[100];
    snprintf(title, sizeof title, "%s%s", prefix ? prefix : "", t->name);
    quoted(out, title);
    fprintf(out, ",\"sha256\":\"%s\",\"width\":%d,\"height\":%d,\"arena\":%s,\"samples\":0,\"warnings\":[",
            s->sha256, m->w, m->h, m->arena ? "true" : "false");
    quoted(out, "Synthetic bot test of this exact snapshot. Results are review hints, not proof of balance; "
                "stationary episodes are not confirmed stuck bots.");
    if (s->cancelled)
        fputs(",\"Cancelled: wins and objectives cover completed matches; deaths and stationary episodes "
              "include the unfinished match.\"",
              out);
#ifdef __amigaos__
    fputs(",\"Amiga bounded normal AI (256 route nodes per bot tick).\"", out);
#endif
    fprintf(out,
            "],\"playtest\":{\"completed\":%u,\"total\":%u,\"wins\":[%u,%u],\"draws\":%u,\"deaths\":[%u,%u],"
            "\"early\":[%u,%u],\"stationary\":[%u,%u],\"captures\":[%u,%u],\"objective_ticks\":[%u,%u],"
            "\"seconds\":%u},\"routes\":[",
            s->completed, s->total, s->wins[0], s->wins[1], s->draws, s->deaths[0], s->deaths[1], s->early[0],
            s->early[1], s->stationary[0], s->stationary[1], s->captures[0], s->captures[1],
            (unsigned)s->objective_ticks[0], (unsigned)s->objective_ticks[1], t->seconds);
    for (int y = 0; y < m->h; y++) {
        if (y)
            fputc(',', out);
        fputc('"', out);
        for (int x = 0; x < m->w; x++)
            fputc("0123456789abcdef"[t->check.route[y][x] & 15], out);
        fputc('"', out);
    }
    fputs("],\"blocked\":[", out);
    for (int y = 0; y < m->h; y++) {
        if (y)
            fputc(',', out);
        fputc('"', out);
        for (int x = 0; x < m->w; x++)
            fputc(tile_info[m->type[y][x]].flags & TF_SOLID ? '1' : '0', out);
        fputc('"', out);
    }
    fputs("],\"objectives\":[", out);
    int comma = 0;
    for (int team = 0; team < 2; team++)
        for (int i = 0; i < t->check.metric_count[team]; i++) {
            const MapRouteMetric *v = &t->check.metrics[team][i];
            fprintf(
                out,
                "%s{\"team\":%d,\"kind\":\"%s\",\"source\":%d,\"x\":%d,\"y\":%d,\"tiles\":%d,\"breach\":%s}",
                comma++ ? "," : "", team, v->kind, v->source, v->x, v->y, v->distance,
                v->breach ? "true" : "false");
        }
    fputs("],\"issues\":[", out);
    for (int i = 0; i < t->check.count; i++) {
        if (i)
            fputc(',', out);
        quoted(out, t->check.issues[i].text);
    }
    if (s->failed) {
        if (t->check.count)
            fputc(',', out);
        quoted(out, s->error);
    }
    fputs("],\"deaths\":[", out);
    comma = 0;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            if (t->deaths[y][x])
                fprintf(out, "%s{\"x\":%d,\"y\":%d,\"count\":%u,\"early_count\":%u}", comma++ ? "," : "", x,
                        y, t->deaths[y][x], t->early[y][x]);
    fputs("],\"stationary\":[", out);
    comma = 0;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            if (t->stationary[y][x])
                fprintf(out, "%s{\"x\":%d,\"y\":%d,\"count\":%u}", comma++ ? "," : "", x, y,
                        t->stationary[y][x]);
    fputs("]}", out);
    return ferror(out) ? -1 : 0;
}

int map_playtest_json(const MapPlaytest *t, FILE *out) {
    if (!t || !out)
        return -1;
    fputc('[', out);
    if (report_object(t, out, NULL))
        return -1;
    fputc(']', out);
    return ferror(out) ? -1 : 0;
}
unsigned map_playtest_heat(const MapPlaytest *t, int kind, int x, int y) {
    if (!t || x < 0 || y < 0 || x >= t->initial.w || y >= t->initial.h)
        return 0;
    return kind == MAP_HEAT_DEATHS       ? t->deaths[y][x]
           : kind == MAP_HEAT_EARLY      ? t->early[y][x]
           : kind == MAP_HEAT_STATIONARY ? t->stationary[y][x]
                                         : 0;
}
const Map *map_playtest_map(const MapPlaytest *t) { return t ? &t->initial : NULL; }
int map_playtest_matches(const MapPlaytest *t, const char *snapshot) {
    if (!t || !snapshot)
        return 0;
    uint8_t hash[32];
    char hex[65];
    sha256(snapshot, strlen(snapshot), hash);
    for (int i = 0; i < 32; i++)
        snprintf(hex + i * 2, 3, "%02x", hash[i]);
    return !strcmp(hex, t->stats.sha256);
}
int map_playtest_comparable(const MapPlaytest *a, const MapPlaytest *b) {
    return a && b && a->done && b->done && !a->stats.failed && !b->stats.failed && !a->stats.cancelled &&
           !b->stats.cancelled && a->stats.completed == a->stats.total &&
           b->stats.completed == b->stats.total && a->stats.total == b->stats.total &&
           a->seconds == b->seconds && a->players == b->players && a->stats.mode == b->stats.mode;
}
static int report_html(const MapPlaytest *t, const MapPlaytest *baseline, FILE *out) {
    if (!t || !out)
        return -1;
    for (unsigned i = 0; OFP_MAP_REPORT_HTML[i]; i++) {
        const char *line = OFP_MAP_REPORT_HTML[i], *marker = strstr(line, "__DATA__");
        if (marker) {
            size_t n = (size_t)(marker - line);
            if (fwrite(line, 1, n, out) != n)
                return -1;
            fputc('[', out);
            if (baseline) {
                if (report_object(baseline, out, "A: "))
                    return -1;
                fputc(',', out);
            }
            if (report_object(t, out, baseline ? "B: " : NULL))
                return -1;
            fputc(']', out);
            fputs(marker + 8, out);
        } else
            fputs(line, out);
    }
    return ferror(out) ? -1 : 0;
}
int map_playtest_html(const MapPlaytest *t, FILE *out) { return report_html(t, NULL, out); }
int map_playtest_compare_html(const MapPlaytest *a, const MapPlaytest *b, FILE *out) {
    if (!map_playtest_comparable(a, b))
        return -1;
    return report_html(b, a, out);
}

static unsigned isqrt_u(unsigned v)
{
    unsigned r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

void map_balance_lines(const MapPlaytestStats *st, const MapCheck *check, char verdict[48], char routes[48])
{
    unsigned decided = st ? st->wins[0] + st->wins[1] : 0;
    verdict[0] = routes[0] = 0;
    if (!st || !st->completed)
        snprintf(verdict, 48, "BALANCE: NO PLAYTEST YET");
    else if (decided < 10)
        snprintf(verdict, 48, "BALANCE: TOO FEW DECIDED MATCHES (%u)", decided);
    else {
        unsigned camp = (st->wins[0] * 100 + decided / 2) / decided, margin = (98 + isqrt_u(decided) / 2) / isqrt_u(decided);
        unsigned lead = camp >= 50 ? camp - 50 : 50 - camp;
        char line[96];
        if (lead <= margin)
            snprintf(line, sizeof line, "BALANCE: EVEN - CAMP WON %u%% OF %u", camp, decided);
        else
            snprintf(line, sizeof line, "BALANCE: %s FAVOURED - %u%% OF %u", camp > 50 ? "CAMP" : "FORTRESS",
                     camp > 50 ? camp : (st->wins[1] * 100 + decided / 2) / decided, decided);
        snprintf(verdict, 48, "%.47s", line);
    }
    if (check && check->metric_count[0] > 0 && check->metric_count[1] > 0) {
        long sum[2] = {0, 0};
        int team, i;
        for (team = 0; team < 2; team++)
            for (i = 0; i < check->metric_count[team] && i < MAP_ROUTE_METRICS; i++) sum[team] += check->metrics[team][i].distance;
        {   /* the mean route length each side drives to its objectives */
            long a = sum[0] * check->metric_count[1], b = sum[1] * check->metric_count[0];   /* (means, cross-multiplied) */
            long longer = a > b ? a : b, diff = a > b ? a - b : b - a;
            int pct = longer ? (int)((diff * 100 + longer / 2) / longer) : 0;
            if (pct < 10) snprintf(routes, 48, "ROUTES EVEN - %d%% APART", pct);
            else snprintf(routes, 48, "%s ROUTES %d%% SHORTER", a < b ? "CAMP" : "FORTRESS", pct);
        }
    }
}

int map_route_exposure(const Map *m, const MapCheck *check, MapRouteExposure out[2])
{
    static MapCoverage cover;
    int side, x, y, any = 0;
    memset(out, 0, 2 * sizeof out[0]);
    for (side = 0; side < 2; side++) {
        unsigned use = (1u << side) | (1u << (side + 2));   /* (its routes, and those through walls it must breach) */
        map_coverage(m, side ? TEAM_ENEMY : TEAM_PLAYER, &cover);
        for (y = 1; y < m->h - 1; y++)
            for (x = 1; x < m->w - 1; x++) {
                int t;
                if (!(check->route[y][x] & use)) continue;
                t = m->type[y][x];
                out[side].tiles++;
                if (cover.lanes[y][x]) out[side].fire++;
                if (cover.lanes[y][x] > out[side].most) out[side].most = cover.lanes[y][x];
                out[side].fords += t == TILE_SHALLOW;
                out[side].bridges += t == TILE_BRIDGE;
                out[side].brink += t != TILE_BRIDGE && (map_water_depth(m->type[y - 1][x]) == 2 || map_water_depth(m->type[y + 1][x]) == 2 ||
                                                        map_water_depth(m->type[y][x - 1]) == 2 || map_water_depth(m->type[y][x + 1]) == 2);
            }
        any |= out[side].tiles > 0;
    }
    return any;
}

void map_exposure_lines(const MapRouteExposure ex[2], char fire[48], char water[48])
{
    int a = ex[0].fire, b = ex[1].fire, worse = a > b ? a : b, better = a > b ? b : a;
    char line[96];
    if (!a && !b) snprintf(line, sizeof line, "NO GUNS FIRE ON EITHER SIDE'S ROUTES");
    else if (worse >= 8 && worse >= 2 * better)
        snprintf(line, sizeof line, "UNDER FIRE: %s ROUTES %d TILES VS %d", a > b ? "CAMP" : "FORTRESS", worse, better);
    else snprintf(line, sizeof line, "UNDER FIRE: CAMP %d / FORTRESS %d TILES", a, b);
    snprintf(fire, 48, "%.47s", line);
    if (!ex[0].fords && !ex[1].fords && !ex[0].bridges && !ex[1].bridges)
        snprintf(water, 48, "NO FORDS OR BRIDGES ON THE ROUTES");
    else {
        snprintf(line, sizeof line, "FORDS %d/%d  BRIDGES %d/%d (CAMP/FORT)", ex[0].fords, ex[1].fords, ex[0].bridges, ex[1].bridges);
        snprintf(water, 48, "%.47s", line);
    }
}
