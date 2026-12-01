/* SPDX-License-Identifier: MIT */
#include "common/mapcheck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int map_issue_has_location(const Map *m, const MapIssue *i) {
    return i->x > 0 && i->x < m->w - 1 && i->y > 0 && i->y < m->h - 1;
}
typedef struct {
    int x, y;
} Tile;
typedef struct {
    Tile tile;
    int team, index;
} Home;
typedef struct {
    Tile tile;
    const char *kind;
    int radius, metric, open, flag;
} Goal;
struct MapCheckJob {
    Map map;
    Base bases[2];
    MapCheck *out;
    MapBridgeReport *bridge;
    Home home[8];
    Tile flag[2];
    int bunker[2], count[2];
    int homes, current, mode, phase, breach, head, tail, goal, goals, walking, steps, complete;
    Tile walk;
    Goal target[MAP_ROUTE_METRICS];
    int16_t cp_x[MAX_CP], cp_y[MAX_CP];
    int cps;
    uint16_t queue[MAP_W * MAP_H];
    uint8_t from[MAP_H][MAP_W];
    unsigned visited;
};
static const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
static int inside(const Map *m, Tile t) { return t.x > 0 && t.y > 0 && t.x < m->w - 1 && t.y < m->h - 1; }
static int passable(const Map *m, Tile t, int team, int breach) {
    if (!inside(m, t))
        return 0;
    int type = m->type[t.y][t.x];
    if (type >= TILE_COUNT)
        return 0;
    if (!(tile_info[type].flags & TF_SOLID))
        return 1;
    int sid = m->sid[t.y][t.x];
    if (sid) {
        if (sid > m->num_st)
            return 0;
        const Structure *s = &m->st[sid - 1];
        if (s->type <= ST_NONE || s->type >= ST_TYPE_COUNT)
            return 0;
        const StructInfo *f = &struct_info[s->type];
        if ((f->flags & SF_GATE) && s->team == team)
            return 1;
        return breach && s->hp && !(f->flags & SF_INDESTRUCTIBLE);
    }
    return breach && m->hp[t.y][t.x] > 0;
}
static void issue(MapCheck *c, int error, Tile t, const char *text) {
    int at = error ? c->errors : c->count;
    if (at >= MAP_CHECK_MAX)
        return;
    if (c->count < MAP_CHECK_MAX)
        c->count++;
    memmove(c->issues + at + 1, c->issues + at, (size_t)(c->count - at - 1) * sizeof c->issues[0]);
    if (error)
        c->errors++;
    snprintf(c->issues[at].text, 40, "%s", text);
    c->issues[at].x = (int16_t)t.x;
    c->issues[at].y = (int16_t)t.y;
}
static void goal_add(MapCheckJob *j, Tile t, const char *kind, int radius, int flag) {
    if (j->goals >= MAP_ROUTE_METRICS)
        return;
    Home *h = &j->home[j->current];
    int n = j->out->metric_count[h->team];
    if (n >= MAP_ROUTE_METRICS)
        return;
    j->target[j->goals++] = (Goal){t, kind, radius, n, 0, flag};
    MapRouteMetric *m = &j->out->metrics[h->team][n];
    snprintf(m->kind, sizeof m->kind, "%s", kind);
    m->x = (int16_t)t.x;
    m->y = (int16_t)t.y;
    m->from_x = (int16_t)h->tile.x;
    m->from_y = (int16_t)h->tile.y;
    m->source = h->index;
    m->distance = -1;
    j->out->metric_count[h->team]++;
}
static void flood_start(MapCheckJob *j) {
    memset(j->from, 0, sizeof j->from);
    j->head = j->tail = 0;
    j->goal = 0;
    j->walking = 0;
    Home *h = &j->home[j->current];
    if (passable(&j->map, h->tile, h->team, j->breach)) {
        j->from[h->tile.y][h->tile.x] = 5;
        j->queue[j->tail++] = (uint16_t)(h->tile.y * MAP_W + h->tile.x);
    }
    j->phase = 1;
}
static void start_home(MapCheckJob *j) {
    Home *h = &j->home[j->current];
    j->goals = 0;
    j->breach = 0;
    if (j->map.arena) {
        for (int i = 0; i < j->homes; i++)
            if (i != j->current)
                goal_add(j, j->home[i].tile, "SPAWN", 0, 0);
    } else {
        for (int i = 0; i < j->homes; i++)
            if (i != j->current && j->home[i].team == h->team)
                goal_add(j, j->home[i].tile, "GARAGE", 0, 0);
        if (j->mode == MAP_MODE_CONQUEST || j->mode == MAP_MODE_HARDPOINT) {
            for (int i = 0; i < j->cps; i++)
                goal_add(j, (Tile){j->cp_x[i], j->cp_y[i]}, "CHECKPOINT", CP_RADIUS - 1, 0);
        } else if (map_mode_has_flags(j->mode) && j->count[h->team ^ 1])
            goal_add(j, j->flag[h->team ^ 1], "ENEMY FLAG", 0, j->bunker[h->team ^ 1]);
        else
            for (int i = 0; i < j->homes; i++)
                if (j->home[i].team != h->team) {
                    goal_add(j, j->home[i].tile, "ENEMY BASE", 0, 0);
                    break;
                }
    }
    flood_start(j);
}
int map_trigger_problem(const Map *m, int biome, int index, char text[40], int *x, int *y) {
    const MapTrigger *t;
    const char *what = NULL;
    *x = *y = -1;
    text[0] = 0;
    if (index < 0 || index >= m->num_triggers || index >= MAP_TRIGGERS)
        return 0;
    t = &m->triggers[index];
    if ((t->cond == TRIG_ENTER && (t->cval < 1 || t->cval > MAP_ZONES || !m->zones[t->cval - 1].used)) ||
        ((t->act == TRIGA_DESTROY_ZONE || t->act >= TRIGA_ATTACK) &&
         (t->aval < 1 || t->aval > MAP_ZONES || !m->zones[t->aval - 1].used)) ||
        (t->act == TRIGA_PATROL && (t->ax < 1 || t->ax > MAP_ZONES ||
                                   t->ax == t->aval || !m->zones[t->ax - 1].used)))
        what = "ITS ZONE ISN'T SET";
    else if (t->cond == TRIG_AFTER && (t->cval < 1 || t->cval > m->num_triggers || t->cval == index + 1))
        what = "WAITS FOR NO OTHER TRIGGER";
    else if (t->cond == TRIG_DESTROYED) {
        int sid = t->cx < m->w && t->cy < m->h ? m->sid[t->cy][t->cx] : 0;
        *x = t->cx; *y = t->cy;
        if (!sid || (struct_info[m->st[sid - 1].type].flags & SF_INDESTRUCTIBLE))
            what = "NO BUILDING THAT CAN FALL";
    }
    if (!what && t->act == TRIGA_DESTROY) {
        int sid = t->ax < m->w && t->ay < m->h ? m->sid[t->ay][t->ax] : 0;
        *x = t->ax; *y = t->ay;
        if (sid ? (struct_info[m->st[sid - 1].type].flags & SF_INDESTRUCTIBLE) != 0
                : (t->ax < 1 || t->ay < 1 || t->ax >= m->w - 1 || t->ay >= m->h - 1 || !tile_info[m->type[t->ay][t->ax]].hp))
            what = "NOTHING THERE TO DESTROY";
    } else if (!what && t->act == TRIGA_BUILD) {
        const StructInfo *si = &struct_info[trigger_buildable(t->aval) ? t->aval : ST_TOWER];
        *x = t->ax; *y = t->ay;
        if (t->ax < 1 || t->ay < 1 || t->ax + si->w >= m->w || t->ay + si->h >= m->h)
            what = "BUILDS OFF THE MAP";
        else
            for (int yy = t->ay; !what && yy < t->ay + si->h; yy++)
                for (int xx = t->ax; !what && xx < t->ax + si->w; xx++)
                    if (m->sid[yy][xx] || (tile_info[m->type[yy][xx]].flags & TF_SOLID))
                        what = "BUILD SPOT IS BLOCKED";
    } else if (!what && t->act == TRIGA_WEATHER && (biome == BIOME_CLASSIC || !weather_allowed((Biome)biome, t->aval)))
        what = "WEATHER NOT IN THIS WORLD";
    else if (!what && t->act == TRIGA_MESSAGE && !t->text[0])
        what = "HAS NO MESSAGE";
    if (!what)
        return 0;
    snprintf(text, 40, "TRIGGER %d: %.26s", (index + 1) % 100, what);
    return 1;
}
static int deep_near(const Map *m, Tile t, int r) {
    for (int y = t.y - r; y <= t.y + r; y++)
        for (int x = t.x - r; x <= t.x + r; x++)
            if (x > 0 && y > 0 && x < m->w - 1 && y < m->h - 1 && map_water_depth(m->type[y][x]) == 2)
                return 1;
    return 0;
}
/* Water: shallow water or bridges a world won't have, deep water (it sinks tanks) right where they come
 * out of the garage or bring a flag home, broken bridges on a map where they can't be rebuilt. Warnings. */
