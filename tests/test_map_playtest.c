/* SPDX-License-Identifier: MIT */
#include "common/map_edit.h"
#include "common/map_playtest.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Game g;
static char text[MAPFILE_MAX];
int main(void) {
    Map legacy = {0};
    legacy.arena = 1;
    assert(map_playtest_mode(&legacy, "OFPMAP 1\nmodes=deathmatch,warlord\n") == MAP_MODE_TDM);
    legacy.arena = 0;
    assert(map_playtest_mode(&legacy, "OFPMAP 1\nmodes=conquest\n") == MAP_MODE_CONQUEST);
    assert(map_playtest_mode(&legacy, "OFPMAP 1\n") == MAP_MODE_FLAG);
    char error[64];
    g.biome = BIOME_DESERT;
    assert(!map_edit_template(&g, MAP_MODE_CONQUEST, 2, SIZE_SMALL, error));
    assert(mapfile_save(&g.map, g.bases, BIOME_DESERT, "</script><script>bad()</script>", text, sizeof text));
    MapPlaytest *a = map_playtest_begin(text, 2, 2), *b = map_playtest_begin(text, 2, 2);
    assert(a && b);
    unsigned iterations = 0;
    while (!map_playtest_step(a, 37)) {
        assert(++iterations < 10000);
    }
    while (!map_playtest_step(b, 19)) {
    }
    MapPlaytestStats x, y;
    map_playtest_stats(a, &x);
    map_playtest_stats(b, &y);
    assert(x.completed == 4 && !x.failed);
    assert(!memcmp(&x, &y, sizeof x));
    assert(x.wins[0] + x.wins[1] + x.draws == 4);
    FILE *f = tmpfile();
    assert(f && !map_playtest_html(a, f));
    rewind(f);
    char *html = calloc(1, 200001);
    assert(html);
    size_t n = fread(html, 1, 200000, f);
    assert(n > 1000 && !strstr(html, "<script>bad()"));
    assert(strstr(html, "\\u003c/script\\u003e"));
    assert(strstr(html, "early_count\?\?"));
    fclose(f);
    free(html);
    assert(map_playtest_comparable(a, b));
    assert(map_playtest_matches(a, text));
    text[10] ^= 1;
    assert(!map_playtest_matches(a, text));
    text[10] ^= 1;
    FILE *comparison = tmpfile();
    assert(comparison && !map_playtest_compare_html(a, b, comparison));
    fclose(comparison);
    assert(map_playtest_heat(a, MAP_HEAT_DEATHS, -1, -1) == 0 && map_playtest_map(a));
    map_playtest_free(b);
    b = map_playtest_begin(text, 1, 2);
    assert(b);
    map_playtest_cancel(b);
    assert(map_playtest_step(b, 1));
    map_playtest_stats(b, &y);
    assert(y.cancelled && !y.completed);
    map_playtest_free(a);
    map_playtest_free(b);
    puts("Map bot playtests: paired deterministic batches, bounded stepping, cancellation and escaped "
         "standalone report passed");
    return 0;
}
