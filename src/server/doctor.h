/* SPDX-License-Identifier: MIT */
#ifndef OFP_SERVER_DOCTOR_H
#define OFP_SERVER_DOCTOR_H
#include "server/config.h"
/* Read-only: never binds a socket/runtime, creates state, or redeems a PIN. */
int server_doctor(const ServerSettings *settings,int config_read,int maps_ok,int maps);
#endif
