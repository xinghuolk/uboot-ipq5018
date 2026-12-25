// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "http.h"
#include "port.h"
#include "uip/uip.h"

static unsigned char mac[] = {2,0,0,0,0,1};
static unsigned char arp[] = {
	255,255,255,255,255,255, 2,0,0,0,0,2, 8,6,
	0,1,8,0,6,4,0,1, 2,0,0,0,0,2, 10,23,5,7,
	0,0,0,0,0,0, 10,23,4,1
};
static unsigned char out[1514];
static int count, bytes;

static void capture(const unsigned char *p, int n)
{
	assert(n > 0 && n <= sizeof(out));
	memcpy(out, p, n);
	bytes = n;
	count++;
}

static unsigned int get(const unsigned char *p, int n)
{
	unsigned int v = 0;

	while (n--)
		v = (v << 8) | *p++;
	return v;
}

static void put(unsigned char *p, unsigned int v, int n)
{
	while (n--) {
		p[n] = v;
		v >>= 8;
	}
}

static unsigned int sum(const unsigned char *p, int n, unsigned int v)
{
	while (n >= 2) {
		v += get(p, 2);
		p += 2;
		n -= 2;
	}
	if (n)
		v += *p << 8;
	while (v >> 16)
		v = (v >> 16) + (v & 65535);
	return v;
}

static void tcp(int flags, unsigned int seq, unsigned int ack, const char *data)
{
	unsigned char f[1514] = {
		2,0,0,0,0,1, 2,0,0,0,0,2, 8,0,
		0x45,0,0,0,0,0,0,0,64,6,0,0,10,23,5,7,10,23,4,1,
		4,0,0,80,0,0,0,0,0,0,0,0,0x50,0,32,0
	};
	int n = strlen(data);

	if (n) {
		f[46] = 0x60;
		memset(f + 54, 1, 4); /* TCP NOP options */
		memcpy(f + 58, data, n);
		n += 4;
	}
	put(f + 16, 40 + n, 2);
	put(f + 24, ~sum(f + 14, 20, 0), 2);
	put(f + 38, seq, 4);
	put(f + 42, ack, 4);
	f[47] = flags;
	put(f + 50, ~sum(f + 26, 28 + n, 26 + n), 2);
	assert(wr_rx(f, 54 + n));
}

static int work(struct wr_session *s)
{
	return 0;
}

static void check_addresses(void)
{
	static const char *const invalid[][2] = {
		{ NULL, NULL }, { NULL, "255.255.0.0" }, { "192.168.30.0", NULL },
		{ "", "255.255.255.0" }, { "192.168.30.255", "" },
		{ "10.23.4", "255.255.255.0" }, { "10.23.4.1.", "255.255.0.0" },
		{ "10.23.-1.1", "255.255.0.0" }, { "10.23.4.1x", "255.255.0.0" },
		{ "10.23.4.256", "255.255.0.0" }, { "10.23.4.01", "255.255.0.0" },
		{ "10.23..1", "255.255.0.0" }, { "0.0.0.0", "255.255.255.0" },
		{ "127.0.0.1", "255.0.0.0" }, { "224.0.0.1", "255.0.0.0" },
		{ "255.255.255.255", "255.255.255.0" },
		{ "10.23.4.0", "255.255.254.0" }, { "10.23.5.255", "255.255.254.0" },
		{ "10.23.4.1", "0.0.0.0" }, { "10.23.4.1", "255.0.255.0" },
		{ "10.23.4.1", "255.255.255.254" }, { "10.23.4.1", "255.255.255.255" },
		{ "10.23.4.1", "255.255.255" }, { "10.23.4.1", "255.255.256.0" }
	};
	struct wr_session s = {0};
	size_t i;

	for (i = 0; i < 2; i++) {
		assert(wr_port_open(&s, mac, "192.168.30.1", i ? "" : NULL, capture));
		assert(!strcmp(s.host, "192.168.30.1"));
		assert(!strcmp(s.netmask, "255.255.255.0"));
		assert(get((unsigned char *)uip_hostaddr, 4) == 0xc0a81e01);
		assert(get((unsigned char *)uip_netmask, 4) == 0xffffff00);
	}
	assert(wr_port_open(&s, mac, "192.168.10.10", "255.255.255.0", capture));
	assert(!strcmp(s.host, "192.168.10.10"));
	assert(wr_port_open(&s, mac, "10.23.4.255", "255.255.254.0", capture));
	assert(!strcmp(s.host, "10.23.4.255"));
	for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		assert(!wr_port_open(&s, mac, invalid[i][0], invalid[i][1], capture));
		assert(!strcmp(s.host, "192.168.113.1"));
		assert(!strcmp(s.netmask, "255.255.255.0"));
		assert(get((unsigned char *)uip_hostaddr, 4) == 0xc0a87101);
		assert(get((unsigned char *)uip_netmask, 4) == 0xffffff00);
	}
	wr_port_close();
}