int map_water_problems(const Map *m, int biome, MapIssue *issues, int max) {
    int n = 0, classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    Tile shallow = {-1, -1}, deep = {-1, -1}, bridge = {-1, -1}, wreck = {-1, -1};
    for (int y = 1; y < m->h - 1; y++)
        for (int x = 1; x < m->w - 1; x++) {
            int t = m->type[y][x];
            if (t == TILE_SHALLOW && shallow.x < 0) shallow = (Tile){x, y};
            if (map_water_depth(t) == 2 && deep.x < 0) deep = (Tile){x, y};
            if (t == TILE_BRIDGE && bridge.x < 0) bridge = (Tile){x, y};
            if (t == TILE_WRECK && wreck.x < 0) wreck = (Tile){x, y};
        }
#define WATER_ISSUE(t, ...) do { if (n < max) { snprintf(issues[n].text, 40, __VA_ARGS__); \
        issues[n].x = (int16_t)(t).x; issues[n].y = (int16_t)(t).y; n++; } } while (0)
    if (shallow.x >= 0 && !map_surface_allowed((Biome)biome, classic, TILE_SHALLOW))
        WATER_ISSUE(shallow, "SHALLOW WATER IS DRY LAND HERE");
    if (bridge.x >= 0 && !map_surface_allowed((Biome)biome, classic, TILE_BRIDGE))
        WATER_ISSUE(bridge, "BRIDGES ARE PLAIN ROAD HERE");
    if (wreck.x >= 0 && m->bridges_fixed && !classic)
        WATER_ISSUE(wreck, "BROKEN BRIDGE CAN'T BE REBUILT");
    if (!classic && deep.x >= 0) {                    /* (deep water sinks tanks: not by the way out) */
        int count[2] = {0, 0};
        for (int i = 0; i < m->num_st; i++) {
            const Structure *s = &m->st[i];
            int team = s->team & 1;
            if (s->type >= ST_TYPE_COUNT || s->x >= m->w || s->y >= m->h || m->sid[s->y][s->x] != i + 1)
                continue;
            if (s->type == ST_GARAGE && s->team <= 1) {
                Tile exit = {s->x + 1, s->y + 3};
                count[team]++;
                if (deep_near(m, exit, 3))
                    WATER_ISSUE(exit, "TEAM %d GARAGE %d: DEEP WATER NEAR", team + 1, count[team]);
            }
            if (s->type == ST_FLAGHOUSE && s->team <= 1 && deep_near(m, ((Tile){s->x + 1, s->y + 1}), 4))
                WATER_ISSUE(((Tile){s->x + 1, s->y + 1}), "TEAM %d FLAG: DEEP WATER NEAR", team + 1);
        }
        for (int i = 0; m->arena && i < m->num_spawns && i < 8; i++)
            if (deep_near(m, ((Tile){m->spawn_tx[i], m->spawn_ty[i]}), 3))
                WATER_ISSUE(((Tile){m->spawn_tx[i], m->spawn_ty[i]}), "SPAWN %d: DEEP WATER NEAR", i + 1);
    }
