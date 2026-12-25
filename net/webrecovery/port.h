/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_PORT_H
#define WR_PORT_H
struct wr_session;
/* Returns 1 for a usable environment IP (missing mask defaults to /24), 0 for the recovery fallback. */
int wr_port_open(struct wr_session *s, const unsigned char *mac,
		 const char *ipaddr, const char *netmask,
		 void (*send)(const unsigned char *, int));
void wr_port_close(void);
int wr_rx(const unsigned char *frame, int len);
void wr_port_tick(unsigned long now_ms);
#endif
