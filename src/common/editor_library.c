/* SPDX-License-Identifier: MIT */
#include "common/editor_library.h"
#include "common/recovery.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int fail(char e[64], const char *s) {
    snprintf(e, 64, "%s", s);
    return -1;
}
static int filename(char out[1200], const char *dir, int kind, int slot) {
    if ((kind != EDITOR_PREFAB && kind != EDITOR_VERSION) || slot < 0 || slot >= EDITOR_LIBRARY_MAX)
        return -1;
    return snprintf(out, 1200, "%s%s-%02d.ofplib", dir, kind == EDITOR_PREFAB ? "prefab" : "version", slot) >=
                   1200
               ? -1
               : 0;
}
static unsigned digest(const unsigned char *s, size_t n) {
    unsigned h = 2166136261u;
    while (n--)
        h = (h ^ *s++) * 16777619u;
    return h;
}
static int label_ok(const char *s) {
    size_t n = strlen(s);
    if (!n || n > 40)
        return 0;
    while (*s) {
        if ((unsigned char)*s < 32 || (unsigned char)*s > 126)
            return 0;
        s++;
    }
    return 1;
}
/* a trigger in a prefab file: 14 bytes of fields (16-bit ones high byte first), then its 40-byte text */
enum { TRIG_BYTES = 14 + MAP_TRIGGER_TEXT };
static void trig_pack(const MapTrigger *t, unsigned char *b) {
    b[0] = t->cond; b[1] = t->cond_side; b[2] = t->act; b[3] = t->act_side; b[4] = t->repeat;
    b[5] = (unsigned char)(t->cval >> 8); b[6] = (unsigned char)t->cval;
    b[7] = (unsigned char)(t->cdelay >> 8); b[8] = (unsigned char)t->cdelay;
    b[9] = t->cx; b[10] = t->cy; b[11] = t->ax; b[12] = t->ay; b[13] = t->aval;
    memcpy(b + 14, t->text, MAP_TRIGGER_TEXT);
}
static void trig_unpack(MapTrigger *t, const unsigned char *b) {
    t->cond = b[0]; t->cond_side = b[1]; t->act = b[2]; t->act_side = b[3]; t->repeat = b[4];
    t->cval = (uint16_t)(b[5] << 8 | b[6]); t->cdelay = (uint16_t)(b[7] << 8 | b[8]);
    t->cx = b[9]; t->cy = b[10]; t->ax = b[11]; t->ay = b[12]; t->aval = b[13];
    memcpy(t->text, b + 14, MAP_TRIGGER_TEXT);
}
static int clip_valid(const MapClip *c) {
    unsigned char occupied[MAP_CLIP_MAX][MAP_CLIP_MAX] = {{0}};
    if (c->w < 1 || c->h < 1 || c->w > MAP_CLIP_MAX || c->h > MAP_CLIP_MAX || c->n < 0 ||
        c->n > MAP_CLIP_STRUCTS)
        return 0;
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++)
            if (c->tiles[y][x] >= TILE_COUNT || c->tiles[y][x] == TILE_BUILDING)
                return 0;
    for (int i = 0; i < c->n; i++) {
        const MapClipStructure *s = &c->st[i];
        if (!s->type || s->type >= ST_TYPE_COUNT)
            return 0;
        const StructInfo *f = &struct_info[s->type];
        if (s->x + f->w > c->w || s->y + f->h > c->h)
            return 0;
        for (int y = s->y; y < s->y + f->h; y++)
            for (int x = s->x; x < s->x + f->w; x++)
                if (occupied[y][x]++ || c->tiles[y][x] != TILE_SAND)
                    return 0;
    }
    return 1;
}
static int read_entry(const char *dir, int kind, int slot, EditorLibraryEntry *entry, MapClip *clip,
                      char *text, size_t cap) {
    char path[1200], header[160], label[48];
    unsigned length, sum, stamp;
    int biome, used = 0, ok = 0;
    unsigned char *bytes = NULL;
    FILE *f;
    if (filename(path, dir, kind, slot) || !(f = fopen(path, "rb")))
        return -1;
    if (!fgets(header, sizeof header, f) ||
        sscanf(header, "OFPLIB 1 %u %x %u %d %n", &length, &sum, &stamp, &biome, &used) != 4 || !used ||
        header[used] || !length || length > EDITOR_LIBRARY_BYTES || biome < 0 || biome >= BIOME_COUNT)
        goto done;
    if (!fgets(label, sizeof label, f))
        goto done;
    char *nl = strchr(label, '\n');
    if (!nl)
        goto done;
    *nl = 0;
    if (!label_ok(label))
        goto done;
    bytes = malloc((size_t)length + 1);
    if (!bytes)
        goto done;
    if (fread(bytes, 1, length, f) != length || fgetc(f) != EOF || ferror(f) || digest(bytes, length) != sum)
        goto done;
    bytes[length] = 0;
    if (kind == EDITOR_PREFAB) {
        if (length < 4)
            goto done;
        MapClip *c = calloc(1, sizeof *c);
        if (!c)
            goto done;
        c->w = bytes[0];
        c->h = bytes[1];
        c->n = bytes[2] * 256 + bytes[3];
        unsigned base = (unsigned)(4 + c->w * c->h + c->n * 3);
        if (c->w < 1 || c->w > 64 || c->h < 1 || c->h > 64 || c->n > MAP_CLIP_STRUCTS || length < base ||
            (length > base && (length < base + 4 || bytes[base] != 'S' || bytes[base + 1] != '1' ||
                               length != base + 4 + bytes[base + 2] * 4u + bytes[base + 3] * (unsigned)TRIG_BYTES))) {
            free(c);
            goto done;
        }
        unsigned k = 4;
        for (int y = 0; y < c->h; y++)
            for (int x = 0; x < c->w; x++)
                c->tiles[y][x] = bytes[k++];
        for (int i = 0; i < c->n; i++) {
            c->st[i].type = bytes[k++];
            c->st[i].x = bytes[k++];
            c->st[i].y = bytes[k++];
        }
        c->with_scripts = 1;                             /* (a prefab: its zones and triggers come with it) */
        if (length > base) {
            k = base + 2;
            c->nzones = bytes[k++];
            c->ntrig = bytes[k++];
            for (int i = 0; i < c->nzones && i < MAP_ZONES; i++, k += 4)
                c->zones[i] = (MapZone){1, bytes[k], bytes[k + 1], bytes[k + 2], bytes[k + 3]};
            for (int i = 0; i < c->ntrig && i < MAP_TRIGGERS; i++, k += TRIG_BYTES)
                trig_unpack(&c->trig[i], bytes + k);
        }
        if (!clip_valid(c) || !map_clip_scripts_valid(c)) {
            free(c);
            goto done;
        }
        if (clip)
            *clip = *c;
        free(c);
    } else {
        if (memchr(bytes, 0, length) || length >= MAPFILE_MAX)
            goto done;
        if (text) {
            if (length >= cap)
                goto done;
            memcpy(text, bytes, length + 1);
        }
    }
    if (entry) {
        entry->kind = kind;
        entry->slot = slot;
        entry->biome = biome;
        entry->stamp = stamp;
        snprintf(entry->name, sizeof entry->name, "%.40s", label);
    }
    ok = 1;
done:
    free(bytes);
    fclose(f);
    return ok ? 0 : -1;
}
int editor_library_list(const char *dir, int kind, EditorLibraryEntry out[EDITOR_LIBRARY_MAX]) {
    int n = 0;
    for (int i = 0; i < EDITOR_LIBRARY_MAX; i++)
        if (!read_entry(dir, kind, i, &out[n], NULL, NULL, 0))
            n++;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && out[j].stamp > out[j - 1].stamp; j--) {
            EditorLibraryEntry t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    return n;
}
int editor_library_read(const char *dir, const EditorLibraryEntry *e, MapClip *clip, char *text, size_t cap,
                        char error[64]) {
    if (read_entry(dir, e->kind, e->slot, NULL, clip, text, cap))
        return fail(error, "COULD NOT READ LIBRARY ENTRY");
    error[0] = 0;
    return 0;
}
int editor_library_save(const char *dir, int kind, const char *name, int biome, const MapClip *clip,
                        const char *text, char error[64]) {
    unsigned char *bytes;
    size_t length;
    char path[1200], temp[1240];
    FILE *f;
    int slot, ok;
    if (!label_ok(name) || biome < 0 || biome >= BIOME_COUNT ||
        (kind != EDITOR_PREFAB && kind != EDITOR_VERSION))
        return fail(error, "USE A NAME OF 1 TO 40 CHARACTERS");
    if (kind == EDITOR_PREFAB) {
        if (!clip || !clip_valid(clip))
            return fail(error, "SELECT A COMPLETE PREFAB FIRST");
        length = 4 + clip->w * clip->h + clip->n * 3;
        if (clip->nzones || clip->ntrig) {
            if (!map_clip_scripts_valid(clip))
                return fail(error, "PREFAB ZONES OR TRIGGERS ARE INVALID");
            length += 4 + clip->nzones * 4 + clip->ntrig * TRIG_BYTES;
        }
    } else {
        if (!text || !(length = strlen(text)) || length >= MAPFILE_MAX)
            return fail(error, "CANNOT STORE THIS VERSION");
    }
    bytes = malloc(length);
    if (!bytes)
        return fail(error, "NOT ENOUGH MEMORY");
    if (kind == EDITOR_PREFAB) {
        unsigned k = 4;
        bytes[0] = (unsigned char)clip->w;
        bytes[1] = (unsigned char)clip->h;
        bytes[2] = (unsigned char)(clip->n >> 8);
        bytes[3] = (unsigned char)clip->n;
        for (int y = 0; y < clip->h; y++)
            for (int x = 0; x < clip->w; x++)
                bytes[k++] = clip->tiles[y][x];
        for (int i = 0; i < clip->n; i++) {
            bytes[k++] = clip->st[i].type;
            bytes[k++] = clip->st[i].x;
            bytes[k++] = clip->st[i].y;
        }
        if (clip->nzones || clip->ntrig) {               /* "S1": its scripted events */
            bytes[k++] = 'S'; bytes[k++] = '1';
            bytes[k++] = (unsigned char)clip->nzones; bytes[k++] = (unsigned char)clip->ntrig;
            for (int i = 0; i < clip->nzones; i++) {
                bytes[k++] = clip->zones[i].x; bytes[k++] = clip->zones[i].y;
                bytes[k++] = clip->zones[i].w; bytes[k++] = clip->zones[i].h;
            }
            for (int i = 0; i < clip->ntrig; i++, k += TRIG_BYTES) trig_pack(&clip->trig[i], bytes + k);
        }
    } else
        memcpy(bytes, text, length);
    for (slot = 0; slot < EDITOR_LIBRARY_MAX; slot++) {
        filename(path, dir, kind, slot);
        errno = 0;
        f = fopen(path, "rb");
        if (f) {
            fclose(f);
            continue;
        }
        if (errno == ENOENT)
            break;
    }
    if (slot == EDITOR_LIBRARY_MAX) {
        free(bytes);
        return fail(error, "LIBRARY FULL; REMOVE AN OLD ENTRY");
    }
    snprintf(temp, sizeof temp, "%s.tmp", path);
    f = fopen(temp, "wb");
    if (!f) {
        free(bytes);
        return fail(error, "COULD NOT WRITE LIBRARY");
    }
    ok = fprintf(f, "OFPLIB 1 %u %08x %u %d\n%s\n", (unsigned)length, digest(bytes, length),
                 (unsigned)time(NULL), biome, name) > 0 &&
         fwrite(bytes, 1, length, f) == length;
    free(bytes);
    if (fclose(f))
        ok = 0;
    if (ok) {
        f = fopen(path, "rb");
        if (f) {
            fclose(f);
            ok = 0;
        } else if (rename(temp, path))
            ok = 0;
    }
    if (!ok) {
        remove(temp);
        return fail(error, "COULD NOT SAVE LIBRARY ENTRY");
    }
    error[0] = 0;
    return 0;
}
int editor_library_delete(const char *dir, const EditorLibraryEntry *e) {
    char path[1200];
    return filename(path, dir, e->kind, e->slot) ? -1 : remove(path);
}
int editor_recent_read(const char *dir, char paths[EDITOR_RECENT_MAX][1024]) {
    char prefix[1200], *text = malloc(EDITOR_RECENT_MAX * 1024 + 1);
    int n = 0;
    if (!text)
        return 0;
    snprintf(prefix, sizeof prefix, "%srecent", dir);
    if (recovery_read(prefix, text, EDITOR_RECENT_MAX * 1024 + 1)) {
        char *p = text;
        while (*p && n < EDITOR_RECENT_MAX) {
            char *nl = strchr(p, '\n');
            if (!nl)
                break;
            *nl = 0;
            size_t len = strlen(p);
            if (len && len < 1024) {
                FILE *f = fopen(p, "rb");
                if (f) {
                    fclose(f);
                    snprintf(paths[n++], 1024, "%s", p);
                }
            }
            p = nl + 1;
        }
    }
    free(text);
    return n;
}
int editor_recent_add(const char *dir, const char *path) {
    if (!path || !path[0] || strlen(path) >= 1024 || strpbrk(path, "\r\n"))
        return -1;
    char (*paths)[1024] = malloc(EDITOR_RECENT_MAX * 1024), *text = malloc(EDITOR_RECENT_MAX * 1024 + 1),
         prefix[1200];
    if (!paths || !text) {
        free(paths);
        free(text);
        return -1;
    }
    int n = editor_recent_read(dir, paths), count = 1;
    size_t used = (size_t)snprintf(text, EDITOR_RECENT_MAX * 1024 + 1, "%s\n", path);
    for (int i = 0; i < n && count < EDITOR_RECENT_MAX; i++)
        if (strcmp(paths[i], path)) {
            used += (size_t)snprintf(text + used, EDITOR_RECENT_MAX * 1024 + 1 - used, "%s\n", paths[i]);
            count++;
        }
    snprintf(prefix, sizeof prefix, "%srecent", dir);
    int result = recovery_write(prefix, text);
    free(paths);
    free(text);
    return result;
}
int editor_copy_path(const char *dir, const char *label, char path[1024]) {
    char slug[41];
    int n = 0;
    for (; *label && n < 40; label++) {
        unsigned char c = (unsigned char)*label;
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            slug[n++] = (char)c;
        else if (n && slug[n - 1] != '-')
            slug[n++] = '-';
    }
    if (!n)
        slug[n++] = 'm', slug[n++] = 'a', slug[n++] = 'p';
    slug[n] = 0;
    for (int i = 1; i < 10000; i++) {
        if (snprintf(path, 1024, "%s%s-%03d.ofpmap", dir, slug, i) >= 1024)
            return -1;
        const char *suffix[] = {"", ".origin", ".private", ".bak"};
        int available = 1;
        for (int k = 0; k < 4; k++) {
            char test[1100];
            snprintf(test, sizeof test, "%s%s", path, suffix[k]);
            errno = 0;
            FILE *f = fopen(test, "rb");
            if (f) {
                fclose(f);
                available = 0;
            } else if (errno != ENOENT)
                available = 0;
        }
        if (available)
            return 0;
    }
    path[0] = 0;
    return -1;
}