static void ping(void)
{
	unsigned char p[43] = {2,0,0,0,0,1, 2,0,0,0,0,2, 8,0,
		0x45,0,0,29,0,0,0,0,64,1,0,0,10,23,5,7,10,23,4,1,
		8,0,0,0,0,1,0,2,42};
	int before = count;

	put(p + 24, ~sum(p + 14, 20, 0), 2);
	wr_rx(p, sizeof(p));
	assert(count == before);
	put(p + 36, ~sum(p + 34, 9, 0), 2);
	wr_rx(p, sizeof(p) - 1);
	assert(count == before);
	wr_rx(p, sizeof(p));
	assert(count == before + 1 && bytes >= 43 && out[34] == 0);
	assert(sum(out + 34, 9, 0) == 65535 && out[42] == 42);
	count = before;
}

int main(void)
{
	struct wr_session s = {0};
	const char request[] = "GET / HTTP/1.1\r\nHost: 10.23.4.1\r\n\r\n";
	unsigned int ack, seq = 100;
	unsigned char upload[4];
	const char post[] = "POST /upload HTTP/1.1\r\nHost: 10.23.4.1\r\n"
		"Origin: http://10.23.4.1\r\n"
		"X-Client-Id: 11111111111111111111111111111111\r\n"
		"Content-Type: application/octet-stream\r\n"
		"Content-Length: 4\r\n\r\nda";
	int i, n;

	assert(!wr_rx(arp, sizeof(arp)));
	check_addresses();
	assert(wr_port_open(&s, mac, "10.23.4.1", "255.255.254.0", capture));
	assert(!strcmp(s.host, "10.23.4.1") && !strcmp(s.netmask, "255.255.254.0"));
	assert(get((unsigned char *)uip_netmask, 4) == 0xfffffe00);
	wr_port_tick(0);
	assert(!wr_rx(arp, -1) && !wr_rx(arp, 13) && !wr_rx(arp, 1515));
	wr_rx(arp, 41);
	assert(!count);
	assert(wr_rx(arp, sizeof(arp)));
	assert(count == 1 && bytes >= 42 && out[21] == 2);
	assert(!memcmp(out + 22, mac, 6));
	ping();
	tcp(2, seq++, 0, "");
	assert(count == 2 && out[47] == 18);
	ack = get(out + 38, 4) + 1;
	tcp(16, seq, ack, request);
	seq += strlen(request);
	assert(count == 3 && !memcmp(out + 54, "HTTP/1.1 200", 12));
	n = bytes;
	for (i = 1; i <= 10 && count == 3; i++)
		wr_port_tick(i * 500);
	assert(count == 4 && bytes == n && get(out + 38, 4) == ack);
	assert(!memcmp(out + 54, "HTTP/1.1 200", 12));
	for (i = 0; i < 100 && !(out[47] & 1); i++) {
		assert(bytes > 54 && get(out + 38, 4) == ack);
		ack += bytes - 54;
		tcp(16, seq, ack, "");
	}
	assert(i > 2 && i < 100 && (out[47] & 1));
	tcp(17, seq, ack + 1, "");
	/* Allow TIME_WAIT to expire, then reuse the exact same tuple. */
	for (i = 0; i < 140; i++)
		wr_port_tick(6000 + i * 500);
	s.buffer = upload;
	s.work = work;
	tcp(2, 200, 0, "");
	assert(out[47] == 18);
	ack = get(out + 38, 4) + 1;
	tcp(16, 201, ack, post);
	assert(s.phase == WR_UPLOAD && s.received == 2);
	tcp(16, 201, ack, post);
	assert(s.received == 2);
	tcp(16, 201 + strlen(post), ack, "ta");
	assert(!memcmp(upload, "data", 4) && s.phase == WR_VALIDATE);
	tcp(4, 203 + strlen(post), 0, "");
	tcp(2, 500, 0, "");
	ack = get(out + 38, 4) + 1;
	tcp(16, 501, ack, "");
	assert(s.conn);
	wr_port_tick(110000);
	assert(!s.conn && (out[47] & 4));
	wr_port_close();
	assert(!wr_rx(arp, sizeof(arp)));
	puts("port OK");
	return 0;
}
