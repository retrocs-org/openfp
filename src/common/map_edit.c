/* SPDX-License-Identifier: MIT */
#include "common/map_edit.h"
#include "core/match.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* In-memory runs: offset, length, then XOR bytes. The same patch undoes or redoes. */
struct MapPatch {
    unsigned before, after;
    size_t size;
    unsigned char data[];
};
static void capture(MapEditState *s, const Game *g, const char *name, int modes) {
    memset(s, 0, sizeof *s);
    s->map = g->map;
    memcpy(s->bases, g->bases, sizeof s->bases);
    s->biome = g->biome;
    s->modes = modes;
    snprintf(s->name, sizeof s->name, "%s", name);
}
static void patches_free(MapHistory *h, MapPatch **p, unsigned *n) {
    while (*n) {
        MapPatch *q = p[--*n];
        h->bytes -= sizeof *q + q->size;
        free(q);
    }
}
int map_history_init(MapHistory *h, size_t budget) {
    memset(h, 0, sizeof *h);
    h->budget = budget;
    /* Account for the two reusable snapshots as well as retained patches. */
    h->bytes = 2 * sizeof(MapEditState);
    if (budget < h->bytes || (h->before = malloc(sizeof *h->before)) == NULL ||
        (h->scratch = malloc(sizeof *h->scratch)) == NULL) {
        map_history_free(h);
        return -1;
    }
    return 0;
}
void map_history_free(MapHistory *h) {
    patches_free(h, h->undo, &h->un);
    patches_free(h, h->redo, &h->rn);
    free(h->before);
    free(h->scratch);
    memset(h, 0, sizeof *h);
}
int map_history_begin(MapHistory *h, const Game *g, const char *name, int modes) {
    if (!h->before)
        return -1;
    if (!h->active) {
        capture(h->before, g, name, modes);
        h->active = 1;
    }
    return 0;
}
static void drop_oldest(MapHistory *h, MapPatch **p, unsigned *n) {
    MapPatch *old = p[0];
    h->bytes -= sizeof *old + old->size;
    free(old);
    memmove(p, p + 1, (--*n) * sizeof *p);
}
int map_history_commit(MapHistory *h, const Game *g, const char *name, int modes) {
    if (!h->active)
        return 0;
    capture(h->scratch, g, name, modes);
    h->active = 0;
    const unsigned char *a = (const unsigned char *)h->before, *b = (const unsigned char *)h->scratch;
    size_t size = 0, i = 0;
    while (i < sizeof *h->before) {
        if (a[i] == b[i]) {
            i++;
            continue;
        }
        size_t start = i;
        while (i < sizeof *h->before && a[i] != b[i])
            i++;
        size += 8 + i - start;
    }
    if (!size)
        return 0;
    patches_free(h, h->redo, &h->rn);
    unsigned previous = h->current;
    h->current = ++h->next;
    while (h->un && (h->un == MAP_HISTORY_MAX || h->bytes + sizeof(MapPatch) + size > h->budget))
        drop_oldest(h, h->undo, &h->un);
    if (h->bytes + sizeof(MapPatch) + size > h->budget)
        return -1;
    MapPatch *p = malloc(sizeof *p + size);
    if (!p) {
        patches_free(h, h->undo, &h->un);
        return -1;
    }
    p->before = previous;
    p->after = h->current;
    p->size = size;
    unsigned char *out = p->data;
    i = 0;
    while (i < sizeof *h->before) {
        if (a[i] == b[i]) {
            i++;
            continue;
        }
        uint32_t start = (uint32_t)i;
        while (i < sizeof *h->before && a[i] != b[i])
            i++;
        uint32_t n = (uint32_t)i - start;
        memcpy(out, &start, 4);
        memcpy(out + 4, &n, 4);
        out += 8;
        for (uint32_t k = 0; k < n; k++)
            *out++ = a[start + k] ^ b[start + k];
    }
    h->undo[h->un++] = p;
    h->bytes += sizeof *p + size;
    return 1;
}
int map_history_move(MapHistory *h, Game *g, char name[64], int *modes, int redo) {
    map_history_commit(h, g, name, *modes);
    MapPatch **from = redo ? h->redo : h->undo, **to = redo ? h->undo : h->redo;
    unsigned *n = redo ? &h->rn : &h->un, *dest = redo ? &h->un : &h->rn;
    if (!*n || !h->scratch)
        return 0;
    MapPatch *p = from[--*n];
    capture(h->scratch, g, name, *modes);
    unsigned char *state = (unsigned char *)h->scratch;
    size_t at = 0;
    while (at < p->size) {
        uint32_t start, len;
        memcpy(&start, p->data + at, 4);
        memcpy(&len, p->data + at + 4, 4);
        at += 8;
        for (uint32_t k = 0; k < len; k++)
            state[start + k] ^= p->data[at++];
    }
    g->map = h->scratch->map;
    memcpy(g->bases, h->scratch->bases, sizeof g->bases);
    g->biome = (uint8_t)h->scratch->biome;
    g->weather = g->map.weather;
    *modes = h->scratch->modes;
    memcpy(name, h->scratch->name, 64);
    g->enhanced_rules =
        g->biome != BIOME_CLASSIC && (!g->map.custom_bases || g->map.mode != MAP_MODE_CLASSIC);
    h->current = redo ? p->after : p->before;
    to[(*dest)++] = p;
    return 1;
}
void map_history_saved(MapHistory *h) { h->saved = h->current; }
int map_history_dirty(const MapHistory *h) { return h->current != h->saved; }
static int fail(char error[64], const char *text) {
    snprintf(error, 64, "%s", text);
    return -1;
}
static int live(const Map *m, int i) {
    const Structure *s = &m->st[i];
    return s->type > ST_NONE && s->type < ST_TYPE_COUNT && m->sid[s->y][s->x] == i + 1;
}
static void remove_st(Map *m, int i) {
    Structure *s = &m->st[i];
    const StructInfo *f = &struct_info[s->type];
    for (int y = s->y; y < s->y + f->h; y++)
        for (int x = s->x; x < s->x + f->w; x++)
            if (m->sid[y][x] == i + 1)
                map_set(m, x, y, TILE_SAND);
    s->type = ST_NONE;
}

