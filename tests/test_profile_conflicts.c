/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "platform/sdl2/profiles.c"
static SDL_atomic_t entered,gate;
static CloudAccount remote;
static int fail_write,fail_read,writes;
int fixture_login(CloudAccount *account,const char *username,const char *email,const char *password,int create,char error[96],CloudCancel cancel,void *ctx)
{(void)cancel;(void)ctx;assert(!*username&&!strcmp(email,"pilot@example.invalid")&&!create);(void)error;assert(!strcmp(password,"fixture-only"));SDL_AtomicSet(&entered,1);while(SDL_AtomicGet(&gate)){if(cancel&&cancel(ctx))return CLOUD_ERROR;SDL_Delay(1);}*account=remote;return 0;}

static CloudPreferences sent;static char expected[65];
int fixture_profile_load(const char *session,CloudAccount *account,char error[96],CloudCancel cancel,void *ctx)
{(void)cancel;(void)ctx;(void)session;(void)error;SDL_AtomicSet(&entered,1);while(SDL_AtomicGet(&gate)){if(cancel&&cancel(ctx))return CLOUD_ERROR;SDL_Delay(1);}*account=remote;return fail_read;}
int fixture_profile_save(const char *session,const CloudPreferences *p,const char *revision,char next[65],char error[96],CloudCancel cancel,void *ctx)
{(void)cancel;(void)ctx;(void)session;(void)error;sent=*p;snprintf(expected,sizeof expected,"%s",revision);snprintf(next,65,"%064x",3);writes++;return fail_write;}
static void finish(void){Uint32 at=SDL_GetTicks();while(sync_profile.thread){profile_sync_finish();SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}}
static void resolve(int choice)
{prof[0].cloud_resolving=choice;prof[0].cloud_pull=1;sync_profile.retry_at=0;profile_sync_frame();finish();}
static void picker_click_at(int row, int clicks, int delete_button)
{
    SDL_Event event = {0};
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.clicks = clicks;
    event.button.x = delete_button ? (picker_sw + PICK_WIDTH) / 2 - 20 : picker_sw / 2;
    event.button.y = picker_row_y(row, (picker_sh - picker_height()) / 2);
    assert(signin_event(&event, 0));
}

static void picker_click(int row, int clicks) { picker_click_at(row, clicks, 0); }

static void check_picker(void)
{
    memset(&pk, 0, sizeof pk);
    memset(prof, 0, sizeof prof);
    nprof = 3;
    nslot = 1;
    slot[0].dev = DEV_PAD1;
    slot[0].profile = 2;
    strcpy(prof[0].name, "Remove");
    strcpy(prof[1].name, "Keep");
    strcpy(prof[2].name, "Signed in");
    prof[0].key[0] = 1;
    prof[1].key[0] = 2;
    prof[2].key[0] = 3;
    save();
    assert(!local_save_failed);
    signin_open(DEV_KEYS1);
    picker_click(nprof, 1);
    assert(pk.page == PICK_NEW);
    picker_click(0, 1);
    assert(pk.typing && !pk.cloud_ready);
    SDL_Event escape = {0};
    escape.type = SDL_KEYDOWN;
    escape.key.keysym.sym = SDLK_ESCAPE;
    assert(signin_event(&escape, 0) && !pk.typing && pk.page == PICK_NEW);
    picker_click(1, 1);
    assert(cu.open && cu.row == 1 && !cu.creating);
    size_t capacity;
    assert(cloud_ui_field(&capacity) == cu.email && capacity == sizeof cu.email);
    cloud_ui_close();
    assert(pk.page == PICK_NEW);
    picker_click(2, 1);
    assert(pk.page == PICK_SIGNIN);
    picker_click_at(2, 1, 1);
    assert(pk.page == PICK_SIGNIN && nprof == 3);
    picker_click_at(0, 1, 1);
    assert(pk.page == PICK_CONFIRM && pk.sel == 0);
    picker_click(1, 2);
    assert(pk.page == PICK_CONFIRM && nprof == 3);
    picker_click(0, 1);
    assert(pk.page == PICK_SIGNIN && nprof == 3);
    picker_click_at(0, 1, 1);
    SDL_setenv("OFP_TEST_PREF_PATH", TEST_PREF_DIR "/missing/", 1);
    picker_click(1, 1);
    assert(local_save_failed && nprof == 3 && !strcmp(prof[0].name, "Remove") && slot[0].profile == 2);
    SDL_setenv("OFP_TEST_PREF_PATH", TEST_PREF_DIR "/", 1);
    picker_click(1, 1);
    assert(!local_save_failed && nprof == 2 && slot[0].profile == 1 && !strcmp(signin_name(0), "Signed in"));
    signin_init();
    assert(nprof == 2 && !strcmp(prof[0].name, "Keep") && !strcmp(prof[1].name, "Signed in"));
}

