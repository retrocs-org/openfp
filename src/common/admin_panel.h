/* SPDX-License-Identifier: MIT */
#ifndef OFP_ADMIN_PANEL_H
#define OFP_ADMIN_PANEL_H
#include "common/client.h"
enum { AP_UP=1,AP_DOWN,AP_LEFT,AP_RIGHT,AP_ACCEPT,AP_BACK };
typedef struct {int open,row,target_id,action,duration,reason,confirm,page;char target[NET_NAME],confirmed[NET_NAME],status[96];} AdminPanel;
void admin_panel_open(AdminPanel *p,const NetClient *client);
int admin_panel_input(AdminPanel *p,const NetClient *client,int nav,char command[NET_CHAT]); /* 1 command, 2 username keyboard */
void admin_panel_value(const AdminPanel *p,int row,char *out,size_t cap);
#endif
