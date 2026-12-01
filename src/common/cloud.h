/* SPDX-License-Identifier: MIT */
#ifndef OFP_CLOUD_H
#define OFP_CLOUD_H
#include <stddef.h>
typedef int (*CloudCancel)(void *ctx);
#include <stdint.h>
#define CLOUD_API "https://openfp.retrocs.org/account/api/"
#if defined(__amigaos__)
#define CLOUD_CLIENT_TYPE "amigaos"
#elif defined(OFP_TVOS)
#define CLOUD_CLIENT_TYPE "tvos"
#elif defined(_WIN32)
#define CLOUD_CLIENT_TYPE "windows"
#elif defined(__APPLE__)
#define CLOUD_CLIENT_TYPE "macos"
#else
#define CLOUD_CLIENT_TYPE "linux"
#endif
#define CLOUD_PIN_URL "https://openfp.retrocs.org/account/pin"
typedef struct { int tank, avatar, steer; } CloudPreferences;
enum { CLOUD_ERROR=-1, CLOUD_SIGNIN_REQUIRED=-2, CLOUD_CONFLICT=-3 };
typedef struct { int has_friends,nfriends;char friends[24][16];char name[16], session[65], revision[65]; uint8_t key[32]; int has_preferences, has_steering; CloudPreferences preferences; } CloudAccount;
typedef struct { char secret[65], pin[9]; } CloudDevice;
/* Passwords are used for this HTTPS call only. 0 success, -1 error. */
int cloud_login(CloudAccount *account, const char *username, const char *email, const char *password, int create, char error[96]);
int cloud_device_start(CloudDevice *device, char error[96]);
/* 1 approved, 0 pending, -1 error. */
int cloud_device_poll(const CloudDevice *device, CloudAccount *account, char error[96]);
int cloud_resolve_preferences(const uint8_t key[32], const CloudAccount *latest, int keep_local, CloudPreferences *preferences, char revision[65], char error[96]);
int cloud_profile_load(const char *session, CloudAccount *account, char error[96]);
int cloud_profile_save(const char *session, const CloudPreferences *preferences, const char *expected, char revision[65], char error[96]);
void cloud_password_mask(const char *password, char *out, size_t cap);
void cloud_register(const uint8_t key[32], const char *session);
void cloud_forget(const uint8_t key[32]);
/* Called only for servers requiring cloud authentication. No passwords reach UDP. */
int cloud_join_ticket(const uint8_t key[32], const char *server, const uint8_t server_id[16], uint64_t nonce, const uint8_t key_id[16], char ticket[65], char error[96]);
void cloud_hex(const void *data, size_t n, char *out);
int cloud_unhex(const char *hex, void *out, size_t n);
/* Strict line response reader shared with the server verifier. */
int cloud_field(const char *text, const char *name, char *out, size_t cap);
int cloud_profile_load_cancel(const char *session,CloudAccount *account,char error[96],CloudCancel cancel,void *ctx);
int cloud_profile_save_cancel(const char *session,const CloudPreferences *p,const char *expected,char revision[65],char error[96],CloudCancel cancel,void *ctx);
int cloud_login_cancel(CloudAccount *a,const char *name,const char *email,const char *password,int create,char error[96],CloudCancel cancel,void *ctx);
int cloud_device_start_cancel(CloudDevice *d,char error[96],CloudCancel cancel,void *ctx);
int cloud_device_poll_cancel(const CloudDevice *d,CloudAccount *a,char error[96],CloudCancel cancel,void *ctx);
typedef struct {char id[33],sender[16],host[64],name[48],server[33],kind[8];int port,password;uint64_t expires;} CloudInvite;
typedef struct {int nfriends,nrequests,ninvites,nblocked;char blocked[32][16],notice[96];char friends[24][16],requests[24][16];int incoming[24];CloudInvite invites[12];} CloudSocial;
int cloud_social_parse(const char *reply,CloudSocial *social,char error[96]);
int cloud_social_request(const uint8_t key[32],const char *action,const char *username,const char *server,const char *kind,const char *invite,CloudSocial *social,char error[96],CloudCancel cancel,void *ctx);
int cloud_copy_session(const uint8_t key[32],char session[65]); /* menu thread snapshot for background work */
int cloud_has_account(const uint8_t key[32]);
int cloud_cached_friends(const uint8_t key[32],char friends[24][16]);
void cloud_cache_friends(const uint8_t key[32],const char friends[24][16],int count);
#endif