/* ---- scripted events carried in a clip ---- */
static int trig_place(const MapTrigger *t, int which, int *x, int *y, int *zone)   /* condition, action, patrol endpoint */
{
    *zone = 0;
    if (!which) {
        if (t->cond == TRIG_ENTER) { *zone = t->cval ? t->cval : -1; return 1; }
        if (t->cond == TRIG_DESTROYED) { *x = t->cx; *y = t->cy; return 1; }
        return 0;
    }
    if (which == 2) {
        if (t->act == TRIGA_PATROL) { *zone = t->ax ? t->ax : -1; return 1; }
        return 0;
    }
    if (t->act == TRIGA_DESTROY_ZONE || t->act >= TRIGA_ATTACK) { *zone = t->aval ? t->aval : -1; return 1; }
    if (t->act == TRIGA_DESTROY || t->act == TRIGA_BUILD) { *x = t->ax; *y = t->ay; return 1; }
    return 0;
}
static void clip_scripts(MapClip *c, const Map *m, int x0, int y0, int x1, int y1)
{
    int zone_local[MAP_ZONES] = {0}, keep[MAP_TRIGGERS] = {0}, local[MAP_TRIGGERS] = {0}, changed, i, k;
    c->nzones = c->ntrig = 0;
    for (i = 0; i < MAP_ZONES; i++) {
        const MapZone *z = &m->zones[i];
        if (!z->used || z->x < x0 || z->y < y0 || z->x + z->w - 1 > x1 || z->y + z->h - 1 > y1) continue;
        c->zones[c->nzones] = (MapZone){1, (uint8_t)(z->x - x0), (uint8_t)(z->y - y0), z->w, z->h};
        zone_local[i] = ++c->nzones;
    }
    for (i = 0; i < m->num_triggers && i < MAP_TRIGGERS; i++) {   /* at least one place, all of them in it */
        int places = 0, outside = 0, w, x, y, z;
        for (w = 0; w < 3; w++)
            if (trig_place(&m->triggers[i], w, &x, &y, &z)) {
                places++;
                if (z ? z < 1 || z > MAP_ZONES || !zone_local[z - 1] : x < x0 || y < y0 || x > x1 || y > y1) outside = 1;
                if (!z && w && m->triggers[i].act == TRIGA_BUILD && trigger_buildable(m->triggers[i].aval) &&
                    (x + struct_info[m->triggers[i].aval].w - 1 > x1 || y + struct_info[m->triggers[i].aval].h - 1 > y1)) outside = 1;
            }
        keep[i] = places && !outside ? 1 : outside ? -1 : 0;   /* (0: no place of its own: "after" decides) */
    }
    do {                                                 /* "after" chains: with the one before, or not at all */
        changed = 0;
        for (i = 0; i < m->num_triggers && i < MAP_TRIGGERS; i++) {
            const MapTrigger *t = &m->triggers[i];
            if (t->cond != TRIG_AFTER || keep[i] < 0) continue;
            k = t->cval - 1;
            if (k < 0 || k >= m->num_triggers || keep[k] != 1) { if (keep[i] == 1 || keep[i] == 0) { if (keep[i] == 1) changed = 1; keep[i] = -1; } }
            else if (keep[i] == 0) { keep[i] = 1; changed = 1; }
        }
    } while (changed);
    for (i = 0; i < m->num_triggers && i < MAP_TRIGGERS; i++)
        if (keep[i] == 1) local[i] = ++c->ntrig;
    for (i = 0; i < m->num_triggers && i < MAP_TRIGGERS; i++) {
        MapTrigger t = m->triggers[i];
        if (keep[i] != 1) continue;
        if (t.cond == TRIG_ENTER) t.cval = (uint16_t)zone_local[t.cval - 1];
        if (t.cond == TRIG_AFTER) t.cval = (uint16_t)local[t.cval - 1];
        if (t.cond == TRIG_DESTROYED) { t.cx = (uint8_t)(t.cx - x0); t.cy = (uint8_t)(t.cy - y0); }
        if (t.act == TRIGA_DESTROY_ZONE || t.act >= TRIGA_ATTACK) t.aval = (uint8_t)zone_local[t.aval - 1];
        if (t.act == TRIGA_PATROL) t.ax = (uint8_t)zone_local[t.ax - 1];
        if (t.act == TRIGA_DESTROY || t.act == TRIGA_BUILD) { t.ax = (uint8_t)(t.ax - x0); t.ay = (uint8_t)(t.ay - y0); }
        c->trig[local[i] - 1] = t;
    }
}
/* where the clip's tile x, y goes when the clip turns (quarter turns clockwise) or flips */
static void clip_point(const MapClip *c, int turns, int h, int v, int *x, int *y)
{
    int px = *x, py = *y, w = c->w, hh = c->h;
    int nx = turns == 1 ? hh - 1 - py : turns == 2 ? w - 1 - px : turns == 3 ? py : px;
    int ny = turns == 1 ? px : turns == 2 ? hh - 1 - py : turns == 3 ? w - 1 - px : py;
    int nw = (turns & 1) ? hh : w, nh = (turns & 1) ? w : hh;
    if (h) nx = nw - 1 - nx;
    if (v) ny = nh - 1 - ny;
    *x = nx; *y = ny;
}
static void clip_rect(const MapClip *c, int turns, int h, int v, int *x, int *y, int *w, int *hh)
{
    int ax = *x, ay = *y, bx = *x + *w - 1, by = *y + *hh - 1;
    clip_point(c, turns, h, v, &ax, &ay);
    clip_point(c, turns, h, v, &bx, &by);
    *x = ax < bx ? ax : bx; *y = ay < by ? ay : by;
    *w = (ax > bx ? ax - bx : bx - ax) + 1; *hh = (ay > by ? ay - by : by - ay) + 1;
}
static int clip_scripts_transform(MapClip *c, int turns, int h, int v, char error[64])
{
    int i;
    for (i = 0; i < c->ntrig && (turns & 1); i++)
        if (c->trig[i].act == TRIGA_BUILD && trigger_buildable(c->trig[i].aval) &&
            struct_info[c->trig[i].aval].w != struct_info[c->trig[i].aval].h &&
            c->trig[i].aval != ST_GATE_H && c->trig[i].aval != ST_GATE_V)
            return fail(error, "A TRIGGER BUILDS A LONG BUILDING: HALF TURN");
    for (i = 0; i < c->nzones; i++) {
        int x = c->zones[i].x, y = c->zones[i].y, w = c->zones[i].w, hh = c->zones[i].h;
        clip_rect(c, turns, h, v, &x, &y, &w, &hh);
        c->zones[i].x = (uint8_t)x; c->zones[i].y = (uint8_t)y; c->zones[i].w = (uint8_t)w; c->zones[i].h = (uint8_t)hh;
    }
    for (i = 0; i < c->ntrig; i++) {
        MapTrigger *t = &c->trig[i];
        if (t->cond == TRIG_DESTROYED) { int x = t->cx, y = t->cy; clip_point(c, turns, h, v, &x, &y); t->cx = (uint8_t)x; t->cy = (uint8_t)y; }
        if (t->act == TRIGA_DESTROY) { int x = t->ax, y = t->ay; clip_point(c, turns, h, v, &x, &y); t->ax = (uint8_t)x; t->ay = (uint8_t)y; }
        if (t->act == TRIGA_BUILD) {
            int x = t->ax, y = t->ay, w = 1, hh = 1;
            if (trigger_buildable(t->aval)) { w = struct_info[t->aval].w; hh = struct_info[t->aval].h; }
            clip_rect(c, turns, h, v, &x, &y, &w, &hh);
            t->ax = (uint8_t)x; t->ay = (uint8_t)y;
            if (turns & 1) t->aval = t->aval == ST_GATE_H ? ST_GATE_V : t->aval == ST_GATE_V ? ST_GATE_H : t->aval;
        }
    }
    return 0;
}
static int paste_scripts(Map *m, const MapClip *c, int x, int y, char error[64])
{
    int ids[MAP_ZONES] = {0}, i, k, free_zones = 0, base = m->num_triggers;
    if (!c->with_scripts || (!c->nzones && !c->ntrig)) return 0;
    for (i = 0; i < MAP_ZONES; i++) free_zones += !m->zones[i].used;
    if (c->nzones > free_zones) return fail(error, "PREFAB: NOT ENOUGH FREE ZONES");
    if (base + c->ntrig > MAP_TRIGGERS) return fail(error, "PREFAB: NOT ENOUGH FREE TRIGGERS");
    for (i = 0, k = 0; i < c->nzones; i++) {
        while (m->zones[k].used) k++;
        m->zones[k] = (MapZone){1, (uint8_t)(x + c->zones[i].x), (uint8_t)(y + c->zones[i].y), c->zones[i].w, c->zones[i].h};
        ids[i] = k + 1;
    }
    for (i = 0; i < c->ntrig; i++) {
        MapTrigger t = c->trig[i];
        if (t.cond == TRIG_ENTER) t.cval = (uint16_t)ids[t.cval - 1];
        if (t.cond == TRIG_AFTER) t.cval = (uint16_t)(base + t.cval);
        if (t.cond == TRIG_DESTROYED) { t.cx = (uint8_t)(x + t.cx); t.cy = (uint8_t)(y + t.cy); }
        if (t.act == TRIGA_DESTROY_ZONE || t.act >= TRIGA_ATTACK) t.aval = (uint8_t)ids[t.aval - 1];
        if (t.act == TRIGA_PATROL) t.ax = (uint8_t)ids[t.ax - 1];
        if (t.act == TRIGA_DESTROY || t.act == TRIGA_BUILD) { t.ax = (uint8_t)(x + t.ax); t.ay = (uint8_t)(y + t.ay); }
        m->triggers[base + i] = t;
    }
    m->num_triggers = (uint8_t)(base + c->ntrig);
    return 0;
}
/* a clip's scripted events, checked (a prefab read from a file): in range, in the clip, refs that exist */
int map_clip_scripts_valid(const MapClip *c)
{
    int i;
    if (c->nzones < 0 || c->nzones > MAP_ZONES || c->ntrig < 0 || c->ntrig > MAP_TRIGGERS) return 0;
    for (i = 0; i < c->nzones; i++)
        if (!c->zones[i].w || !c->zones[i].h || c->zones[i].x + c->zones[i].w > c->w || c->zones[i].y + c->zones[i].h > c->h) return 0;
    for (i = 0; i < c->ntrig; i++) {
        const MapTrigger *t = &c->trig[i];
        int k;
        if (t->cond >= TRIG_CONDITIONS || t->act >= TRIG_ACTIONS || t->cond_side >= TRIG_SIDES || t->act_side >= TRIG_SIDES) return 0;
        if (t->cond == TRIG_ENTER && (t->cval < 1 || t->cval > c->nzones)) return 0;
        if (t->cond == TRIG_AFTER && (t->cval < 1 || t->cval > c->ntrig || t->cval == i + 1)) return 0;
        if (t->cond == TRIG_DESTROYED && (t->cx >= c->w || t->cy >= c->h)) return 0;
        if ((t->act == TRIGA_DESTROY_ZONE || t->act >= TRIGA_ATTACK) && (t->aval < 1 || t->aval > c->nzones)) return 0;
        if (t->act == TRIGA_PATROL && (t->ax < 1 || t->ax > c->nzones || t->ax == t->aval)) return 0;
        if ((t->act == TRIGA_DESTROY || t->act == TRIGA_BUILD) && (t->ax >= c->w || t->ay >= c->h)) return 0;
        if (t->text[MAP_TRIGGER_TEXT - 1]) return 0;
        for (k = 0; t->text[k]; k++) if ((unsigned char)t->text[k] < 32 || (unsigned char)t->text[k] > 126) return 0;
    }
    return 1;
}
int map_clip_copy(MapClip *clip, const Map *m, int x0, int y0, int x1, int y1, char error[64]) {
    if (x1 < x0) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y1 < y0) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    if (x0 < 1 || y0 < 1 || x1 >= m->w - 1 || y1 >= m->h - 1 || x1 - x0 >= MAP_CLIP_MAX ||
        y1 - y0 >= MAP_CLIP_MAX)
        return fail(error, "SELECT UP TO 64 X 64 INTERIOR TILES");
    MapClip *next = calloc(1, sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY FOR COPY");
    next->w = x1 - x0 + 1;
    next->h = y1 - y0 + 1;
    for (int i = 0; i < m->num_st; i++)
        if (live(m, i)) {
            const Structure *s = &m->st[i];
            const StructInfo *f = &struct_info[s->type];
            if (s->x > x1 || s->y > y1 || s->x + f->w <= x0 || s->y + f->h <= y0)
                continue;
            if (s->x < x0 || s->y < y0 || s->x + f->w - 1 > x1 || s->y + f->h - 1 > y1 ||
                next->n == MAP_CLIP_STRUCTS) {
                free(next);
                return fail(error, "SELECT WHOLE BUILDINGS; COPY IS UNCHANGED");
            }
            next->st[next->n++] = (MapClipStructure){s->type, (uint8_t)(s->x - x0), (uint8_t)(s->y - y0), s->team};
        }
    for (int y = 0; y < next->h; y++)
        for (int x = 0; x < next->w; x++) {
            uint8_t t = m->type[y + y0][x + x0];
            next->tiles[y][x] = m->sid[y + y0][x + x0] ? TILE_SAND : t;
        }
    clip_scripts(next, m, x0, y0, x1, y1);
    *clip = *next;
    free(next);
    error[0] = 0;
    return 0;
}
int map_clip_transform(MapClip *clip, int turns, int horizontal, int vertical, char error[64]) {
    if (!clip->w)
        return fail(error, "COPY A SELECTION FIRST");
    turns = (turns % 4 + 4) % 4;
    if (turns & 1)
        for (int i = 0; i < clip->n; i++) {
            int t = clip->st[i].type;
            if (struct_info[t].w != struct_info[t].h && t != ST_GATE_H && t != ST_GATE_V)
                return fail(error, "RECTANGULAR BUILDINGS: USE A HALF TURN");
        }
    MapClip *next = malloc(sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY FOR TRANSFORM");
    *next = *clip;
    if (clip_scripts_transform(next, turns, horizontal, vertical, error)) {   /* (on the old size: before the turn) */
        free(next);
        return -1;
    }

    next->w = (turns & 1) ? clip->h : clip->w;
    next->h = (turns & 1) ? clip->w : clip->h;
    for (int y = 0; y < clip->h; y++)
        for (int x = 0; x < clip->w; x++) {
            int xx = turns == 1 ? clip->h - 1 - y : turns == 2 ? clip->w - 1 - x : turns == 3 ? y : x;
            int yy = turns == 1 ? x : turns == 2 ? clip->h - 1 - y : turns == 3 ? clip->w - 1 - x : y;
            next->tiles[yy][xx] = clip->tiles[y][x];
        }
    for (int i = 0; i < clip->n; i++) {
        const MapClipStructure *s = &clip->st[i];
        int type = s->type, w = struct_info[type].w, h = struct_info[type].h;
        next->st[i].x = (uint8_t)(turns == 1   ? clip->h - s->y - h
                                  : turns == 2 ? clip->w - s->x - w
                                  : turns == 3 ? s->y
                                               : s->x);
        next->st[i].y = (uint8_t)(turns == 1   ? s->x
                                  : turns == 2 ? clip->h - s->y - h
                                  : turns == 3 ? clip->w - s->x - w
                                               : s->y);
        if (turns & 1) {
            if (type == ST_GATE_H)
                next->st[i].type = ST_GATE_V;
            else if (type == ST_GATE_V)
                next->st[i].type = ST_GATE_H;
        }
    }
    *clip = *next;
    *next = *clip;
    if (horizontal) {
        for (int y = 0; y < clip->h; y++)
            for (int x = 0; x < clip->w; x++)
                next->tiles[y][clip->w - 1 - x] = clip->tiles[y][x];
        for (int i = 0; i < clip->n; i++)
            next->st[i].x = (uint8_t)(clip->w - clip->st[i].x - struct_info[clip->st[i].type].w);
        *clip = *next;
    }
    if (vertical) {
        for (int y = 0; y < clip->h; y++)
            for (int x = 0; x < clip->w; x++)
                next->tiles[clip->h - 1 - y][x] = clip->tiles[y][x];
        for (int i = 0; i < clip->n; i++)
            next->st[i].y = (uint8_t)(clip->h - clip->st[i].y - struct_info[clip->st[i].type].h);
        *clip = *next;
    }
    free(next);
    error[0] = 0;
    return 0;
}
static int protected_tile(const Map *m, const Base b[2], int x, int y) {
    if (m->custom_bases || m->arena)
        return 0;
    for (int i = 0; i < 2; i++)
        if (x >= b[i].x0 - 1 && x <= b[i].x1 + 1 && y >= b[i].y0 - 1 && y <= b[i].y1 + 5)
            return 1;
    return 0;
}
static int spawn_tile(const Map *m, int x, int y) {
    for (int i = 0; i < m->num_spawns; i++)
        if (m->spawn_tx[i] == x && m->spawn_ty[i] == y)
            return 1;
    return 0;
}
static int terrain_editable(const Map *m, const Base bases[2], int x, int y)
{
    return !m->sid[y][x] && !protected_tile(m, bases, x, y) && !spawn_tile(m, x, y);
}

static int put_structure_owned(Map *m, const Base bases[2], int type, int x, int y, int owner, char error[64]) {
    const StructInfo *f = &struct_info[type];
    if (owner < 0)
        return fail(error, "GARAGE OR FLAG NEEDS A TEAM AREA");
    if (m->custom_bases &&
        ((type == ST_GARAGE && map_custom_count(m, owner, type) >= m->players / 2) ||
         (type == ST_FLAGHOUSE && (!map_mode_has_flags(m->mode) || map_custom_count(m, owner, type)))))
        return fail(error, "GARAGE OR FLAG LIMIT REACHED");
    if (x < 1 || y < 1 || x + f->w >= m->w || y + f->h >= m->h)
        return fail(error, "BUILDING OUTSIDE THE MAP");
    for (int yy = y; yy < y + f->h; yy++)
        for (int xx = x; xx < x + f->w; xx++)
            if (protected_tile(m, bases, xx, yy) || spawn_tile(m, xx, yy) || m->sid[yy][xx] ||
                tile_info[m->type[yy][xx]].flags & TF_SOLID)
                return fail(error, "BUILDING IS BLOCKED");
    int old = m->num_st, slot;
    for (slot = 0; slot < old && m->st[slot].type != ST_NONE; slot++) {
    }
    m->num_st = slot;
    int placed = map_place_structure(m, (StructType)type, x, y, owner);
    if (m->num_st < old)
        m->num_st = old;
    if (placed < 0)
        return fail(error, "THE MAP HAS NO BUILDING SLOTS LEFT");
    return 0;
}
static int put_structure(Map *m, const Base bases[2], int type, int x, int y, char error[64])
{
    return put_structure_owned(m, bases, type, x, y, map_editor_owner(m, bases, type, x, y), error);
}

int map_clip_terrain_tile(const Map *m, const Base bases[2], const MapClip *clip,
                          int dx, int dy, int x, int y)
{
    if (dx < 0 || dy < 0 || dx >= clip->w || dy >= clip->h ||
        clip->tiles[dy][dx] == TILE_COUNT || x <= 0 || y <= 0 || x >= m->w - 1 || y >= m->h - 1 ||
        !terrain_editable(m, bases, x, y)) return -1;
    return clip->tiles[dy][dx];
}

static int terrain_clip_paste(Map *m, const Base bases[2], const MapClip *clip, int x, int y,
                              int biome, int moving, int commit, char error[64])
{
    if (clip->w < 1 || clip->h < 1 || clip->w > MAP_CLIP_MAX || clip->h > MAP_CLIP_MAX ||
        x < 1 || y < 1 || x + clip->w >= m->w || y + clip->h >= m->h)
        return fail(error, "SELECTION EXTENDS OUTSIDE THE MAP");
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    for (int dy = 0; dy < clip->h; dy++)
        for (int dx = 0; dx < clip->w; dx++) {
            int tile = clip->tiles[dy][dx];
            if (tile == TILE_COUNT) continue;
            if (map_clip_terrain_tile(m, bases, clip, dx, dy, x + dx, y + dy) < 0) {
                if (moving) return fail(error, "MOVE TOUCHES A BUILDING, CAMP OR SPAWN");
                continue;
            }
            if (tile >= TILE_COUNT || !map_surface_allowed((Biome)biome, classic, (TileType)tile))
                return fail(error, "CLIPBOARD TERRAIN IS NOT AVAILABLE IN THIS WORLD");
        }
    if (commit)
        for (int dy = 0; dy < clip->h; dy++)
            for (int dx = 0; dx < clip->w; dx++) {
                int tile = map_clip_terrain_tile(m, bases, clip, dx, dy, x + dx, y + dy);
                if (tile >= 0) map_set(m, x + dx, y + dy, (TileType)tile);
            }
    error[0] = 0;
    return 0;
}

static int paste_into(Map *m, const Base bases[2], const MapClip *clip, int x, int y, char error[64]) {
    if (!clip->w || clip->w > 64 || !clip->h || clip->h > 64 || clip->n > MAP_CLIP_STRUCTS)
        return fail(error, "COPY A SELECTION FIRST");
    if (x < 1 || y < 1 || x + clip->w >= m->w || y + clip->h >= m->h)
        return fail(error, "SELECTION EXTENDS OUTSIDE THE MAP");
    for (int yy = y; yy < y + clip->h; yy++)
        for (int xx = x; xx < x + clip->w; xx++)
            if (protected_tile(m, bases, xx, yy))
                return fail(error, "KEEP GENERATED BASES AND EXITS CLEAR");
    for (int i = 0; i < m->num_st; i++)
        if (live(m, i)) {
            const Structure *s = &m->st[i];
            const StructInfo *f = &struct_info[s->type];
            if (s->x >= x + clip->w || s->y >= y + clip->h || s->x + f->w <= x || s->y + f->h <= y)
                continue;
            if (s->x < x || s->y < y || s->x + f->w > x + clip->w || s->y + f->h > y + clip->h)
                return fail(error, "PASTE WOULD CUT AN EXISTING BUILDING");
            remove_st(m, i);
        }
    for (int yy = 0; yy < clip->h; yy++)
        for (int xx = 0; xx < clip->w; xx++) {
            int t = clip->tiles[yy][xx];
            if (t < 0 || t >= TILE_COUNT)
                return fail(error, "INVALID CLIPBOARD TERRAIN");
            for (int i = 0; i < m->num_spawns; i++)
                if (m->spawn_tx[i] == x + xx && m->spawn_ty[i] == y + yy && (tile_info[t].flags & TF_SOLID))
                    return fail(error, "PASTE WOULD BLOCK A SPAWN");
            map_set(m, x + xx, y + yy, (TileType)t);
        }
    for (int i = 0; i < clip->n; i++) {
        const MapClipStructure *s = &clip->st[i];
        if (s->type <= ST_NONE || s->type >= ST_TYPE_COUNT || s->x + struct_info[s->type].w > clip->w ||
            s->y + struct_info[s->type].h > clip->h)
            return fail(error, "INVALID CLIPBOARD BUILDING");
        if (put_structure(m, bases, s->type, x + s->x, y + s->y, error))
            return -1;
    }
    return paste_scripts(m, clip, x, y, error);
}
static int paste_layers(Map *m, const Base bases[2], const MapClip *clip, int x, int y,
                        int biome, int moving, char error[64]);

int map_clip_paste(Map *m, const Base bases[2], const MapClip *clip, int x, int y, int commit, int biome,
                   char error[64]) {
    if (biome < 0 || biome >= BIOME_COUNT)
        return fail(error, "INVALID DESTINATION WORLD");
    if (clip->terrain_only && !clip->layers) return terrain_clip_paste(m, bases, clip, x, y, biome, 0, commit, error);
    for (int cy = 0; !clip->layers && cy < clip->h && cy < MAP_CLIP_MAX; cy++)
        for (int cx = 0; cx < clip->w && cx < MAP_CLIP_MAX; cx++)
            if (!map_surface_allowed(
                    (Biome)biome, biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC),
                    (TileType)clip->tiles[cy][cx]))
                return fail(error, "CLIPBOARD TERRAIN IS NOT AVAILABLE IN THIS WORLD");
    /* Preview and commit share a disposable map; any failed building rolls back all tiles. */
    Map *next = malloc(sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY TO PREVIEW");
    *next = *m;
    int result = clip->layers ? paste_layers(next, bases, clip, x, y, biome, 0, error) :
                                paste_into(next, bases, clip, x, y, error);
    if (!result && commit)
        *m = *next;
    free(next);
    if (!result)
        error[0] = 0;
    return result;
}
int map_edit_stamp(Map *m, const Base bases[2], int x, int y, int size, int tile, int structure, int symmetry,
                   char error[64]) {
    Map *next = malloc(sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY FOR SYMMETRY");
    *next = *m;
    int w = structure ? struct_info[structure].w : size, h = structure ? struct_info[structure].h : size;
    int xs[2] = {x, m->w - x - w}, ys[2] = {y, m->h - y - h};
    if (symmetry == MAP_SYMMETRY_HORIZONTAL)
        ys[1] = y;
    if (symmetry == MAP_SYMMETRY_VERTICAL)
        xs[1] = x;
    int n = symmetry ? 2 : 1;
    for (int k = 0; k < n; k++) {
        int xx = xs[k], yy = ys[k];
        if (k && xx == xs[0] && yy == ys[0])
            continue;
        if (xx < 1 || yy < 1 || xx + w >= m->w || yy + h >= m->h) {
            free(next);
            return fail(error, "MIRRORED STROKE IS OUTSIDE THE MAP");
        }
        if (structure) {
            if (put_structure(next, bases, structure, xx, yy, error)) {
                free(next);
                return -1;
            }
        } else
            for (int dy = 0; dy < h; dy++)
                for (int dx = 0; dx < w; dx++) {
                    int tx = xx + dx, ty = yy + dy;
                    if (protected_tile(next, bases, tx, ty)) {
                        free(next);
                        return fail(error, "MIRRORED STROKE TOUCHES A GENERATED BASE");
                    }
                    if (spawn_tile(next, tx, ty) && (tile_info[tile].flags & TF_SOLID)) {
                        free(next);
                        return fail(error, "MIRRORED STROKE WOULD BLOCK A SPAWN");
                    }
                    if ((tile == TILE_BRIDGE || tile == TILE_WRECK) && !map_water_depth(next->type[ty][tx]) && next->type[ty][tx] != TILE_BRIDGE)
                        continue;                       /* (a bridge goes over water) */
                    if (next->sid[ty][tx])
                        remove_st(next, next->sid[ty][tx] - 1);
                    map_set(next, tx, ty, (TileType)tile);
                }
    }
    *m = *next;
    free(next);
    error[0] = 0;
    return 0;
}
int map_edit_template(Game *g, int mode, int players, int size, char error[64]) {
    if (!map_size_fits(size) || (mode != MAP_MODE_FLAG && mode != MAP_MODE_CONQUEST && mode != MAP_MODE_TDM))
        return fail(error, "CHOOSE A SUPPORTED TEMPLATE");
    Map *next = calloc(1, sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY FOR TEMPLATE");
    Base bases[2];
    map_set_next_size(size);
    map_fill(next, TILE_SAND);
    map_set_next_size(SIZE_LARGE);
    map_custom_begin(next, bases, players, mode);
    next->time = g->map.time;
    next->music = g->map.music;
    next->weather = g->map.weather;
    next->has_weather = g->map.has_weather;
    next->details = g->map.details;
    for (int x = 0; x < next->w; x++) {
        map_set(next, x, 0, TILE_ROCK);
        map_set(next, x, next->h - 1, TILE_ROCK);
    }
    for (int y = 0; y < next->h; y++) {
        map_set(next, 0, y, TILE_ROCK);
        map_set(next, next->w - 1, y, TILE_ROCK);
    }
    map_no_camps(bases);
    map_custom_zone(next, bases, 0, 3, 3, next->w / 3, next->h - 4);
    map_custom_zone(next, bases, 1, next->w - next->w / 3 - 1, 3, next->w - 4, next->h - 4);
    for (int team = 0; team < 2; team++) {
        int x = team ? next->w - 10 : 7;
        for (int k = 0; k < next->players / 2; k++)
            if (put_structure(next, bases, ST_GARAGE, x, 8 + k * 8, error)) {
                free(next);
                return -1;
            }
        if (mode == MAP_MODE_FLAG &&
            put_structure(next, bases, ST_FLAGHOUSE, team ? next->w - 15 : 12, next->h - 12, error)) {
            free(next);
            return -1;
        }
    }
    if (mode == MAP_MODE_CONQUEST) {
        next->num_points = 3;
        for (int i = 0; i < 3; i++) {
            next->point_tx[i] = next->w / 2;
            next->point_ty[i] = (int16_t)((i + 1) * next->h / 4);
        }
    }
    for (int y = next->h / 2 - 1; y <= next->h / 2; y++)
        for (int x = 4; x < next->w - 4; x++)
            if (!next->sid[y][x])
                map_set(next, x, y, TILE_ROAD);
    const char *bad = map_custom_error(next, bases);
    if (bad) {
        free(next);
        return fail(error, bad);
    }
    g->map = *next;
    memcpy(g->bases, bases, sizeof bases);
    g->weather = next->weather;
    g->enhanced_rules = g->biome != BIOME_CLASSIC && mode != MAP_MODE_CLASSIC;
    free(next);
    error[0] = 0;
    return 0;
}

static MapSelection ordered(MapSelection r) {
    int t;
    if (r.x0 > r.x1) {
        t = r.x0;
        r.x0 = r.x1;
        r.x1 = t;
    }
    if (r.y0 > r.y1) {
        t = r.y0;
        r.y0 = r.y1;
        r.y1 = t;
    }
    return r;
}
static int selection_inside(const Map *m, MapSelection r)
{
    return r.x0 > 0 && r.y0 > 0 && r.x1 < m->w - 1 && r.y1 < m->h - 1;
}

int map_clip_copy_terrain(MapClip *clip, const Map *m, const Base bases[2], MapSelection r, char error[64])
{
    r = ordered(r);
    if (!selection_inside(m, r) || r.x1 - r.x0 >= MAP_CLIP_MAX || r.y1 - r.y0 >= MAP_CLIP_MAX)
        return fail(error, "SELECT UP TO 64 X 64 INTERIOR TILES");
    memset(clip, 0, sizeof *clip);
    clip->w = r.x1 - r.x0 + 1;
    clip->h = r.y1 - r.y0 + 1;
    clip->terrain_only = 1;
    for (int y = r.y0; y <= r.y1; y++)
        for (int x = r.x0; x <= r.x1; x++)
            clip->tiles[y - r.y0][x - r.x0] = terrain_editable(m, bases, x, y) ? m->type[y][x] : TILE_COUNT;
    error[0] = 0;
    return 0;
}

int map_terrain_selection_edit(Map *m, const Base bases[2], MapSelection r, int action,
                               int x, int y, int from, int to, int biome, int commit, char error[64])
{
    if (biome < 0 || biome >= BIOME_COUNT) return fail(error, "INVALID DESTINATION WORLD");
    r = ordered(r);
    if (!selection_inside(m, r)) return fail(error, "SELECT AN INTERIOR AREA");
    if (action == MAP_SELECTION_MOVE || action == MAP_SELECTION_DUPLICATE) {
        MapClip *source = malloc(sizeof *source);
        if (!source) return fail(error, "NOT ENOUGH MEMORY FOR SELECTION");
        int moving = action == MAP_SELECTION_MOVE;
        int result = map_clip_copy_terrain(source, m, bases, r, error);
        if (!result) result = terrain_clip_paste(m, bases, source, x, y, biome, moving, 0, error);
        if (!result && commit) {
            if (moving)
                for (int sy = r.y0; sy <= r.y1; sy++)
                    for (int sx = r.x0; sx <= r.x1; sx++)
                        if (source->tiles[sy - r.y0][sx - r.x0] != TILE_COUNT)
                            map_set(m, sx, sy, TILE_SAND);
            terrain_clip_paste(m, bases, source, x, y, biome, moving, 1, error);
        }
        free(source);
        return result;
    }
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    if (action == MAP_SELECTION_DELETE) to = TILE_SAND;
    else if (action != MAP_SELECTION_REPLACE || to < 0 || to >= TILE_COUNT ||
             !map_surface_allowed((Biome)biome, classic, (TileType)to))
        return fail(error, "CHOOSE AVAILABLE TERRAIN FIRST");
    if (commit)
        for (int sy = r.y0; sy <= r.y1; sy++)
            for (int sx = r.x0; sx <= r.x1; sx++)
                if (terrain_editable(m, bases, sx, sy) &&
                    (action == MAP_SELECTION_DELETE || from < 0 || m->type[sy][sx] == from))
                    map_set(m, sx, sy, (TileType)to);
    error[0] = 0;
    return 0;
}

static int structure_overlaps(const Structure *s, MapSelection r)
{
    const StructInfo *f = &struct_info[s->type];
    return s->x <= r.x1 && s->y <= r.y1 && s->x + f->w > r.x0 && s->y + f->h > r.y0;
}

static int area_overlaps(MapSelection a, MapSelection b)
{
    return a.x0 <= b.x1 && a.x1 >= b.x0 && a.y0 <= b.y1 && a.y1 >= b.y0;
}

static int area_contains(MapSelection outer, MapSelection inner)
{
    return outer.x0 <= inner.x0 && outer.y0 <= inner.y0 && outer.x1 >= inner.x1 && outer.y1 >= inner.y1;
}

static MapSelection zone_area(const MapZone *z)
{
    return (MapSelection){z->x, z->y, z->x + z->w - 1, z->y + z->h - 1};
}

static MapSelection structure_area(const Structure *s)
{
    return (MapSelection){s->x, s->y, s->x + struct_info[s->type].w - 1, s->y + struct_info[s->type].h - 1};
}

static uint32_t zone_references(const Map *m, int id)
{
    uint32_t refs = 0;
    for (int i = 0; i < m->num_triggers && i < MAP_TRIGGERS; i++)
        for (int place = 0; place < 3; place++) {
            int x, y, zone;
            if (trig_place(&m->triggers[i], place, &x, &y, &zone) && zone == id)
                refs |= UINT32_C(1) << i;
        }
    return refs;
}

uint32_t map_zone_references(const Map *m, MapSelection rect)
{
    uint32_t refs = 0;
    rect = ordered(rect);
    for (int i = 0; i < MAP_ZONES; i++)
        if (m->zones[i].used && area_overlaps(rect, zone_area(&m->zones[i])))
            refs |= zone_references(m, i + 1);
    return refs;
}

int map_clip_copy_layers(MapClip *clip, const Map *m, const Base bases[2], MapSelection r,
                        unsigned layers, char error[64])
{
    if (!layers) return fail(error, "UNLOCK A SELECTION LAYER FIRST");
    r = ordered(r);
    MapClip *copy = malloc(sizeof *copy);
    if (!copy) return fail(error, "NOT ENOUGH MEMORY FOR COPY");
    if (map_clip_copy_terrain(copy, m, bases, r, error)) { free(copy); return -1; }
    copy->layers = (int)layers;
    if (!(layers & MAP_LAYER_GROUND)) memset(copy->tiles, TILE_COUNT, sizeof copy->tiles);
    if (layers & MAP_LAYER_BUILDINGS)
        for (int i = 0; i < m->num_st; i++) {
            const Structure *s = &m->st[i];
            if (!live(m, i) || !structure_overlaps(s, r)) continue;
            if (!area_contains(r, structure_area(s)) || copy->n == MAP_CLIP_STRUCTS) {
                free(copy);
                return fail(error, "SELECT WHOLE BUILDINGS OR LOCK THE BUILDINGS LAYER");
            }
            copy->st[copy->n++] = (MapClipStructure){s->type, (uint8_t)(s->x - r.x0),
                                                    (uint8_t)(s->y - r.y0), s->team};
        }
    if (layers & MAP_LAYER_ZONES)
        for (int i = 0; i < MAP_ZONES; i++) {
            MapZone z = m->zones[i];
            if (!z.used || !area_overlaps(r, zone_area(&z))) continue;
            if (!area_contains(r, zone_area(&z))) {
                free(copy);
                return fail(error, "SELECT WHOLE ZONES OR LOCK THE ZONES LAYER");
            }
            z.x = (uint8_t)(z.x - r.x0);
            z.y = (uint8_t)(z.y - r.y0);
            copy->zone_ids[copy->nzones] = (uint8_t)i;
            copy->zones[copy->nzones++] = z;
        }
    *clip = *copy;
    free(copy);
    return 0;
}

static int paste_layers(Map *m, const Base bases[2], const MapClip *clip, int x, int y,
                        int biome, int moving, char error[64])
{
    if (terrain_clip_paste(m, bases, clip, x, y, biome, moving, 1, error)) return -1;
    for (int i = 0; i < clip->n; i++) {
        const MapClipStructure *s = &clip->st[i];
        if (put_structure_owned(m, bases, s->type, x + s->x, y + s->y, s->team, error)) return -1;
    }
    for (int i = 0; i < clip->nzones; i++) {
        int slot = moving ? clip->zone_ids[i] : 0;
        if (!moving) while (slot < MAP_ZONES && m->zones[slot].used) slot++;
        if (slot == MAP_ZONES) return fail(error, "NO FREE ZONE SLOTS");
        MapZone z = clip->zones[i];
        z.x = (uint8_t)(x + z.x);
        z.y = (uint8_t)(y + z.y);
        m->zones[slot] = z;
    }
    return 0;
}

int map_selection_layers(Map *m, const Base bases[2], MapSelection r, int action, int x, int y,
                         int biome, unsigned layers, int commit, char error[64])
{
    if (action != MAP_SELECTION_MOVE && action != MAP_SELECTION_DUPLICATE && action != MAP_SELECTION_DELETE)
        return fail(error, "INVALID LAYER SELECTION ACTION");
    r = ordered(r);
    MapClip *clip = malloc(sizeof *clip);
    Map *next = malloc(sizeof *next);
    if (!clip || !next) { free(clip); free(next); return fail(error, "NOT ENOUGH MEMORY FOR SELECTION"); }
    int result = map_clip_copy_layers(clip, m, bases, r, layers, error);
    if (result) goto done;
    *next = *m;
    if (action == MAP_SELECTION_MOVE || action == MAP_SELECTION_DELETE) {
        for (int i = 0; i < clip->n; i++) {
            const MapClipStructure *s = &clip->st[i];
            int id = next->sid[r.y0 + s->y][r.x0 + s->x] - 1;
            if (s->type == ST_GARAGE || s->type == ST_FLAGHOUSE) {
                result = fail(error, "LOCKED CAMPS, GARAGES AND FLAGS STAY IN PLACE");
                goto done;
            }
            MapSelection footprint = structure_area(&next->st[id]);
            for (int sy = footprint.y0; sy <= footprint.y1; sy++)
                for (int sx = footprint.x0; sx <= footprint.x1; sx++)
                    if (protected_tile(m, bases, sx, sy)) {
                        result = fail(error, "LOCKED CAMPS, GARAGES AND FLAGS STAY IN PLACE");
                        goto done;
                    }
            remove_st(next, id);
        }
        if (layers & MAP_LAYER_GROUND)
            for (int dy = 0; dy < clip->h; dy++)
                for (int dx = 0; dx < clip->w; dx++)
                    if (clip->tiles[dy][dx] != TILE_COUNT) map_set(next, r.x0 + dx, r.y0 + dy, TILE_SAND);
        for (int i = 0; i < clip->nzones; i++) {
            int slot = clip->zone_ids[i];
            if (action == MAP_SELECTION_DELETE && zone_references(m, slot + 1)) {
                result = fail(error, "ZONE IS REFERENCED BY TRIGGERS; MOVE IT INSTEAD");
                goto done;
            }
            next->zones[slot] = (MapZone){0};
        }
    }
    if (action == MAP_SELECTION_MOVE || action == MAP_SELECTION_DUPLICATE)
        result = paste_layers(next, bases, clip, x, y, biome, action == MAP_SELECTION_MOVE, error);
    if (!result && commit) *m = *next;
done:
    free(next);
    free(clip);
    return result;
}

static int structure_unchanged(const Map *other, const Structure *s)
{
    int sid = other->sid[s->y][s->x];
    if (!sid || sid > other->num_st) return 0;
    const Structure *t = &other->st[sid - 1];
    return s->x == t->x && s->y == t->y && s->type == t->type && s->team == t->team;
}

int map_restore_area_layers(Map *m, const Base bases[2], const Map *version, MapSelection r,
                            int biome, unsigned layers, int commit, char error[64])
{
    if (biome < 0 || biome >= BIOME_COUNT) return fail(error, "INVALID DESTINATION WORLD");
    r = ordered(r);
    if (!selection_inside(m, r) || !selection_inside(version, r))
        return fail(error, "SELECT INTERIOR TILES PRESENT IN BOTH MAPS");
    Map *next = malloc(sizeof *next);
    if (!next) return fail(error, "NOT ENOUGH MEMORY TO RESTORE AREA");
    *next = *m;
    int changes = 0, result = -1;
    for (int saved = 0; (layers & MAP_LAYER_BUILDINGS) && saved < 2; saved++) {
        const Map *source = saved ? version : m, *other = saved ? m : version;
        for (int i = 0; i < source->num_st; i++) {
            const Structure *s = &source->st[i];
            if (!live(source, i) || !structure_overlaps(s, r) || structure_unchanged(other, s)) continue;
            const StructInfo *f = &struct_info[s->type];
            if (s->x < r.x0 || s->y < r.y0 || s->x + f->w - 1 > r.x1 || s->y + f->h - 1 > r.y1) {
                fail(error, "EXPAND THE SELECTION TO INCLUDE WHOLE BUILDINGS");
                goto done;
            }
            if (s->type == ST_GARAGE || s->type == ST_FLAGHOUSE) {
                fail(error, "AREA RESTORE CANNOT CHANGE GARAGES OR FLAGS");
                goto done;
            }
            for (int sy = s->y; sy < s->y + f->h; sy++)
                for (int sx = s->x; sx < s->x + f->w; sx++)
                    if (protected_tile(m, bases, sx, sy) || spawn_tile(m, sx, sy)) {
                        fail(error, "AREA RESTORE TOUCHES A CAMP OR SPAWN");
                        goto done;
                    }
            if (!saved) remove_st(next, i);
            else {
                for (int sy = s->y; sy < s->y + f->h; sy++)
                    for (int sx = s->x; sx < s->x + f->w; sx++)
                        map_set(next, sx, sy, TILE_SAND);
                if (put_structure_owned(next, bases, s->type, s->x, s->y, s->team, error)) goto done;
            }
            changes++;
        }
    }
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    for (int y = r.y0; (layers & MAP_LAYER_GROUND) && y <= r.y1; y++)
        for (int x = r.x0; x <= r.x1; x++) {
            TileType tile = map_get(version, x, y);
            if (version->sid[y][x] || !terrain_editable(next, bases, x, y) || next->type[y][x] == tile) continue;
            if (!map_surface_allowed((Biome)biome, classic, tile)) {
                fail(error, "VERSION TERRAIN IS NOT AVAILABLE IN THIS WORLD");
                goto done;
            }
            map_set(next, x, y, tile);
            changes++;
        }
    if (layers & MAP_LAYER_ZONES)
        for (int i = 0; i < MAP_ZONES; i++) {
            const MapZone *old = &m->zones[i], *saved = &version->zones[i];
            MapSelection a = zone_area(old), b = zone_area(saved);
            if ((!old->used || !area_overlaps(r, a)) && (!saved->used || !area_overlaps(r, b))) continue;
            if (!memcmp(old, saved, sizeof *old)) continue;
            if ((old->used && !area_contains(r, a)) || (saved->used && !area_contains(r, b))) {
                fail(error, "EXPAND THE SELECTION TO INCLUDE WHOLE ZONES");
                goto done;
            }
            if (!saved->used && zone_references(m, i + 1)) {
                fail(error, "A TRIGGER STILL REFERENCES THIS ZONE");
                goto done;
            }
            next->zones[i] = *saved;
            changes++;
        }
    if (commit && changes) *m = *next;
    error[0] = 0;
    result = changes;
done:
    free(next);
    return result;
}

int map_restore_area(Map *m, const Base bases[2], const Map *version, MapSelection r,
                     int biome, int commit, char error[64])
{
    return map_restore_area_layers(m, bases, version, r, biome, MAP_LAYER_GROUND | MAP_LAYER_BUILDINGS, commit, error);
}

int map_selection_edit(Map *m, const Base bases[2], MapSelection r, int action, int x, int y, int from,
                       int to, int biome, int commit, char error[64]) {
    r = ordered(r);
    MapClip *clip = calloc(1, sizeof *clip);
    Map *next = malloc(sizeof *next);
    if (!clip || !next) {
        free(clip);
        free(next);
        return fail(error, "NOT ENOUGH MEMORY FOR SELECTION");
    }
    int result = map_clip_copy(clip, m, r.x0, r.y0, r.x1, r.y1, error);
    if (result)
        goto done;
    *next = *m;
    if (action == MAP_SELECTION_REPLACE) {
        if (to < 0 || to >= TILE_COUNT ||
            !map_surface_allowed((Biome)biome,
                                 biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC),
                                 (TileType)to)) {
            result = fail(error, "CHOOSE AVAILABLE TERRAIN FIRST");
            goto done;
        }
        for (int yy = r.y0; yy <= r.y1; yy++)
            for (int xx = r.x0; xx <= r.x1; xx++)
                if (!next->sid[yy][xx] && next->type[yy][xx] == from) {
                    if (protected_tile(next, bases, xx, yy) ||
                        (spawn_tile(next, xx, yy) && (tile_info[to].flags & TF_SOLID))) {
                        result = fail(error, "REPLACEMENT WOULD BLOCK A PROTECTED TILE");
                        goto done;
                    }
                    map_set(next, xx, yy, (TileType)to);
                }
    } else {
        if (action == MAP_SELECTION_MOVE || action == MAP_SELECTION_DELETE) {
            for (int yy = r.y0; yy <= r.y1; yy++)
                for (int xx = r.x0; xx <= r.x1; xx++)
                    if (protected_tile(next, bases, xx, yy)) {
                        result = fail(error, "GENERATED BASES CANNOT BE CUT");
                        goto done;
                    }
            for (int i = 0; i < next->num_st; i++)
                if (live(next, i)) {
                    Structure *st = &next->st[i];
                    if (st->x >= r.x0 && st->x <= r.x1 && st->y >= r.y0 && st->y <= r.y1)
                        remove_st(next, i);
                }
            for (int yy = r.y0; yy <= r.y1; yy++)
                for (int xx = r.x0; xx <= r.x1; xx++)
                    map_set(next, xx, yy, TILE_SAND);
        }
        if (action == MAP_SELECTION_MOVE || action == MAP_SELECTION_DUPLICATE)
            result = map_clip_paste(next, bases, clip, x, y, 1, biome, error);
        else if (action != MAP_SELECTION_DELETE)
            result = fail(error, "INVALID SELECTION ACTION");
    }
    if (!result && commit)
        *m = *next;
done:
    free(clip);
    free(next);
    if (!result)
        error[0] = 0;
    return result;
}
int map_shape_has(const MapShapeMask *mask, int x, int y) {
    if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H)
        return 0;
    unsigned i = (unsigned)(y * MAP_W + x);
    return !!(mask->bits[i / 8] & (1u << (i % 8)));
}
static void shape_mark(MapShapeMask *mask, int x, int y)
{
    unsigned i = (unsigned)(y * MAP_W + x);
    if (!map_shape_has(mask, x, y)) {
        mask->bits[i / 8] |= (uint8_t)(1u << (i % 8));
        mask->count++;
    }
}
static int shape_dot(const Map *m, const MapShape *s, MapShapeMask *mask, int x, int y) {
    for (int yy = y - s->brush / 2; yy < y - s->brush / 2 + s->brush; yy++)
        for (int xx = x - s->brush / 2; xx < x - s->brush / 2 + s->brush; xx++) {
            int xs[2] = {xx, m->w - 1 - xx}, ys[2] = {yy, m->h - 1 - yy};
            if (s->symmetry == MAP_SYMMETRY_HORIZONTAL)
                ys[1] = yy;
            if (s->symmetry == MAP_SYMMETRY_VERTICAL)
                xs[1] = xx;
            for (int k = 0; k < (s->symmetry ? 2 : 1); k++) {
                int tx = xs[k], ty = ys[k];
                if (tx < 1 || ty < 1 || tx >= m->w - 1 || ty >= m->h - 1)
                    return -1;
                shape_mark(mask, tx, ty);
            }
        }
    return 0;
}
static int shape_add(const Map *m, const MapShape *s, MapShapeMask *mask, char error[64]) {
    if (s->brush < 1 || s->brush > 5 || s->kind < 0 || s->kind > MAP_SHAPE_PATH || s->symmetry < 0 ||
        s->symmetry >= MAP_SYMMETRY_COUNT || s->x0 < 0 || s->x0 >= m->w || s->x1 < 0 || s->x1 >= m->w ||
        s->y0 < 0 || s->y0 >= m->h || s->y1 < 0 || s->y1 >= m->h)
        return fail(error, "INVALID SHAPE");
    int failed = 0;
    if (s->kind == MAP_SHAPE_PATH) {                     /* four ways only: across first, then along */
        int x = s->x0, y = s->y0, dx = abs(s->x1 - x), dy = abs(s->y1 - y), sx = x < s->x1 ? 1 : -1,
            sy = y < s->y1 ? 1 : -1, e = dx - dy;
        failed |= shape_dot(m, s, mask, x, y);
        while (x != s->x1 || y != s->y1) {
            if (2 * e > -dy && x != s->x1) { e -= dy; x += sx; }
            else { e += dx; y += sy; }
            failed |= shape_dot(m, s, mask, x, y);
        }
    } else if (s->kind == MAP_SHAPE_LINE) {
        int x = s->x0, y = s->y0, dx = abs(s->x1 - x), dy = -abs(s->y1 - y), sx = x < s->x1 ? 1 : -1,
            sy = y < s->y1 ? 1 : -1, e = dx + dy;
        for (;;) {
            failed |= shape_dot(m, s, mask, x, y);
            if (x == s->x1 && y == s->y1)
                break;
            int e2 = 2 * e;
            if (e2 >= dy) {
                e += dy;
                x += sx;
            }
            if (e2 <= dx) {
                e += dx;
                y += sy;
            }
        }
    } else if (s->kind == MAP_SHAPE_FILLED_RECTANGLE) {
        MapSelection r = ordered((MapSelection){s->x0, s->y0, s->x1, s->y1});
        for (int y = r.y0; y <= r.y1; y++)
            for (int x = r.x0; x <= r.x1; x++)
                failed |= shape_dot(m, s, mask, x, y);
    } else if (s->kind == MAP_SHAPE_FILLED_CIRCLE) {
        int radius = abs(s->x1 - s->x0) > abs(s->y1 - s->y0) ? abs(s->x1 - s->x0) : abs(s->y1 - s->y0);
        for (int y = -radius; y <= radius; y++)
            for (int x = -radius; x <= radius; x++)
                if (x * x + y * y <= radius * radius)
                    failed |= shape_dot(m, s, mask, s->x0 + x, s->y0 + y);
    } else if (s->kind == MAP_SHAPE_RECTANGLE) {
        MapSelection r = ordered((MapSelection){s->x0, s->y0, s->x1, s->y1});
        for (int x = r.x0; x <= r.x1; x++) {
            failed |= shape_dot(m, s, mask, x, r.y0);
            failed |= shape_dot(m, s, mask, x, r.y1);
        }
        for (int y = r.y0; y <= r.y1; y++) {
            failed |= shape_dot(m, s, mask, r.x0, y);
            failed |= shape_dot(m, s, mask, r.x1, y);
        }
    } else {
        int radius = abs(s->x1 - s->x0) > abs(s->y1 - s->y0) ? abs(s->x1 - s->x0) : abs(s->y1 - s->y0),
            x = radius, y = 0, e = 1 - radius;
        while (x >= y) {
            int px[] = {x, y, -y, -x, -x, -y, y, x}, py[] = {y, x, x, y, -y, -x, -x, -y};
            for (int i = 0; i < 8; i++)
                failed |= shape_dot(m, s, mask, s->x0 + px[i], s->y0 + py[i]);
            y++;
            if (e < 0)
                e += 2 * y + 1;
            else {
                x--;
                e += 2 * (y - x) + 1;
            }
        }
    }
    if (failed)
        return fail(error, "SHAPE EXTENDS OUTSIDE THE MAP");
    error[0] = 0;
    return 0;
}
int map_shape_mask(const Map *m, const MapShape *s, MapShapeMask *mask, char error[64])
{
    memset(mask, 0, sizeof *mask);
    return shape_add(m, s, mask, error);
}
int map_shape_paint(Map *m, const Base bases[2], const MapShapeMask *mask, int tile, int biome, int commit,
                    char error[64]) {
    if (tile < 0 || tile >= TILE_COUNT || biome < 0 || biome >= BIOME_COUNT ||
        !map_surface_allowed((Biome)biome,
                             biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC),
                             (TileType)tile))
        return fail(error, "CHOOSE AVAILABLE TERRAIN FIRST");
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            if (map_shape_has(mask, x, y))
                if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1 || protected_tile(m, bases, x, y) ||
                    m->sid[y][x] || (spawn_tile(m, x, y) && (tile_info[tile].flags & TF_SOLID)))
                    return fail(error, "SHAPE TOUCHES A BUILDING, BASE OR SPAWN");
    if (commit)
        for (int y = 1; y < m->h - 1; y++)
            for (int x = 1; x < m->w - 1; x++)
                if (map_shape_has(mask, x, y))
                    map_set(m, x, y, (TileType)tile);
    error[0] = 0;
    return 0;
}
static int fill_open(const Map *m, const Base bases[2], int x, int y, int from, int tile) {
    return x >= 1 && y >= 1 && x < m->w - 1 && y < m->h - 1 && m->type[y][x] == from && !m->sid[y][x] &&
           !protected_tile(m, bases, x, y) && !(spawn_tile(m, x, y) && (tile_info[tile].flags & TF_SOLID));
}
static int fill_from(const Map *m, const Base bases[2], int x, int y, int tile, MapShapeMask *mask, uint16_t *queue) {
    int from, head = 0, tail = 0, added = 0;
    if (x < 0 || y < 0 || x >= m->w || y >= m->h)
        return 0;
    from = m->type[y][x];
    if (from == tile || !fill_open(m, bases, x, y, from, tile) || map_shape_has(mask, x, y))
        return 0;
    queue[tail++] = (uint16_t)(y * MAP_W + x);
    mask->bits[(unsigned)(y * MAP_W + x) / 8] |= (uint8_t)(1u << ((unsigned)(y * MAP_W + x) % 8));
    while (head < tail) {
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        int c = queue[head++], cx = c % MAP_W, cy = c / MAP_W;
        added++;
        for (int d = 0; d < 4; d++) {
            int nx = cx + dx[d], ny = cy + dy[d];
            unsigned i = (unsigned)(ny * MAP_W + nx);
            if (!fill_open(m, bases, nx, ny, from, tile) || map_shape_has(mask, nx, ny))
                continue;
            mask->bits[i / 8] |= (uint8_t)(1u << (i % 8));
            queue[tail++] = (uint16_t)i;
        }
    }
    mask->count += added;
    return added;
}
int map_fill_mask(const Map *m, const Base bases[2], int x, int y, int tile, int symmetry, MapShapeMask *mask,
                  char error[64]) {
    uint16_t *queue;
    memset(mask, 0, sizeof *mask);
    if (tile < 0 || tile >= TILE_COUNT || symmetry < 0 || symmetry >= MAP_SYMMETRY_COUNT)
        return fail(error, "CHOOSE A GROUND TOOL FIRST");
    if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1)
        return fail(error, "FILL INSIDE THE MAP");
    if (m->sid[y][x] || protected_tile(m, bases, x, y))
        return fail(error, "FILL STARTS ON OPEN GROUND");
    if (m->type[y][x] == tile)
        return fail(error, "IT IS ALREADY THAT GROUND");
    if (!(queue = malloc(sizeof *queue * MAP_W * MAP_H)))
        return fail(error, "NOT ENOUGH MEMORY TO FILL");
    fill_from(m, bases, x, y, tile, mask, queue);
    if (symmetry) {                                      /* the same reflection the brush and shapes use */
        int mx = symmetry == MAP_SYMMETRY_VERTICAL ? x : m->w - 1 - x;     /* (left/right keeps the row, */
        int my = symmetry == MAP_SYMMETRY_HORIZONTAL ? y : m->h - 1 - y;   /*  top/bottom the column) */
        fill_from(m, bases, mx, my, tile, mask, queue);
    }
    free(queue);
    if (!mask->count)
        return fail(error, "NOTHING TO FILL HERE");
    error[0] = 0;
    return 0;
}
int map_coverage(const Map *m, int team, MapCoverage *out) {
    memset(out, 0, sizeof *out);
    for (int i = 0; i < m->num_st; i++) {
        const Structure *st = &m->st[i];
        TurretSpecs specs;
        if (!live(m, i) || st->hp == 0 || st->team == team || !game_turret_specs(st->type, &specs))
            continue;
        const StructInfo *si = &struct_info[st->type];
        int reach = specs.range_px / TILE_SIZE + 2, any = 0;
        for (int y = st->y - reach; y <= st->y + si->h + reach; y++)
            for (int x = st->x - reach; x <= st->x + si->w + reach; x++) {
                int threat = game_turret_threat(m, i, x, y);
                if (!threat)
                    continue;
                any = 1;
                if (out->guns[y][x] < 255)
                    out->guns[y][x]++;
                if (threat == 2 && out->lanes[y][x] < 255)
                    out->lanes[y][x]++;
                if (out->guns[y][x] > out->most)
                    out->most = out->guns[y][x];
            }
        out->turrets += any;
    }
    return out->turrets;
}
static int resize_inside(int x, int y, int n) { return x > 0 && y > 0 && x < n - 1 && y < n - 1; }
int map_edit_resize(Game *g, int size, int commit, MapResizeInfo *info, char error[64]) {
    memset(info, 0, sizeof *info);
    if (size < 0 || size >= MAP_SIZES || !map_size_fits(size))
        return fail(error, "THIS MAP SIZE IS NOT AVAILABLE");
    Map *m = &g->map;
    int n = map_size_tiles[size];
    Base bases[2];
    memcpy(bases, g->bases, sizeof bases);
    Map *next = malloc(sizeof *next);
    if (!next)
        return fail(error, "NOT ENOUGH MEMORY TO RESIZE");
    *next = *m;
    int result = 0;
    if (n < m->w) {
        for (int y = 1; y < m->h - 1; y++)
            for (int x = 1; x < m->w - 1; x++)
                if (!resize_inside(x, y, n) && !m->sid[y][x] && m->type[y][x] != TILE_SAND)
                    info->tiles++;
        for (int i = 0; i < m->num_st; i++)
            if (live(m, i)) {
                Structure *st = &next->st[i];
                const StructInfo *f = &struct_info[st->type];
                if (st->x + f->w >= n || st->y + f->h + (st->type == ST_GARAGE) >= n) {
                    info->buildings++;
                    info->garages += st->type == ST_GARAGE;
                    info->objectives += st->type == ST_FLAGHOUSE;
                    remove_st(next, i);
                }
            }
        next->num_points = 0;
        for (int i = 0; i < m->num_points; i++)
            if (resize_inside(m->point_tx[i], m->point_ty[i], n)) {
                int k = next->num_points++;
                next->point_tx[k] = m->point_tx[i];
                next->point_ty[k] = m->point_ty[i];
            } else
                info->objectives++;
        for (int z = 0; z < MAP_ZONES; z++) {             /* scripted-event zones: cut to the new size */
            MapZone *zone = &next->zones[z];
            if (!zone->used) continue;
            if (zone->x >= n - 1 || zone->y >= n - 1) { zone->used = 0; continue; }   /* (its triggers: flagged) */
            if (zone->x + zone->w > n - 1) zone->w = (uint8_t)(n - 1 - zone->x);
            if (zone->y + zone->h > n - 1) zone->h = (uint8_t)(n - 1 - zone->y);
        }
        next->num_spawns = 0;
        for (int i = 0; i < m->num_spawns; i++)
            if (m->spawn_tx[i] >= 2 && m->spawn_ty[i] >= 2 && m->spawn_tx[i] < n - 2 &&
                m->spawn_ty[i] < n - 2) {
                int k = next->num_spawns++;
                next->spawn_tx[k] = m->spawn_tx[i];
                next->spawn_ty[k] = m->spawn_ty[i];
            } else
                info->spawns++;
        for (int t = 0; t < 2 && !m->arena; t++) {
            Base *b = &bases[t];
            if (b->x1 < n - 1 && b->y1 + (m->custom_bases ? 0 : 5) < n - 1)
                continue;
            info->areas++;
            if (!m->custom_bases) {
                result = fail(error, "MOVE GENERATED BASES BEFORE SHRINKING");
                continue;
            }
            if (b->x0 >= n - 4 || b->y0 >= n - 5) {
                result = fail(error, "MOVE TEAM AREAS INSIDE THE NEW SIZE");
                continue;
            }
            if (b->x1 >= n - 1)
                b->x1 = n - 2;
            if (b->y1 >= n - 1)
                b->y1 = n - 2;
        }
    }
    map_set_size(next, size);
    if (n > m->w)
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                if (x >= m->w - 1 || y >= m->h - 1) {
                    map_set(next, x, y, x && y && x < n - 1 && y < n - 1 ? TILE_SAND : TILE_ROCK);
                }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (!x || !y || x == n - 1 || y == n - 1)
                map_set(next, x, y, TILE_ROCK);
    if (next->custom_bases) {
        next->players = (uint8_t)map_custom_players(size, m->players, 0);
        info->players = next->players != m->players;
    }
    if (!result && commit) {
        g->map = *next;
        memcpy(g->bases, bases, sizeof bases);
        map_editor_update_turrets(&g->map, g->bases);
    }
    free(next);
    if (!result)
        error[0] = 0;
    return result;
}

