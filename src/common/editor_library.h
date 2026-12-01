/* SPDX-License-Identifier: MIT */
#ifndef OFP_EDITOR_LIBRARY_H
#define OFP_EDITOR_LIBRARY_H
#include "common/map_edit.h"
#define EDITOR_LIBRARY_MAX 32
#define EDITOR_RECENT_MAX 12
#define EDITOR_LIBRARY_BYTES (MAPFILE_MAX + 64)
enum { EDITOR_PREFAB = 1, EDITOR_VERSION = 2 };
typedef struct {
    int slot, kind, biome;
    unsigned stamp;
    char name[41];
} EditorLibraryEntry;
/* The caller creates dir (with trailing separator). Names are labels, never paths.
 * New entries use a free slot and never replace existing versions/prefabs. */
int editor_library_list(const char *dir, int kind, EditorLibraryEntry out[EDITOR_LIBRARY_MAX]);
int editor_library_save(const char *dir, int kind, const char *name, int biome, const MapClip *clip,
                        const char *map_text, char error[64]);
int editor_library_read(const char *dir, const EditorLibraryEntry *entry, MapClip *clip, char *text,
                        size_t cap, char error[64]);
int editor_library_delete(const char *dir, const EditorLibraryEntry *entry);
int editor_recent_read(const char *dir, char paths[EDITOR_RECENT_MAX][1024]);
int editor_recent_add(const char *dir, const char *path);
/* New unique local .ofpmap, no origin/private sidecars. Caller writes it. */
int editor_copy_path(const char *dir, const char *label, char path[1024]);
#endif
