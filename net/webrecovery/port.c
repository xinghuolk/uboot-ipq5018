// SPDX-License-Identifier: GPL-2.0+
#ifdef USE_HOSTCC
#include <string.h>
#else
#include <linux/string.h>
#endif
#include "port.h"
#include "uip/uip_arp.h"

static struct wr_session *session;
static void (*transmit)(const unsigned char *, int);
static unsigned long now, last_tcp, last_arp;

static void release_client(uip_tcp_appstate_t *c)
{
	if (c->open) {
		wr_http_close(session, &c->http);
		c->open = 0;
	}
}

void wr_appcall(void)
{
	uip_tcp_appstate_t *c = &uip_conn->appstate;
	struct wr_http *h = &c->http;
	unsigned int peer;
	const unsigned char *p;
	size_t left;

	if (uip_closed() || uip_aborted() || uip_timedout()) {
		release_client(c);
		return;
	}
	if (uip_connected()) {
		memcpy(&peer, uip_conn->ripaddr, sizeof(peer));
		wr_http_open(session, h, peer);
		c->open = 1;
		c->offset = c->sent = 0;
		c->activity = now;
	}
	if (uip_acked()) {
		c->offset += c->sent;
		c->sent = 0;
		c->activity = now;
	}
	if (uip_newdata() && !h->head_len) {
		c->activity = now;
		wr_http_receive(session, h, uip_appdata, uip_datalen(), now);
	}
	if (uip_poll() && now - c->activity >= 30000) {
		release_client(c);
		uip_abort();
		return;
	}
	if (!h->head_len)
		return;
	if (c->offset == h->head_len + h->body_len) {
		release_client(c);
		uip_close();
		return;
	}
	if (c->offset < h->head_len) {
		p = (const unsigned char *)h->head + c->offset;
		left = h->head_len - c->offset;
	} else {
		p = h->body + (c->offset - h->head_len);
		left = h->head_len + h->body_len - c->offset;
	}
	/* Keep the exact segment until ACK, including across window changes. */
	if (!c->sent)
		c->sent = left < uip_mss() ? left : uip_mss();
	uip_send(p, c->sent);
}

void wr_port_close(void)
{
	int i;

	if (!session)
		return;
	for (i = 0; i < UIP_CONNS; i++)
		release_client(&uip_conns[i].appstate);
	session = NULL;
	transmit = NULL;
}

void wr_port_open(struct wr_session *s, const unsigned char *mac,
		  void (*send)(const unsigned char *, int))
{
	wr_port_close();
	uip_init();
	uip_arp_init();
	memcpy(uip_ethaddr.addr, mac, 6);
	uip_ipaddr(uip_hostaddr, 192, 168, 1, 1);
	uip_ipaddr(uip_netmask, 255, 255, 255, 0);
	uip_listen(HTONS(80));
	now = last_tcp = last_arp = 0;
	transmit = send;
	session = s;
}

static unsigned int be16(const unsigned char *p)
{
	return (p[0] << 8) | p[1];
}

/* uIP 1.0 assumes consistent lengths, including the TCP option list. */
static int valid_tcp(const unsigned char *ip, int n)
{
	int len, end, i;

	if (n < 40 || ip[0] != 0x45 || ip[9] != 6 ||
	    (be16(ip + 6) & 0xbfff) || (ip[33] & 0x20))
		return 0;
	len = be16(ip + 2);
	end = 20 + 4 * (ip[32] >> 4);
	if (len > n || end < 40 || end > len || be16(ip + 22) != 80)
		return 0;
	for (i = 40; i < end; ) {
		if (!ip[i])
			break;
		if (ip[i] == 1) {
			i++;
			continue;
		}
		if (i + 2 > end || ip[i + 1] < 2 || ip[i + 1] > end - i)
			return 0;
		if (ip[i] == 2 && (ip[i + 1] != 4 || !be16(ip + i + 2)))
			return 0;
		i += ip[i + 1];
	}
	return 1;
}

static void send_ip(void)
{
	if (uip_len) {
		uip_arp_out();
		transmit(uip_buf, uip_len);
	}
}

int wr_rx(const unsigned char *frame, int len)
{
	unsigned int type;

	if (!session || !frame || len < UIP_LLH_LEN || len > UIP_BUFSIZE)
		return 0;
	type = be16(frame + 12);
	if (type == UIP_ETHTYPE_ARP && len >= 42 &&
	    be16(frame + 14) == 1 && be16(frame + 16) == UIP_ETHTYPE_IP &&
	    frame[18] == 6 && frame[19] == 4) {
		memcpy(uip_buf, frame, len);
		uip_len = len;
		uip_arp_arpin();
		if (uip_len)
			transmit(uip_buf, uip_len);
	} else if (type == UIP_ETHTYPE_IP && valid_tcp(frame + 14, len - 14)) {
		memcpy(uip_buf, frame, len);
		uip_len = len;
		uip_arp_ipin();
		uip_input();
		send_ip();
	}
	/* Recovery owns even unsupported protocols while active. */
	return 1;
}

void wr_port_tick(unsigned long now_ms)
{
	int i;

	if (!session)
		return;
	now = now_ms;
	if (now - last_arp >= 10000) {
		last_arp = now;
		uip_arp_timer();
	}
	if (now - last_tcp >= 500) {
		last_tcp = now;
		for (i = 0; i < UIP_CONNS; i++) {
			uip_periodic(i);
			send_ip();
		}
	}
}