int map_object_at(const Map *m, int x, int y) {
    if (x < 0 || y < 0 || x >= m->w || y >= m->h)
        return -1;
    int id = m->sid[y][x];
    if (id < 1 || id > m->num_st || id > MAX_STRUCTS)
        return -1;
    const Structure *st = &m->st[id - 1];
    if (st->type <= ST_NONE || st->type >= ST_TYPE_COUNT || st->x >= m->w || st->y >= m->h ||
        m->sid[st->y][st->x] != id || (!st->hp && !(struct_info[st->type].flags & SF_INDESTRUCTIBLE)))
        return -1;
    const StructInfo *f = &struct_info[st->type];
    return x >= st->x && y >= st->y && x < st->x + f->w && y < st->y + f->h ? id - 1 : -1;
}
static MapObjectCell *object_cell(MapObjectInfo *o, int x, int y) {
    for (int i = 0; i < o->count; i++)
        if (o->cells[i].x == x && o->cells[i].y == y)
            return &o->cells[i];
    if (o->count >= MAP_OBJECT_CELLS)
        return NULL;
    MapObjectCell *c = &o->cells[o->count++];
    *c = (MapObjectCell){(int16_t)x, (int16_t)y, 0};
    return c;
}
int map_object_inspect(const Map *m, int index, MapObjectInfo *o) {
    memset(o, 0, sizeof *o);
    o->index = -1;
    if (index < 0 || index >= m->num_st || index >= MAX_STRUCTS)
        return 0;
    const Structure *st = &m->st[index];
    if (st->type <= ST_NONE || st->type >= ST_TYPE_COUNT || map_object_at(m, st->x, st->y) != index)
        return 0;
    const StructInfo *f = &struct_info[st->type];
    if (st->x + f->w > m->w || st->y + f->h > m->h)
        return 0;
    o->index = index;
    o->type = st->type;
    o->team = st->team;
    o->x = st->x;
    o->y = st->y;
    o->w = f->w;
    o->h = f->h;
    o->hp = st->hp;
    o->max_hp = f->hp;
    o->score = f->score * 5;
    o->indestructible = !!(f->flags & SF_INDESTRUCTIBLE);
    game_turret_specs(st->type, &o->weapon);
    for (int y = st->y - 1; y <= st->y + f->h; y++)
        for (int x = st->x - 1; x <= st->x + f->w; x++) {
            MapObjectCell *c = object_cell(o, x, y);
            if (!c)
                continue;
            if (x >= st->x && y >= st->y && x < st->x + f->w && y < st->y + f->h)
                c->flags = MAP_OBJECT_FOOTPRINT;
            else {
                c->flags = MAP_OBJECT_SPACE;
                o->space++;
                int blocked = x <= 0 || y <= 0 || x >= m->w - 1 || y >= m->h - 1;
                if (!blocked)
                    blocked = m->sid[y][x] || m->type[y][x] >= TILE_COUNT ||
                              (tile_info[m->type[y][x]].flags & TF_SOLID);
                if (blocked)
                    c->flags |= MAP_OBJECT_BLOCKED;
                else
                    o->free_space++;
            }
        }
    if (st->type == ST_GARAGE) {
        int x = st->x + 1;
        for (int y = st->y + 1; y <= st->y + 4; y++) {
            MapObjectCell *c = object_cell(o, x, y);
            if (!c)
                continue;
            c->flags |= MAP_OBJECT_EXIT;
            int blocked = x <= 0 || y <= 0 || x >= m->w - 1 || y >= m->h - 1;
            /* Check the whole continuous downward exit, including the joins
             * between tiles, rather than just isolated walkable tile centres. */
            if (!blocked)
                for (int dy = y == st->y + 1 ? 0 : -TILE_SIZE / 2; dy <= (y == st->y + 4 ? 0 : TILE_SIZE / 2);
                     dy++)
                    if (map_box_solid_for_team(m, FX(x * TILE_SIZE + TILE_SIZE / 2),
                                               FX(y * TILE_SIZE + TILE_SIZE / 2 + dy), TANK_HALF, st->team)) {
                        blocked = 1;
                        break;
                    }
            if (blocked) {
                c->flags |= MAP_OBJECT_EXIT_BLOCKED;
                o->exit_blocked++;
            }
        }
    }
    return 1;
}
void map_object_line(const MapObjectInfo *o, int row, char out[16]) {
    char line[64] = {0};
    out[0] = 0;
    if (o->type <= ST_NONE || o->type >= ST_TYPE_COUNT)
        return;
    switch (row) {
    case 0:
        snprintf(line, sizeof line, "%.9s", struct_info[o->type].name);
        for (char *p = line; *p; p++)
            if (*p >= 'a' && *p <= 'z')
                *p -= 32;
        break;
    case 1:
        if (o->team < 2)
            snprintf(line, sizeof line, "TEAM %d", o->team + 1);
        else
            snprintf(line, sizeof line, "INDEP.");
        break;
    case 2:
        snprintf(line, sizeof line, "X%d Y%d", o->x, o->y);
        break;
    case 3:
        snprintf(line, sizeof line, "%dX%d TILES", o->w, o->h);
        break;
    case 4:
        if (o->indestructible)
            snprintf(line, sizeof line, "IMMUNE");
        else
            snprintf(line, sizeof line, "HP %d/%d", o->hp, o->max_hp);
        break;
    case 5:
        snprintf(line, sizeof line, "PTS %d", o->score);
        break;
    case 6:
        if (o->weapon.damage)
            snprintf(line, sizeof line, "DMG %d/EA", o->weapon.damage);
        else
            snprintf(line, sizeof line, "%s",
                     o->type == ST_GARAGE                     ? "TANK HOME"
                     : o->type == ST_FIRSTAID                 ? "POW DROP"
                     : o->type == ST_POWCAMP                  ? "RESCUE"
                     : o->type == ST_HELIPAD                  ? "AIRCRAFT"
                     : o->type == ST_FLAGHOUSE                ? "FLAG HOME"
                     : (struct_info[o->type].flags & SF_GATE) ? "TEAM GATE"
                                                              : "BUILDING");
        break;
    case 7:
        if (o->weapon.damage)
            snprintf(line, sizeof line, "RPM %d", o->weapon.rpm);
        break;
    case 8:
        if (o->weapon.damage)
            snprintf(line, sizeof line, "RNG %dPX", o->weapon.range_px);
        break;
    case 9:
        if (o->weapon.salvo > 1)
            snprintf(line, sizeof line, "SALVO %d", o->weapon.salvo);
        else if (o->weapon.burst > 1)
            snprintf(line, sizeof line, "BURST %d", o->weapon.burst);
        break;
    case 10:
        snprintf(line, sizeof line, "FREE%d/%d", o->free_space, o->space);
        break;
    case 11:
        if (o->type == ST_GARAGE)
            snprintf(line, sizeof line, "EXIT %s", o->exit_blocked ? "STOP" : "OK");
        break;
    }
    snprintf(out, 16, "%.9s", line);
}