#undef WATER_ISSUE
    return n;
}
static MapCheckJob *check_begin(const Game *g, MapCheck *out, int legacy_mode, MapBridgeReport *bridge, const Map *terrain) {
    memset(out, 0, sizeof *out);
    MapCheckJob *j = calloc(1, sizeof *j);
    if (!j) {
        issue(out, 1, (Tile){-1, -1}, "NOT ENOUGH MEMORY TO VALIDATE");
        return NULL;
    }
    j->map = terrain ? *terrain : g->map;
    j->bridge = bridge;
    if (bridge)
        for (int y = 1; y < j->map.h - 1; y++)
            for (int x = 1; x < j->map.w - 1; x++)
                if (bridge->deck[y][x])
                    map_set(&j->map, x, y, bridge->repairable ? TILE_WRECK : TILE_WATER);
    memcpy(j->bases, g->bases, sizeof j->bases);
    j->out = out;
    j->mode = j->map.custom_bases ? j->map.mode : legacy_mode;
    j->cps = game_checkpoint_positions(g, j->cp_x, j->cp_y);
    j->flag[0] = j->flag[1] = (Tile){-1, -1};
    for (int i = 0; i < j->map.num_triggers && i < MAP_TRIGGERS; i++) {   /* scripted events: warnings */
        char text[40];
        int tx, ty;
        if (map_trigger_problem(&j->map, g->biome, i, text, &tx, &ty))
            issue(out, 0, (Tile){(int16_t)tx, (int16_t)ty}, text);
    }
    {   /* water: warnings */
        MapIssue water[8];
        int n = map_water_problems(&j->map, g->biome, water, 8);
        for (int i = 0; i < n; i++)
            issue(out, 0, (Tile){water[i].x, water[i].y}, water[i].text);
    }
    if (j->map.arena) {
        if (j->map.num_spawns < 2)
            issue(out, 1, (Tile){-1, -1}, "NEED AT LEAST TWO ARENA SPAWNS");
        for (int i = 0; i < j->map.num_spawns && i < 8; i++) {
            Tile t = {j->map.spawn_tx[i], j->map.spawn_ty[i]};
            int team = t.x + t.y >= j->map.w;
            j->home[j->homes++] = (Home){t, team, i + 1};
            if (!passable(&j->map, t, team, 0))
                issue(out, 1, t, "ARENA SPAWN EXIT BLOCKED");
        }
    } else {
        for (int i = 0; i < j->map.num_st; i++) {
            const Structure *s = &j->map.st[i];
            int team = s->team;
            if (team > 1 || s->type >= ST_TYPE_COUNT || s->x >= j->map.w || s->y >= j->map.h ||
                j->map.sid[s->y][s->x] != i + 1)
                continue;
            if (s->type == ST_GARAGE && j->count[team] < MAX_GARAGES) {
                int index = ++j->count[team];
                Tile t = {s->x + 1, s->y + 3};
                j->home[j->homes++] = (Home){t, team, index};
                if (!passable(&j->map, t, team, 0)) {
                    char text[40];
                    snprintf(text, sizeof text, "TEAM %d GARAGE %d EXIT BLOCKED", team + 1, index);
                    issue(out, 1, t, text);
                }
            }
            if (s->type == ST_FLAGHOUSE && !j->bunker[team] &&
                (j->map.custom_bases || g->bases[team].flag_house == i)) {
                j->flag[team] = (Tile){s->x + 1, s->y + 1};
                j->bunker[team] = 1;
            }
        }
        for (int team = 0; team < 2; team++) {
            if (!j->bunker[team]) {
                const Base *b = &j->bases[team];
                j->flag[team] = (Tile){(b->x0 + b->x1) / 2, b->y0 + 3};
                if (j->map.custom_bases)
                    for (int i = 0; i < j->homes; i++)
                        if (j->home[i].team == team) {
                            j->flag[team] = j->home[i].tile;
                            break;
                        }
            }
            if (!j->count[team] || (j->map.custom_bases && j->count[team] != j->map.players / 2)) {
                char text[40];
                snprintf(text, sizeof text, "TEAM %d: CHECK GARAGE COUNT", team + 1);
                issue(out, 1, j->flag[team], text);
            }
        }
    }
    if (!j->homes)
        j->complete = 1;
    else
        start_home(j);
    return j;
}
MapCheckJob *map_check_begin(const Game *g, MapCheck *out, int legacy_mode)
{
    return check_begin(g, out, legacy_mode, NULL, NULL);
}

