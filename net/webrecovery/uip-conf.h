/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_UIP_CONF_H
#define WR_UIP_CONF_H

#include "http.h"

typedef unsigned char u8_t;
typedef unsigned short u16_t;
typedef unsigned short uip_stats_t;

typedef struct {
	struct wr_http http;
	unsigned long activity;
	size_t offset, sent;
	int open;
} uip_tcp_appstate_t;

#define UIP_CONF_BUFFER_SIZE 1514
#define UIP_CONF_MAX_CONNECTIONS 4
#define UIP_CONF_MAX_LISTENPORTS 1
#define UIP_CONF_UDP 0
#define UIP_CONF_BYTE_ORDER UIP_LITTLE_ENDIAN
#define UIP_APPCALL wr_appcall
void wr_appcall(void);

#endif