static int path_tile(const Map *m, const Base bases[2], int x, int y, int bridges)
{
    TileType t = map_get(m, x, y);
    if (m->sid[y][x] || protected_tile(m, bases, x, y) || t == TILE_SHALLOW ||
        t == TILE_BRIDGE || t == TILE_ROAD || t == TILE_CRATER) return -1;
    if (map_water_depth(t) == 2) return bridges ? TILE_BRIDGE : -1;
    return TILE_ROAD;
}

static int path_pass(Map *edit, const Map *m, const Base bases[2], const MapShapeMask *mask,
                     int biome, MapTerrainPlan *plan)
{
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC), n = 0;
    int bridges = map_surface_allowed((Biome)biome, classic, TILE_BRIDGE);
    if (plan) memset(plan, 0, sizeof *plan);
    for (int y = 1; y < m->h - 1; y++)
        for (int x = 1; x < m->w - 1; x++) {
            if (!map_shape_has(mask, x, y)) continue;
            int to = path_tile(m, bases, x, y, bridges);
            if (to < 0) continue;
            n++;
            if (plan) plan->tiles[y][x] = (uint8_t)(to + 1);
            if (edit) map_set(edit, x, y, (TileType)to);
        }
    return n;
}

int map_path_paint(Map *m, const Base bases[2], const MapShapeMask *mask, int biome, int commit)
{
    return path_pass(commit ? m : NULL, m, bases, mask, biome, NULL);
}