static int seen(MapCheckJob *j, Tile t) { return inside(&j->map, t) && j->from[t.y][t.x]; }
static void check_exits(MapCheckJob *j) {
    Home *h = &j->home[j->current];
    if (j->map.arena || j->breach)
        return;
    for (int i = 0; i < j->current; i++)
        if (j->home[i].team == h->team && passable(&j->map, j->home[i].tile, h->team, 0))
            return;
    const Base *b = &j->bases[h->team];
    int count = 0, first = -1, previous = 0;
    if (!inside(&j->map, (Tile){b->x0, b->y0}) || !inside(&j->map, (Tile){b->x1, b->y1}))
        return;
    for (int side = 0; side < 4; side++) {
        int span = side % 2 ? b->y1 - b->y0 : b->x1 - b->x0;
        for (int i = 0; i <= span; i++) {
            Tile p = {side == 0   ? b->x0 + i
                      : side == 1 ? b->x1
                      : side == 2 ? b->x1 - i
                                  : b->x0,
                      side == 0   ? b->y0
                      : side == 1 ? b->y0 + i
                      : side == 2 ? b->y1
                                  : b->y1 - i};
            Tile q = {p.x + (side == 1) - (side == 3), p.y + (side == 2) - (side == 0)};
            int open = seen(j, p) && seen(j, q);
            if (first < 0)
                first = open;
            else
                count += open && !previous;
            previous = open;
        }
    }
    if (count + (first && !previous) == 1)
        issue(j->out, 0, h->tile, h->team ? "TEAM 2 HAS ONE OPEN EXIT" : "TEAM 1 HAS ONE OPEN EXIT");
}
static void finish_goal(MapCheckJob *j, int reached) {
    Goal *t = &j->target[j->goal];
    Home *h = &j->home[j->current];
    MapRouteMetric *m = &j->out->metrics[h->team][t->metric];
    if (reached) {
        m->distance = j->steps;
        m->breach = j->breach;
        t->open = 1;
    }
    if (j->breach && (!reached || !t->flag)) {
        char text[40];
        snprintf(text, sizeof text, "T%d SPAWN%d %s: %s", h->team + 1, h->index, t->kind,
                 reached ? "BREACH" : "NO ROUTE");
        issue(j->out, !reached, t->tile, text);
    }
    j->walking = 0;
    j->goal++;
}
/* Each work unit expands one BFS cell or walks one route tile. Never drain a map in a UI frame. */
int map_check_step(MapCheckJob *j, unsigned budget) {
    if (!j)
        return 1;
    if (!budget)
        budget = 1;
    while (budget-- && !j->complete) {
        Home *h = &j->home[j->current];
        if (j->phase == 1) {
            if (j->head < j->tail) {
                unsigned cell = j->queue[j->head++];
                Tile p = {(int)(cell % MAP_W), (int)(cell / MAP_W)};
                j->visited++;
                if (j->bridge && j->bridge->repairable && !j->breach &&
                    !j->bridge->repair_reached[h->team] && map_water_depth(map_get(&j->map, p.x, p.y)) != 2)
                    for (int d = 0; d < 4; d++)
                        if (j->bridge->deck[p.y + dy[d]][p.x + dx[d]])
                            j->bridge->repair_reached[h->team] = 1;
                for (int d = 0; d < 4; d++) {
                    Tile t = {p.x + dx[d], p.y + dy[d]};
                    if (!passable(&j->map, t, h->team, j->breach) || j->from[t.y][t.x])
                        continue;
                    j->from[t.y][t.x] = (uint8_t)(d + 1);
                    j->queue[j->tail++] = (uint16_t)(t.y * MAP_W + t.x);
                }
                continue;
            }
            check_exits(j);
            j->phase = 2;
            j->goal = 0;
        }
        if (j->goal >= j->goals) {
            int missing = 0;
            for (int i = 0; i < j->goals; i++)
                missing |= !j->target[i].open;
            if (!j->breach && missing) {
                j->breach = 1;
                flood_start(j);
                continue;
            }
            if (++j->current >= j->homes) {
                j->complete = 1;
                break;
            }
            start_home(j);
            continue;
        }
        Goal *t = &j->target[j->goal];
        if (t->open) {
            j->goal++;
            continue;
        }
        if (!j->walking) {
            int best = t->radius * t->radius + 1;
            Tile goal = t->tile;
            for (int y = -t->radius; y <= t->radius; y++)
                for (int x = -t->radius; x <= t->radius; x++) {
                    Tile p = {t->tile.x + x, t->tile.y + y};
                    int d = x * x + y * y;
                    if (d < best && seen(j, p)) {
                        best = d;
                        goal = p;
                    }
                }
            if (best > t->radius * t->radius) {
                if (j->breach)
                    finish_goal(j, 0);
                else
                    j->goal++;
                continue;
            }
            j->walk = goal;
            j->steps = 0;
            j->walking = 1;
        }
        int d = j->from[j->walk.y][j->walk.x] - 1;
        j->out->route[j->walk.y][j->walk.x] |= (uint8_t)(1u << (h->team + (j->breach ? 2 : 0)));
        if (d == 4) {
            finish_goal(j, 1);
            continue;
        }
        if (d < 0 || d >= 4) {
            finish_goal(j, 0);
            continue;
        }
        j->steps++;
        j->walk.x -= dx[d];
        j->walk.y -= dy[d];
    }
    return j->complete;
}
unsigned map_check_visited(const MapCheckJob *j) { return j ? j->visited : 0; }
void map_check_cancel(MapCheckJob *j) { free(j); }
void map_check_playability(const Game *g, MapCheck *out, int legacy_mode) {
    MapCheckJob *j = map_check_begin(g, out, legacy_mode);
    if (j) {
        while (!map_check_step(j, 4096)) {
        }
        map_check_cancel(j);
    }
}


