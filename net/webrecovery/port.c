// SPDX-License-Identifier: GPL-2.0+
#ifdef USE_HOSTCC
#include <string.h>
#else
#include <common.h>
#endif
#include "port.h"
#include <wr_debug.h>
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

/* Require canonical decimal octets so the browser and uIP agree. */
static int parse_ipv4(const char *text, unsigned char octets[4])
{
	int i;

	if (!text)
		return 0;
	for (i = 0; i < 4; i++) {
		unsigned int value = 0;
		const char *start = text;

		while (*text >= '0' && *text <= '9') {
			value = value * 10 + (*text++ - '0');
			if (value > 255 || text - start > 3)
				return 0;
		}
		if (text == start || (*start == '0' && text - start > 1))
			return 0;
		octets[i] = value;
		if (i < 3 && *text++ != '.')
			return 0;
	}
	return !*text;
}

static int usable_pair(const unsigned char ip[4], const unsigned char mask[4])
{
	unsigned int host = 0, wildcard = 0;
	int i;

	if (!ip[0] || ip[0] == 127 || ip[0] >= 224)
		return 0;
	for (i = 0; i < 4; i++) {
		unsigned int bits = mask[i] ^ 0xff;

		wildcard = (wildcard << 8) | bits;
		host = (host << 8) | (ip[i] & bits);
	}
	/* A contiguous /1 through /30 with room for a directly attached PC. */
	return wildcard != ~0U && !(wildcard & (wildcard + 1)) &&
	       host && host != wildcard;
}

int wr_port_open(struct wr_session *s, const unsigned char *mac,
		 const char *ipaddr, const char *netmask,
		 void (*send)(const unsigned char *, int))
{
	unsigned char ip[4], mask[4];
	int from_env;

	if (!netmask || !*netmask)
		netmask = "255.255.255.0";
	from_env = parse_ipv4(ipaddr, ip) && parse_ipv4(netmask, mask) &&
		   usable_pair(ip, mask);

	if (!from_env) {
		ipaddr = "192.168.113.1";
		netmask = "255.255.255.0";
		parse_ipv4(ipaddr, ip);
		parse_ipv4(netmask, mask);
	}

	wr_port_close();
	strcpy(s->host, ipaddr);
	strcpy(s->netmask, netmask);
	uip_init();
	uip_arp_init();
	memcpy(uip_ethaddr.addr, mac, 6);
	memcpy(uip_hostaddr, ip, sizeof(ip));
	memcpy(uip_netmask, mask, sizeof(mask));
	uip_listen(HTONS(80));
	now = last_tcp = last_arp = 0;
	transmit = send;
	session = s;
	return from_env;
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

/* uIP checks the IP header but expects a complete, valid echo request. */
static int valid_echo(const unsigned char *ip, int n)
{
	unsigned int sum = 0;
	int i, len;

	if (n < 28 || ip[0] != 0x45 || ip[9] != 1 || ip[20] != 8 || ip[21] ||
	    (be16(ip + 6) & 0xbfff) || memcmp(ip + 16, uip_hostaddr, 4))
		return 0;
	len = be16(ip + 2);
	if (len < 28 || len > n)
		return 0;
	for (i = 20; i + 1 < len; i += 2)
		sum += be16(ip + i);
	if (i < len)
		sum += ip[i] << 8;
	while (sum >> 16)
		sum = (sum & 65535) + (sum >> 16);
	return sum == 65535;
}

int wr_rx(const unsigned char *frame, int len)
{
	unsigned int type;

	if (!session || !frame || len < UIP_LLH_LEN || len > UIP_BUFSIZE)
		return 0;
	wr_frame(frame, len, 0);
	type = be16(frame + 12);
	if (type == UIP_ETHTYPE_ARP && len >= 42 &&
	    be16(frame + 14) == 1 && be16(frame + 16) == UIP_ETHTYPE_IP &&
	    frame[18] == 6 && frame[19] == 4) {
		memcpy(uip_buf, frame, len);
		uip_len = len;
		uip_arp_arpin();
		if (uip_len)
			transmit(uip_buf, uip_len);
	} else if (type == UIP_ETHTYPE_IP &&
		   (valid_tcp(frame + 14, len - 14) || valid_echo(frame + 14, len - 14))) {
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
