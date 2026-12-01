/* SPDX-License-Identifier: MIT */
#ifndef OFP_MAP_PUBLISH_H
#define OFP_MAP_PUBLISH_H
#include <stdint.h>
int map_publish_start(const char *path,const uint8_t key[32],const char *listing,const char *author,int new_copy,char message[96]);
int map_publish_poll(const char *path,const uint8_t key[32],char message[96]);
void map_publish_cancel(void);
void map_publish_shutdown(void);
int map_publish_busy(void);
#endif
