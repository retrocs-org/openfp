/* SPDX-License-Identifier: MIT */
#include "common/editor_library.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Game g;
int main(void) {
    EditorLibraryEntry entries[EDITOR_LIBRARY_MAX];
    MapClip c = {0}, copy = {0};
    char error[64], path[1024];
    for (int kind = 1; kind <= 2; kind++) {
        int n = editor_library_list(TEST_DIR, kind, entries);
        for (int i = 0; i < n; i++)
            assert(!editor_library_delete(TEST_DIR, &entries[i]));
    }
    c.w = 5;
    c.h = 4;
    c.tiles[0][0] = TILE_ROAD;
    c.n = 1;
    c.st[0] = (MapClipStructure){ST_BUNKER, 2, 1, TEAM_PLAYER};
    assert(!editor_library_save(TEST_DIR, EDITOR_PREFAB, "Crossing", BIOME_DESERT, &c, NULL, error));
    assert(editor_library_list(TEST_DIR, EDITOR_PREFAB, entries) == 1);
    assert(!strcmp(entries[0].name, "Crossing"));
    assert(!editor_library_read(TEST_DIR, &entries[0], &copy, NULL, 0, error));
    c.with_scripts = 1;                                  /* (read from the library: a prefab's scripts paste) */
    assert(!memcmp(&c, &copy, sizeof c));
    c.with_scripts = 0;
    assert(!map_edit_template(&g, MAP_MODE_FLAG, 4, SIZE_LARGE, error));
    assert(!map_clip_paste(&g.map, g.bases, &copy, 60, 60, 1, BIOME_DESERT, error));
    assert(g.map.sid[61][62] && g.map.type[60][60] == TILE_ROAD);
    {   /* a prefab with its scripted events: an ambush zone, a gun built when you enter it, a message after */
        static Game src;
        MapClip ambush, back;
        int k, zones = 0;
        assert(!map_edit_template(&src, MAP_MODE_FLAG, 4, SIZE_LARGE, error));
        src.map.zones[0] = (MapZone){1, 52, 52, 4, 3};                    /* inside the copy */
        src.map.zones[1] = (MapZone){1, 10, 10, 2, 2};                    /* outside it */
        src.map.triggers[0] = (MapTrigger){TRIG_ENTER, TRIG_SIDE_CAMP, TRIGA_BUILD, TRIG_SIDE_FORTRESS, 0, 1, 0, 0, 0, 57, 51, ST_T_CANNON, ""};
        src.map.triggers[1] = (MapTrigger){TRIG_TIME, 0, TRIGA_MESSAGE, TRIG_SIDE_ANY, 0, 30, 0, 0, 0, 0, 0, 0, "Not ours"};
        src.map.triggers[2] = (MapTrigger){TRIG_AFTER, 0, TRIGA_MESSAGE, TRIG_SIDE_CAMP, 0, 1, 2, 0, 0, 0, 0, 0, "Ambush!"};
        src.map.triggers[3] = (MapTrigger){TRIG_ENTER, TRIG_SIDE_ANY, TRIGA_MESSAGE, TRIG_SIDE_ANY, 0, 2, 0, 0, 0, 0, 0, 0, "Far away"};
        src.map.num_triggers = 4;
        assert(!map_clip_copy(&ambush, &src.map, 50, 50, 59, 57, error));
        assert(ambush.nzones == 1 && ambush.ntrig == 2 && !ambush.with_scripts);
        assert(ambush.zones[0].x == 2 && ambush.zones[0].y == 2 && ambush.trig[0].ax == 7 && ambush.trig[0].ay == 1);
        assert(ambush.trig[1].cond == TRIG_AFTER && ambush.trig[1].cval == 1 && !strcmp(ambush.trig[1].text, "Ambush!"));
        back = ambush;                                    /* a half turn and back again: where it was */
        assert(!map_clip_transform(&back, 2, 0, 0, error));
        assert(back.zones[0].x == 10 - 2 - 4 && back.zones[0].y == 8 - 2 - 3 && back.trig[0].ax == 10 - 1 - 7);
        assert(!map_clip_transform(&back, 2, 0, 0, error));
        assert(!memcmp(back.zones, ambush.zones, sizeof back.zones) && !memcmp(back.trig, ambush.trig, sizeof back.trig));
        assert(!editor_library_save(TEST_DIR, EDITOR_PREFAB, "Ambush", BIOME_DESERT, &ambush, NULL, error));
        int n = editor_library_list(TEST_DIR, EDITOR_PREFAB, entries);
        for (k = 0; k < n && strcmp(entries[k].name, "Ambush"); k++) {}
        assert(k < n && !editor_library_read(TEST_DIR, &entries[k], &back, NULL, 0, error));
        assert(back.with_scripts && back.nzones == 1 && back.ntrig == 2 && !memcmp(back.trig, ambush.trig, sizeof ambush.trig[0] * 2));
        g.map.zones[0] = (MapZone){1, 5, 5, 2, 2};       /* (the destination's own: kept, the new one takes slot 2) */
        g.map.triggers[0] = src.map.triggers[1]; g.map.num_triggers = 1;
        assert(!map_clip_paste(&g.map, g.bases, &back, 70, 40, 1, BIOME_DESERT, error));
        for (k = 0; k < MAP_ZONES; k++) zones += g.map.zones[k].used;
        assert(zones == 2 && g.map.zones[1].x == 72 && g.map.zones[1].y == 42 && g.map.num_triggers == 3);
        assert(g.map.triggers[1].cval == 2 && g.map.triggers[1].ax == 77 && g.map.triggers[1].ay == 41);
        assert(g.map.triggers[2].cond == TRIG_AFTER && g.map.triggers[2].cval == 2);
        ambush.with_scripts = 0;                          /* an ordinary copy: no scripts pasted */
        assert(!map_clip_paste(&g.map, g.bases, &ambush, 70, 60, 1, BIOME_DESERT, error) && g.map.num_triggers == 3);
    }
    assert(
        editor_library_save(TEST_DIR "missing/", EDITOR_PREFAB, "Unwritable", BIOME_DESERT, &c, NULL, error));
    assert(editor_library_save(TEST_DIR, 3, "Unknown", BIOME_DESERT, &c, NULL, error));
    c.st[0].x = 4;
    assert(editor_library_save(TEST_DIR, EDITOR_PREFAB, "Bad", BIOME_DESERT, &c, NULL, error));
    c.st[0].x = 2;
    assert(editor_library_save(TEST_DIR, EDITOR_PREFAB, "Bad\nLabel", BIOME_DESERT, &c, NULL, error));
    char *text = malloc(MAPFILE_MAX), *loaded = malloc(MAPFILE_MAX);
    assert(text && loaded);
    assert(mapfile_save_draft(&g.map, g.bases, BIOME_DESERT, "Crossing", text, MAPFILE_MAX));
    assert(!editor_library_save(TEST_DIR, EDITOR_VERSION, "Before bridge", BIOME_DESERT, NULL, text, error));
    assert(editor_library_list(TEST_DIR, EDITOR_VERSION, entries) == 1);
    assert(!editor_library_read(TEST_DIR, &entries[0], NULL, loaded, MAPFILE_MAX, error));
    assert(!strcmp(text, loaded));
    assert(editor_library_read(TEST_DIR, &entries[0], NULL, loaded, 5, error));
    for (int i = 1; i < EDITOR_LIBRARY_MAX; i++)
        assert(!editor_library_save(TEST_DIR, EDITOR_VERSION, "Version", BIOME_DESERT, NULL, text, error));
    assert(editor_library_save(TEST_DIR, EDITOR_VERSION, "Too many", BIOME_DESERT, NULL, text, error));
    assert(editor_library_list(TEST_DIR, EDITOR_VERSION, entries) == EDITOR_LIBRARY_MAX);
    /* Labels are not paths; a separate copy never reuses an existing map or its identity. */
    assert(!editor_copy_path(TEST_DIR, "../../Published Map", path));
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("original", f);
    fclose(f);
    char other[1024];
    assert(!editor_copy_path(TEST_DIR, "../../Published Map", other));
    assert(strcmp(path, other) && !strstr(other, ".."));
    assert(!editor_recent_add(TEST_DIR, path));
    assert(!editor_recent_add(TEST_DIR, path));
    char (*recent)[1024] = malloc(EDITOR_RECENT_MAX * 1024);
    assert(recent);
    assert(editor_recent_read(TEST_DIR, recent) == 1 && !strcmp(recent[0], path));
    assert(editor_recent_add(TEST_DIR, "bad\npath"));
    remove(path);
    assert(!editor_recent_read(TEST_DIR, recent));
    free(recent);
    /* A torn or modified entry is hidden rather than partially restored. */
    snprintf(path, sizeof path, "%sversion-%02d.ofplib", TEST_DIR, entries[0].slot);
    f = fopen(path, "ab");
    assert(f);
    fputc('x', f);
    fclose(f);
    assert(editor_library_read(TEST_DIR, &entries[0], NULL, loaded, MAPFILE_MAX, error));
    assert(editor_library_list(TEST_DIR, EDITOR_VERSION, entries) == EDITOR_LIBRARY_MAX - 1);
    for (int slot = 0; slot < EDITOR_LIBRARY_MAX; slot++)
        for (int kind = 1; kind <= 2; kind++) {
            EditorLibraryEntry e = {0};
            e.kind = kind;
            e.slot = slot;
            editor_library_delete(TEST_DIR, &e);
        }
    free(text);
    free(loaded);
    puts("editor library: prefab integrity, complete structures, versions, full library, copies and recent "
         "maps ok");
    return 0;
}