int main(void)
{
    char error[96],revision[65]="";CloudPreferences local={1,2,1};assert(!SDL_Init(0));SDL_setenv("OFP_TEST_PREF_PATH",TEST_PREF_DIR "/",1);
    memset(&remote,0,sizeof remote);memset(remote.key,7,32);snprintf(remote.revision,65,"%064x",2);remote.has_preferences=remote.has_steering=1;remote.preferences=(CloudPreferences){3,9,0};
    assert(!cloud_resolve_preferences(remote.key,&remote,1,&local,revision,error)&&local.tank==1&&local.steer==1&&!strcmp(revision,remote.revision));
    assert(!cloud_resolve_preferences(remote.key,&remote,0,&local,revision,error)&&local.tank==3&&local.avatar==9&&local.steer==0);
    remote.has_steering=0;local.steer=1;assert(!cloud_resolve_preferences(remote.key,&remote,0,&local,revision,error)&&local.steer==1);remote.has_steering=1;
    uint8_t wrong[32]={0};assert(cloud_resolve_preferences(wrong,&remote,0,&local,revision,error)==CLOUD_SIGNIN_REQUIRED);
    nprof=1;memset(prof,0,sizeof prof);memcpy(prof[0].key,remote.key,32);strcpy(prof[0].name,"Fixture");snprintf(prof[0].session,65,"%064x",4);snprintf(prof[0].revision,65,"%064x",1);prof[0].cloud_dirty=1;prof[0].cloud_blocked=CLOUD_CONFLICT;prof[0].tank=1;prof[0].avatar=2;prof[0].steer=1;
    resolve(1);assert(prof[0].tank==3&&prof[0].avatar==9&&!prof[0].cloud_dirty&&!prof[0].cloud_blocked&&!strcmp(prof[0].revision,remote.revision));
    prof[0].tank=0;prof[0].avatar=4;prof[0].steer=1;prof[0].cloud_dirty=1;prof[0].cloud_blocked=CLOUD_CONFLICT;
    resolve(2);assert(prof[0].tank==0&&prof[0].avatar==4&&prof[0].cloud_dirty&&!prof[0].cloud_blocked);
    sync_profile.retry_at=0;profile_sync_frame();finish();assert(writes==1&&!strcmp(expected,remote.revision)&&sent.tank==0&&sent.steer==1&&!prof[0].cloud_dirty);
    /* A second device can still win the race after the explicit keep-local choice. */
    prof[0].cloud_dirty=1;prof[0].cloud_blocked=CLOUD_CONFLICT;resolve(2);fail_write=CLOUD_CONFLICT;sync_profile.retry_at=0;profile_sync_frame();finish();assert(prof[0].cloud_blocked==CLOUD_CONFLICT&&prof[0].cloud_dirty);
    /* Never replace edits made while a use-cloud fetch was in flight. */
    SDL_AtomicSet(&gate,1);SDL_AtomicSet(&entered,0);prof[0].cloud_resolving=1;prof[0].cloud_pull=1;sync_profile.retry_at=0;profile_sync_frame();
    Uint32 at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}prof[0].tank=2;SDL_AtomicSet(&gate,0);finish();assert(prof[0].tank==2&&prof[0].cloud_blocked==CLOUD_CONFLICT);
    fail_read=CLOUD_SIGNIN_REQUIRED;resolve(2);assert(prof[0].cloud_blocked==CLOUD_SIGNIN_REQUIRED&&!prof[0].cloud_resolving);
    pk.open=1;pk.dev=DEV_KEYS1;cloud_ui_open();strcpy(cu.email,"pilot@example.invalid");strcpy(cu.password,"fixture-only");SDL_AtomicSet(&entered,0);SDL_AtomicSet(&gate,1);cloud_ui_launch(1);
    at=SDL_GetTicks();while(!SDL_AtomicGet(&entered)){SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}
    at=SDL_GetTicks();cloud_ui_close();assert(!cu.open&&SDL_GetTicks()-at<100);cloud_ui_open();assert(!cu.open);SDL_AtomicSet(&gate,0);
    at=SDL_GetTicks();while(cu.thread){signin_frame();SDL_Delay(1);assert(SDL_GetTicks()-at<2000);}assert(nprof==1&&!nslot&&!cu.password[0]);
    SDL_setenv("OFP_TEST_PREF_PATH",TEST_PREF_DIR "/missing/",1);save();assert(signin_save_failed());
    SDL_setenv("OFP_TEST_PREF_PATH",TEST_PREF_DIR "/",1);save();assert(!signin_save_failed());
    memset(&pk,0,sizeof pk);prof[0].session[0]=0;nslot=2;slot[0].dev=DEV_PAD1;slot[1].dev=DEV_PAD1+1;slot[0].profile=slot[1].profile=0;
    signin_frame();assert(signin_count()==2&&signin_device(0)==DEV_PAD1&&signin_device(1)==DEV_PAD1+1);
    check_picker();
    signin_shutdown();SDL_Quit();puts("Profile conflicts: explicit choices, identity, fresh revisions, repeated races and in-flight edits passed");return 0;
}