struct MapBridgeJob {
    MapCheckJob *intact, *removed;
    MapCheck before, after;
    MapBridgeReport *report;
};

MapBridgeJob *map_bridge_check_begin(const Game *g, int x, int y, int legacy_mode, MapBridgeReport *report)
{
    const Map *m = &g->map;
    memset(report, 0, sizeof *report);
    if (!inside(m, (Tile){x, y}) || m->type[y][x] != TILE_BRIDGE || m->sid[y][x]) return NULL;
    int mode = m->custom_bases ? m->mode : legacy_mode;
    if (!map_surface_allowed((Biome)g->biome, g->biome == BIOME_CLASSIC ||
                             (m->custom_bases && mode == MAP_MODE_CLASSIC), TILE_BRIDGE))
        return NULL;
    uint16_t *queue = malloc((size_t)MAP_W * MAP_H * sizeof *queue);
    MapBridgeJob *job = calloc(1, sizeof *job);
    if (!queue || !job) { free(queue); free(job); return NULL; }
    int head = 0, tail = 0;
    queue[tail++] = (uint16_t)(y * MAP_W + x);
    report->deck[y][x] = 1;
    while (head < tail) {
        int cell = queue[head++];
        for (int d = 0; d < 4; d++) {
            Tile t = {cell % MAP_W + dx[d], cell / MAP_W + dy[d]};
            if (!inside(m, t) || report->deck[t.y][t.x] || m->type[t.y][t.x] != TILE_BRIDGE ||
                m->sid[t.y][t.x]) continue;
            report->deck[t.y][t.x] = 1;
            queue[tail++] = (uint16_t)(t.y * MAP_W + t.x);
        }
    }
    free(queue);
    report->tiles = tail;
    report->repairable = !m->bridges_fixed;
    job->report = report;
    job->intact = map_check_begin(g, &job->before, legacy_mode);
    job->removed = check_begin(g, &job->after, legacy_mode, report, NULL);
    if (!job->intact || !job->removed) { map_bridge_check_cancel(job); return NULL; }
    return job;
}