int map_path_plan(const Map *m, const Base bases[2], const MapShapeMask *mask, int biome,
                  MapTerrainPlan *plan)
{
    return path_pass(NULL, m, bases, mask, biome, plan);
}

static int terrain_open(const Map *m, const Base bases[2], int x, int y)
{
    return x > 0 && y > 0 && x < m->w - 1 && y < m->h - 1 && !m->sid[y][x] &&
           !protected_tile(m, bases, x, y) && !spawn_tile(m, x, y);
}

static MapWaypoint mirrored_point(const Map *m, MapWaypoint p, int symmetry)
{
    return (MapWaypoint){symmetry == MAP_SYMMETRY_VERTICAL ? p.x : m->w - 1 - p.x,
                         symmetry == MAP_SYMMETRY_HORIZONTAL ? p.y : m->h - 1 - p.y};
}

static int terrain_mark(const Map *m, MapTerrainPlan *plan, int x, int y, TileType t)
{
    if (m->type[y][x] == t || plan->tiles[y][x]) return 0;
    plan->tiles[y][x] = (uint8_t)(t + 1);
    return 1;
}

int map_bridge_plan(const Map *m, const Base bases[2], MapWaypoint start, MapWaypoint end,
                    int width, int wreck, int approaches, int symmetry, int biome,
                    MapTerrainPlan *plan, char error[64])
{
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    int dx = end.x - start.x, dy = end.y - start.y, length = abs(dx) + abs(dy), n = 0;
    TileType deck = wreck ? TILE_WRECK : TILE_BRIDGE;
    memset(plan, 0, sizeof *plan);
    if (!map_surface_allowed((Biome)biome, classic, deck))
        return fail(error, "BRIDGES ARE UNAVAILABLE IN THIS WORLD");
    if (width < 1 || width > 2 || length < 2 || (dx && dy))
        return fail(error, "CHOOSE OPPOSITE BANKS IN A STRAIGHT LINE");
    dx /= length;
    dy /= length;
    for (int lane = 0; lane < width; lane++)
        for (int step = 0; step <= length; step++) {
            MapWaypoint p = {start.x + dx * step + abs(dy) * lane,
                             start.y + dy * step + abs(dx) * lane};
            for (int copy = 0; copy < (symmetry ? 2 : 1); copy++) {
                MapWaypoint q = copy ? mirrored_point(m, p, symmetry) : p;
                TileType ground = map_get(m, q.x, q.y);
                if (!terrain_open(m, bases, q.x, q.y))
                    return fail(error, "CROSSING TOUCHES PROTECTED TERRAIN");
                if (!step || step == length) {
                    if (ground != TILE_SAND && ground != TILE_ROAD && ground != TILE_RUBBLE &&
                        ground != TILE_STUMP && ground != TILE_RUINS && ground != TILE_ICE)
                        return fail(error, "BRIDGE ENDS NEED OPEN DRY BANKS");
                    if (approaches) n += terrain_mark(m, plan, q.x, q.y, TILE_ROAD);
                } else {
                    if (map_water_depth(ground) != 2 && ground != TILE_BRIDGE)
                        return fail(error, "THE SPAN MUST CROSS DEEP WATER");
                    n += terrain_mark(m, plan, q.x, q.y, deck);
                }
            }
        }
    error[0] = 0;
    return n;
}

