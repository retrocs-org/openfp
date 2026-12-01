/* SPDX-License-Identifier: MIT */
#ifndef OFP_AMIGA_PUBLIC_SERVERS_H
#define OFP_AMIGA_PUBLIC_SERVERS_H

#include "platform/amiga/menu_settings.h"
#include "common/cloud.h"
#include "common/social_panel.h"

enum { AMIGA_PUBLIC_SERVERS = 24 };

typedef struct {
    char address[AMIGA_ADDRESS];
    char name[35];
    unsigned players, capacity;
    uint32_t build;
    int running, locked;
} AmigaPublicServer;

typedef struct {
    AmigaPublicServer server[AMIGA_PUBLIC_SERVERS];
    char reply[40], script[40], done[40], error[96];
    uint32_t started;
    int count, pending;
} AmigaPublicList;

typedef struct { AmigaPublicList job; char input[48]; } AmigaCloudJob;
int amiga_cloud_worker(const char *path);
int amiga_cloud_start(AmigaCloudJob *job, const AmigaProfile *profile);
int amiga_cloud_poll(AmigaCloudJob *job, int *result, char revision[65]);
typedef struct { AmigaPublicList job; char input[48], cancel[56],result[56]; int cancelled; } AmigaAccountJob;
int amiga_account_worker(const char *path);
int amiga_account_start(AmigaAccountJob *job,const char *username,const char *email,const char *password,int create,const char *session);
int amiga_account_poll(AmigaAccountJob *job,int *result,CloudAccount *account,char error[96]);
void amiga_account_cancel(AmigaAccountJob *job);
typedef struct {AmigaAccountJob job;char path[160],session[65];} AmigaMapJob;
int amiga_map_worker(const char *path);
int amiga_map_start(AmigaMapJob *job,const char *path,const AmigaProfile *profile);
int amiga_map_poll(AmigaMapJob *job,const AmigaProfile *profile,char error[96]);
enum { AMIGA_LIBRARY_LIST, AMIGA_LIBRARY_SAVE, AMIGA_LIBRARY_GET, AMIGA_LIBRARY_DELETE };
typedef struct {
    char id[33], name[65];
    int revision;
} AmigaPrivateDraft;
typedef struct {
    AmigaAccountJob job;
    char session[65], path[160], owner[33], id[33], restored[160], message[96];
    int action, revision, count;
    AmigaPrivateDraft draft[20];
} AmigaLibrary;
int amiga_library_worker(const char *path);
int amiga_library_start(AmigaLibrary *job, const AmigaProfile *profile, int action, const char *path,
                        const char *id, int revision);
int amiga_library_poll(AmigaLibrary *job, const AmigaProfile *profile);
typedef AmigaAccountJob AmigaSocialJob;
int amiga_social_worker(const char *path);
int amiga_social_start(AmigaSocialJob *job,const AmigaProfile *profile,const SocialRequest *request);
int amiga_social_poll(AmigaSocialJob *job,int *result,CloudSocial *social,char error[96]);
int amiga_job_start(AmigaPublicList *job,const char *args);
int amiga_job_ready(AmigaPublicList *job); /* 0 pending, 1 success, -1 timeout/failure */
void amiga_job_cleanup(AmigaPublicList *job);
struct WBStartup;
void amiga_worker_workbench(const struct WBStartup *startup);
int amiga_public_worker(void);
int amiga_public_start(AmigaPublicList *list);
/* Returns 0 while pending, 1 on success, and -1 if the fetch failed. */
int amiga_public_poll(AmigaPublicList *list);
/* the map editor's F8: MY MAP (path) to the web site's gallery, by author (a job like the list's:
 * started in the background, polled: 0 on its way, 1 shared, -2 ten a day already, -1 failed) */
int amiga_share_worker(const char *path, const char *author);
int amiga_share_start(AmigaPublicList *job, const char *path, const char *author);
int amiga_share_poll(AmigaPublicList *job);
#endif