int map_bridge_check_step(MapBridgeJob *job, unsigned budget)
{
    if (!job || !job->removed) return 1;
    if (job->intact) {
        if (!map_check_step(job->intact, budget)) return 0;
        map_check_cancel(job->intact);
        job->intact = NULL;
        return 0;
    }
    if (!map_check_step(job->removed, budget)) return 0;
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < job->before.metric_count[side] && i < job->after.metric_count[side]; i++) {
            const MapRouteMetric *old = &job->before.metrics[side][i], *new_route = &job->after.metrics[side][i];
            if (old->distance < 0 || (new_route->distance >= 0 && (old->breach || !new_route->breach))) continue;
            BridgeRouteLoss *loss = &job->report->losses[job->report->count++];
            *loss = (BridgeRouteLoss){*old, (uint8_t)side, (uint8_t)(new_route->distance >= 0)};
        }
    map_check_cancel(job->removed);
    job->removed = NULL;
    return 1;
}

void map_bridge_check_cancel(MapBridgeJob *job)
{
    if (!job) return;
    map_check_cancel(job->intact);
    map_check_cancel(job->removed);
    free(job);
}


struct MapReachJob {
    Map map;
    MapReachability *out;
    uint16_t queue[MAP_W * MAP_H];
    uint8_t seen[MAP_H][MAP_W];
    int head, tail, breach;
};