static int scatter_open(const Map *m, const Base bases[2], int x, int y)
{
    TileType t = map_get(m, x, y);
    return terrain_open(m, bases, x, y) && (t == TILE_SAND || t == TILE_STUMP || t == TILE_RUINS);
}

int map_scatter_plan(const Map *m, const Base bases[2], MapWaypoint center, int radius,
                     int density, int spacing, TileType tile, int symmetry, uint32_t seed,
                     MapTerrainPlan *plan)
{
    int n = 0;
    memset(plan, 0, sizeof *plan);
    if (radius < 1 || radius > 5 || density < 1 || density > 100 || spacing < 1 || spacing > 3 ||
        (tile != TILE_TREE && tile != TILE_ROCK && tile != TILE_RUBBLE)) return 0;
    for (int y = center.y - radius; y <= center.y + radius; y++)
        for (int x = center.x - radius; x <= center.x + radius; x++) {
            if (x % spacing || y % spacing || !scatter_open(m, bases, x, y)) continue;
            MapWaypoint other = mirrored_point(m, (MapWaypoint){x, y}, symmetry);
            if (symmetry && !scatter_open(m, bases, other.x, other.y)) continue;
            uint32_t hash = seed ^ (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu;
            hash ^= hash >> 16;
            hash *= 0x7feb352du;
            hash ^= hash >> 15;
            if (hash % 100u >= (unsigned)density) continue;
            n += terrain_mark(m, plan, x, y, tile);
            if (symmetry) n += terrain_mark(m, plan, other.x, other.y, tile);
        }
    return n;
}

void map_terrain_apply(Map *m, const MapTerrainPlan *plan)
{
    for (int y = 1; y < m->h - 1; y++)
        for (int x = 1; x < m->w - 1; x++)
            if (plan->tiles[y][x]) map_set(m, x, y, (TileType)(plan->tiles[y][x] - 1));
}

static int natural(int t) {
    return t == TILE_SAND || t == TILE_WATER || t == TILE_SHALLOW || t == TILE_ROCK || t == TILE_TREE ||
           t == TILE_CANOPY || t == TILE_ICE || t == TILE_CRATER || t == TILE_STUMP;
}
int map_smooth(Map *m, const Base bases[2], int cx, int cy, int radius, int biome, int symmetry) {
    static Map before;
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC), n = 0;
    int xs[2] = {cx, m->w - 1 - cx}, ys[2] = {cy, m->h - 1 - cy}, k;
    if (symmetry == MAP_SYMMETRY_HORIZONTAL) ys[1] = cy;
    if (symmetry == MAP_SYMMETRY_VERTICAL) xs[1] = cx;
    before = *m;
    for (k = 0; k < (symmetry ? 2 : 1); k++)
        for (int y = ys[k] - radius; y <= ys[k] + radius; y++)
            for (int x = xs[k] - radius; x <= xs[k] + radius; x++) {
                int count[TILE_COUNT] = {0}, t, best = -1, dx, dy;
                if (x < 2 || y < 2 || x >= m->w - 2 || y >= m->h - 2 || before.sid[y][x] || protected_tile(m, bases, x, y))
                    continue;
                t = before.type[y][x];
                if (!natural(t) || m->type[y][x] != t) continue;   /* (changed already: the mirror's turn) */
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++) {
                        int u = before.type[y + dy][x + dx];
                        if ((dx || dy) && natural(u) && !before.sid[y + dy][x + dx]) count[u]++;
                    }
                for (int u = 0; u < TILE_COUNT; u++)
                    if (u != t && count[u] >= 5 && (best < 0 || count[u] > count[best])) best = u;
                if (best < 0 || count[t] > 2 || !map_surface_allowed((Biome)biome, classic, (TileType)best)) continue;
                if (spawn_tile(m, x, y) && (tile_info[best].flags & TF_SOLID)) continue;
                map_set(m, x, y, (TileType)best);
                n++;
            }
    return n;
}

