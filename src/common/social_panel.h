/* SPDX-License-Identifier: MIT */
#ifndef OFP_SOCIAL_PANEL_H
#define OFP_SOCIAL_PANEL_H
#include "common/cloud.h"
#include "common/admin_panel.h"
typedef struct {uint8_t key[32];char action[24],username[16],server[96],kind[8],invite[33];} SocialRequest;
typedef struct {int open,row,tab,sel,action,loading,confirm;uint32_t status_until;char owner[16];char username[16],server[96],server_label[64],status[96];uint8_t key[32];CloudSocial data;} SocialPanel;
void social_panel_open(SocialPanel *p,const uint8_t key[32],const char *server);
void social_panel_received(SocialPanel *p,const CloudSocial *data);
void social_panel_value(const SocialPanel *p,int row,char *out,size_t cap);
int social_panel_input(SocialPanel *p,int nav,SocialRequest *request,CloudInvite *join); /* 1 request, 2 username keyboard, 3 join */
typedef struct {int valid,nrequests,ninvites,nfriends,noutgoing;char requests[24][16],outgoing[24][16],friends[24][16],invites[12][33];uint64_t expiry[12];uint32_t toast_until;char toast[96];} SocialInbox;
void social_inbox_update(SocialInbox *inbox,const CloudSocial *data,uint32_t now);
int social_inbox_pending(const SocialInbox *inbox);
#endif