static void reach_seed(MapReachJob *job)
{
    MapReachability *out = job->out;
    Tile t = {out->x, out->y};
    job->head = job->tail = 0;
    memset(job->seen, 0, sizeof job->seen);
    if (passable(&job->map, t, out->team, job->breach)) {
        job->seen[t.y][t.x] = 1;
        job->queue[job->tail++] = (uint16_t)(t.y * MAP_W + t.x);
    }
}

MapReachJob *map_reach_begin(const Map *m, int x, int y, MapReachability *out)
{
    Tile source = {x, y};
    int team = -1;
    if (!inside(m, source)) return NULL;
    if (m->arena) {
        for (int i = 0; i < m->num_spawns && i < 8; i++)
            if (m->spawn_tx[i] == x && m->spawn_ty[i] == y) team = x + y >= m->w;
    } else {
        for (int i = 0; i < m->num_st; i++) {
            const Structure *s = &m->st[i];
            if (s->type != ST_GARAGE || s->team > 1 || s->x >= m->w || s->y >= m->h ||
                m->sid[s->y][s->x] != i + 1) continue;
            Tile exit = {s->x + 1, s->y + 3};
            if (m->sid[y][x] == i + 1 || (x == exit.x && y == exit.y)) {
                source = exit;
                team = s->team;
                break;
            }
        }
    }
    if (team < 0) return NULL;
    MapReachJob *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    memset(out, 0, sizeof *out);
    out->x = source.x;
    out->y = source.y;
    out->team = team;
    job->map = *m;
    job->out = out;
    reach_seed(job);
    return job;
}

int map_reach_step(MapReachJob *job, unsigned budget)
{
    if (!job) return 1;
    if (!budget) budget = 1;
    while (budget--) {
        if (job->head == job->tail) {
            if (job->breach) return 1;
            job->breach = 1;
            reach_seed(job);
            continue;
        }
        MapReachability *out = job->out;
        int cell = job->queue[job->head++];
        Tile p = {cell % MAP_W, cell / MAP_W};
        if (!out->tiles[p.y][p.x]) {
            out->tiles[p.y][p.x] = (uint8_t)(job->breach + 1);
            if (job->breach) out->breach++;
            else out->open++;
        }
        for (int d = 0; d < 4; d++) {
            Tile t = {p.x + dx[d], p.y + dy[d]};
            if (!passable(&job->map, t, out->team, job->breach) || job->seen[t.y][t.x]) continue;
            job->seen[t.y][t.x] = 1;
            job->queue[job->tail++] = (uint16_t)(t.y * MAP_W + t.x);
        }
    }
    return 0;
}