static int struct_key(const Map *m, int x, int y)     /* the building on a tile, as kind and side (0: none) */
{
    int sid = m->sid[y][x];
    if (!sid || sid > m->num_st || !m->st[sid - 1].type) return 0;
    return m->st[sid - 1].type << 4 | (m->st[sid - 1].team & 15);
}
static int struct_listed(const Map *m, const Structure *s)
{
    for (int i = 0; i < m->num_st; i++)
        if (m->st[i].type == s->type && m->st[i].x == s->x && m->st[i].y == s->y) return m->st[i].team == s->team ? 1 : 2;
    return 0;
}
int map_diff(const Map *a, const Map *b, uint8_t out[MAP_H][MAP_W], MapDiffInfo *info)
{
    int w = a->w < b->w ? a->w : b->w, h = a->h < b->h ? a->h : b->h, marked = 0, i;
    memset(out, 0, sizeof(uint8_t) * MAP_H * MAP_W);
    memset(info, 0, sizeof *info);
    info->resized = a->w != b->w || a->h != b->h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int ka = struct_key(a, x, y), kb = struct_key(b, x, y), f = 0;
            if (ka != kb) f = !ka ? MAP_DIFF_ADDED : !kb ? MAP_DIFF_REMOVED : MAP_DIFF_CHANGED;
            else if (!ka && a->type[y][x] != b->type[y][x]) { f = MAP_DIFF_GROUND; info->tiles++; }
            out[y][x] = (uint8_t)f;
            marked += f != 0;
        }
    for (i = 0; i < b->num_st; i++)                       /* buildings, counted once each */
        if (b->st[i].type) { int k = struct_listed(a, &b->st[i]); info->added += !k; info->changed += k == 2; }
    for (i = 0; i < a->num_st; i++)
        if (a->st[i].type && !struct_listed(b, &a->st[i])) info->removed++;
    for (i = 0; i < MAP_ZONES; i++)
        info->zones += memcmp(&a->zones[i], &b->zones[i], sizeof a->zones[i]) != 0;
    for (i = 0; i < MAP_TRIGGERS; i++) {
        int ua = i < a->num_triggers, ub = i < b->num_triggers;
        if (ua != ub || (ua && memcmp(&a->triggers[i], &b->triggers[i], sizeof a->triggers[i]))) info->triggers++;
    }
    info->settings = (a->weather != b->weather || a->has_weather != b->has_weather) + (a->time != b->time) +
                     (a->music != b->music) + (a->bridges_fixed != b->bridges_fixed) + (a->quiet != b->quiet) +
                     (a->mode != b->mode) + (a->players != b->players) + (memcmp(&a->details, &b->details, sizeof a->details) != 0);
    return marked;
}

