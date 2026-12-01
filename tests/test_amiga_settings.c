/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include "platform/amiga/menu_settings.h"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

int main(void)
{
    AmigaMenuSettings saved, loaded;
    int tank, slot;
    FILE *file;
    remove(OFP_AMIGA_SETTINGS_FILE);
    remove(OFP_AMIGA_SETTINGS_FILE ".bak");
    amiga_settings_load(&saved);
    saved.high_contrast = saved.reduced_flashes = 1;
    for (tank = -1; tank <= TANK_RHINO; tank++) {
        for (slot = 0; slot < AMIGA_PROFILES; slot++) {
            AmigaProfile *profile = &saved.profile[slot];
            snprintf(profile->name, sizeof profile->name, "Pilot%d", slot);
            memset(profile->session, 'a' + slot, 64);
            profile->session[64] = 0;
            memset(profile->cloud_revision, '0' + slot, 64);
            profile->cloud_revision[64] = 0;
            profile->tank = tank;
            profile->cloud_dirty = slot % 2;
        }
        CHECK(amiga_settings_save(&saved) == 0);
        amiga_settings_load(&loaded);
        CHECK(loaded.high_contrast && loaded.reduced_flashes);
        for (slot = 0; slot < AMIGA_PROFILES; slot++) {
            CHECK(loaded.profile[slot].tank == tank);
            CHECK(loaded.profile[slot].cloud_dirty == saved.profile[slot].cloud_dirty);
            CHECK(!strcmp(loaded.profile[slot].session, saved.profile[slot].session));
            CHECK(!strcmp(loaded.profile[slot].cloud_revision, saved.profile[slot].cloud_revision));
        }
    }
    /* Existing configs keep their tank selection and have no revision yet. */
    file = fopen(OFP_AMIGA_SETTINGS_FILE, "w");
    CHECK(file);
    fputs("p0=Legacy\nv0=1\nq1=invalid-revision\n", file);
    CHECK(fclose(file) == 0);
    amiga_settings_load(&loaded);
    CHECK(!loaded.high_contrast && !loaded.reduced_flashes);
    CHECK(loaded.profile[0].tank == TANK_MEDIUM);
    CHECK(!loaded.profile[0].cloud_revision[0]);
    CHECK(!loaded.profile[1].cloud_revision[0]);
    remove(OFP_AMIGA_SETTINGS_FILE);
    puts("Amiga cloud revision and favorite tank persistence: ok");
    return 0;
}