void map_reach_cancel(MapReachJob *job) { free(job); }


struct MapCrossingJob {
    Game *game;                      /* original starts and objectives */
    Map planned;
    MapCheck baseline, cut, restored;
    MapCheckJob *active;
    MapCrossingWarning *out;
    uint8_t group[MAP_H][MAP_W];
    uint64_t gaps;
    int mode, phase, testing;
    TileType replacement;
};

MapCrossingJob *map_crossing_check_begin(const Game *game, int mode,
                      const uint8_t plan[MAP_H][MAP_W], const uint8_t group[MAP_H][MAP_W],
                      uint64_t gaps, TileType replacement, MapCrossingWarning *warning)
{
    memset(warning, 0, sizeof *warning);
    MapCrossingJob *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    job->game = malloc(sizeof *job->game);
    if (!job->game) { free(job); return NULL; }
    *job->game = *game;
    job->planned = game->map;
    memcpy(job->group, group, sizeof job->group);
    job->out = warning;
    job->mode = mode;
    job->gaps = gaps;
    job->replacement = replacement;
    for (int y = 1; y < game->map.h - 1; y++)
        for (int x = 1; x < game->map.w - 1; x++)
            if (plan[y][x]) map_set(&job->planned, x, y, (TileType)(plan[y][x] - 1));
    job->active = map_check_begin(job->game, &job->baseline, mode);
    if (!job->active) { map_crossing_check_cancel(job); return NULL; }
    return job;
}

static int crossing_lost(const MapCrossingJob *j, int side, int route)
{
    const MapRouteMetric *old = &j->baseline.metrics[side][route];
    return strcmp(old->kind, "GARAGE") && old->distance >= 0 && j->cut.metrics[side][route].distance < 0;
}

static int crossing_next_gap(MapCrossingJob *j)
{
    if (!j->out->lost || !j->gaps) return 1;
    int index = 0;
    while (!(j->gaps & (UINT64_C(1) << index))) index++;
    j->gaps &= ~(UINT64_C(1) << index);
    j->testing = index;
    for (int y = 1; y < j->planned.h - 1; y++)
        for (int x = 1; x < j->planned.w - 1; x++)
            if (j->group[y][x] == index + 1)
                map_set(&j->planned, x, y, j->replacement);
    j->active = check_begin(j->game, &j->restored, j->mode, NULL, &j->planned);
    for (int y = 1; y < j->planned.h - 1; y++)
        for (int x = 1; x < j->planned.w - 1; x++)
            if (j->group[y][x] == index + 1)
                map_set(&j->planned, x, y, TILE_WATER);
    if (!j->active) { j->out->unavailable = 1; return 1; }
    return 0;
}

int map_crossing_check_step(MapCrossingJob *j, unsigned budget)
{
    if (!j || !j->active) return 1;
    if (!map_check_step(j->active, budget)) return 0;
    map_check_cancel(j->active);
    j->active = NULL;
    if (!j->phase) {
        j->phase = 1;
        j->active = check_begin(j->game, &j->cut, j->mode, NULL, &j->planned);
        if (!j->active) { j->out->unavailable = 1; return 1; }
        return 0;
    }
    for (int side = 0; side < 2; side++)
        for (int route = 0; route < j->baseline.metric_count[side] && route < j->cut.metric_count[side]; route++) {
            if (!crossing_lost(j, side, route)) continue;
            if (j->phase == 1) {
                if (!j->out->lost++) {
                    j->out->first_lost = j->baseline.metrics[side][route];
                    j->out->first_team = side;
                }
            } else if (route < j->restored.metric_count[side] && j->restored.metrics[side][route].distance >= 0)
                j->out->responsible_gaps |= UINT64_C(1) << j->testing;
        }
    j->phase = 2;
    return crossing_next_gap(j);
}

void map_crossing_check_cancel(MapCrossingJob *j)
{
    if (!j) return;
    map_check_cancel(j->active);
    free(j->game);
    free(j);
}