static int shore_ground(int t) {
    return t == TILE_SAND || t == TILE_ROAD || t == TILE_STUMP || t == TILE_TREE || t == TILE_RUBBLE ||
           t == TILE_RUINS || t == TILE_CANOPY || t == TILE_ICE || t == TILE_OIL;
}
int map_waypoint_mask(const Map *m, const MapWaypoint *points, int count,
                      int width, int symmetry, MapShapeMask *mask, char error[64])
{
    memset(mask, 0, sizeof *mask);
    if (count < 2 || count > MAP_WAYPOINTS) return fail(error, "ADD A SECOND POINT");
    for (int i = 1; i < count; i++) {
        MapShape segment = { MAP_SHAPE_PATH, points[i - 1].x, points[i - 1].y,
                             points[i].x, points[i].y, width, symmetry };
        if (shape_add(m, &segment, mask, error)) return -1;
    }
    error[0] = 0;
    return 0;
}

static int crossing_kind(const MapRiverCrossing *choices, int count, int x, int y,
                         const MapRiverCrossings *out, int preset)
{
    if (!out->available) return RIVER_GAP;
    int overlap = preset;
    for (int i = 0; i < count; i++) {
        const MapRiverCrossing *choice = &choices[i];
        if (choice->kind > RIVER_GAP) continue;
        if (choice->at.x == x && choice->at.y == y) return choice->kind;
        int cx = choice->at.x, cy = choice->at.y;
        if (cx >= 0 && cy >= 0 && cx < MAP_W && cy < MAP_H && out->group[cy][cx] == out->count)
            overlap = choice->kind;
    }
    return overlap;
}

static int river_crossings(const Map *m, const MapShapeMask *deep, const MapRiverCrossing *choices,
                          int count, MapRiverCrossings *out, int preset, char error[64])
{
    static const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    uint16_t *queue = NULL;
    for (int y = 1; y < m->h - 1; y++)
        for (int x = 1; x < m->w - 1; x++) {
            if (out->group[y][x] || m->type[y][x] != TILE_ROAD || !map_shape_has(deep, x, y)) continue;
            if (out->count >= RIVER_CROSSING_LIMIT) {
                free(queue);
                return fail(error, "TOO MANY CROSSINGS FOR ONE RIVER");
            }
            if (!queue) queue = malloc((size_t)MAP_W * MAP_H * sizeof *queue);
            if (!queue) return fail(error, "NOT ENOUGH MEMORY FOR CROSSINGS");
            int index = out->count++;
            int head = 0, tail = 0;
            queue[tail++] = (uint16_t)(y * MAP_W + x);
            out->group[y][x] = (uint8_t)out->count;
            while (head < tail) {
                int cell = queue[head++];
                for (int d = 0; d < 4; d++) {
                    int xx = cell % MAP_W + dx[d], yy = cell / MAP_W + dy[d];
                    if (!map_shape_has(deep, xx, yy) || m->type[yy][xx] != TILE_ROAD || out->group[yy][xx])
                        continue;
                    out->group[yy][xx] = (uint8_t)out->count;
                    queue[tail++] = (uint16_t)(yy * MAP_W + xx);
                }
            }
            out->sites[index] = (MapRiverCrossing){{x, y}, (uint8_t)crossing_kind(choices, count, x, y, out, preset)};
        }
    free(queue);
    return 0;
}

int map_river_plan(const Map *m, const Base bases[2], const MapWaypoint *points, int count,
                   int width, int banks, int symmetry, int biome, int preset, const MapRiverCrossing *choices,
                   int choices_count, MapRiverCrossings *crossings, MapTerrainPlan *plan, char error[64])
{
    MapShapeMask deep;
    int changes = 0;
    int classic = biome == BIOME_CLASSIC || (m->custom_bases && m->mode == MAP_MODE_CLASSIC);
    memset(crossings, 0, sizeof *crossings);
    memset(plan, 0, sizeof *plan);
    if (map_waypoint_mask(m, points, count, width, symmetry, &deep, error)) return -1;
    if (!map_surface_allowed((Biome)biome, classic, TILE_WATER))
        return fail(error, "RIVERS ARE UNAVAILABLE IN THIS WORLD");
    crossings->available = map_surface_allowed((Biome)biome, classic, TILE_BRIDGE);
    if (river_crossings(m, &deep, choices, choices_count, crossings,
                        preset >= RIVER_BRIDGE && preset <= RIVER_GAP ? preset : RIVER_BRIDGE, error)) return -1;
    banks = banks && map_surface_allowed((Biome)biome, classic, TILE_SHALLOW);
    for (int y = 1; y < m->h - 1; y++)
        for (int x = 1; x < m->w - 1; x++) {
            int tile = m->type[y][x], wet = map_shape_has(&deep, x, y);
            if (!terrain_editable(m, bases, x, y) || tile == TILE_BRIDGE || tile == TILE_WRECK || tile == TILE_WALL) {
                if (wet) return fail(error, "RIVER TOUCHES PROTECTED TERRAIN");
                continue;
            }
            if (wet) {
                static const TileType crossing_tiles[] = {TILE_BRIDGE, TILE_SHALLOW, TILE_WATER};
                int group = crossings->group[y][x];
                TileType ground = group ? crossing_tiles[crossings->sites[group - 1].kind] : TILE_WATER;
                changes += terrain_mark(m, plan, x, y, ground);
            } else if (banks && tile != TILE_ROAD && shore_ground(tile) &&
                       (map_shape_has(&deep, x - 1, y) || map_shape_has(&deep, x + 1, y) ||
                        map_shape_has(&deep, x, y - 1) || map_shape_has(&deep, x, y + 1))) {
                changes += terrain_mark(m, plan, x, y, TILE_SHALLOW);
            }
        }
    error[0] = 0;
    return changes;
}

int map_shore_paint(Map *m, const Base bases[2], int x0, int y0, int x1, int y1, int width, int symmetry) {
    int n = 0, k;
    for (k = 0; k < (symmetry ? 2 : 1); k++) {
        int ax = x0, ay = y0, bx = x1, by = y1;
        if (k && symmetry != MAP_SYMMETRY_HORIZONTAL) { ax = m->w - 1 - x1; bx = m->w - 1 - x0; }
        if (k && symmetry != MAP_SYMMETRY_VERTICAL) { ay = m->h - 1 - y1; by = m->h - 1 - y0; }
        for (int y = ay; y <= by; y++)
            for (int x = ax; x <= bx; x++) {
                if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1 || protected_tile(m, bases, x, y) || m->sid[y][x] ||
                    spawn_tile(m, x, y) || m->type[y][x] == TILE_WATER) continue;
                map_set(m, x, y, TILE_WATER);
                n++;
            }
        for (int y = ay - width; y <= by + width; y++)
            for (int x = ax - width; x <= bx + width; x++) {
                int near = 0;
                if (x < 1 || y < 1 || x >= m->w - 1 || y >= m->h - 1 || m->sid[y][x] || protected_tile(m, bases, x, y) ||
                    !shore_ground(m->type[y][x])) continue;
                for (int dy = -width; dy <= width && !near; dy++)
                    for (int dx = -width; dx <= width && !near; dx++)
                        near = dx * dx + dy * dy <= width * width + width && map_get(m, x + dx, y + dy) == TILE_WATER;
                if (near) { map_set(m, x, y, TILE_SHALLOW); n++; }
            }
    }
    return n;
}
int map_test_setup(const char *map_text, int arena, uint32_t seed, int team, int allies, int foes, int level,
                   struct MatchSetup *out) {
    int room[2] = {0, 0}, me = team & 1, p = 0, k;
    MatchSetup ms;
    memset(&ms, 0, sizeof ms);
    ms.seed = seed;
    ms.versus = 1;
    ms.camp_garages = 4;
    if (arena) ms.extras = EXTRA_ANNIHILATION;
    if (!map_text || match_room_sides(&ms, map_text, room) <= 0) return -1;
    if (room[me] < 1) return -1;
    if (allies > room[me] - 1) allies = room[me] - 1;   /* (what the map holds: its garages or spawn points) */
    if (foes > room[me ^ 1]) foes = room[me ^ 1];
    if (ms.extras & EXTRA_ANNIHILATION) {                /* every tank for itself: one pool of spawn points */
        int total = room[0] + room[1] > 0 ? room[0] + room[1] : MATCH_PLAYERS;
        if (1 + allies + foes > total) foes = total - 1 - allies;
        if (foes < 0) { foes = 0; allies = total - 1; }
    }
    ms.cls[p] = TANK_MEDIUM; ms.team[p] = (uint8_t)me; p++;
    for (k = 0; k < allies; k++, p++) { ms.cls[p] = TANK_MEDIUM; ms.team[p] = (uint8_t)me; ms.bot[p] = (uint8_t)level; }
    for (k = 0; k < foes; k++, p++) { ms.cls[p] = TANK_MEDIUM; ms.team[p] = (uint8_t)(me ^ 1); ms.bot[p] = (uint8_t)level; }
    ms.players = (uint8_t)p;
    ms.ai_level = (uint8_t)level;
    *out = ms;
    return 0;
}
