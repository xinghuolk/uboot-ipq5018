// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "http.h"
#include "port.h"

static unsigned char mac[] = {2,0,0,0,0,1};
static unsigned char arp[] = {
	255,255,255,255,255,255, 2,0,0,0,0,2, 8,6,
	0,1,8,0,6,4,0,1, 2,0,0,0,0,2, 192,168,1,2,
	0,0,0,0,0,0, 192,168,1,1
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
		0x45,0,0,0,0,0,0,0,64,6,0,0,192,168,1,2,192,168,1,1,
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

int main(void)
{
	struct wr_session s = {0};
	const char request[] = "GET / HTTP/1.1\r\nHost: 127.0.0.1:18081\r\n\r\n";
	unsigned int ack, seq = 100;
	unsigned char upload[4];
	const char post[] = "POST /upload HTTP/1.1\r\nHost: 127.0.0.1:18081\r\n"
		"Origin: http://127.0.0.1:18081\r\n"
		"X-Client-Id: 11111111111111111111111111111111\r\n"
		"Content-Type: application/octet-stream\r\n"
		"Content-Length: 4\r\n\r\nda";
	int i, n;

	assert(!wr_rx(arp, sizeof(arp)));
	wr_port_open(&s, mac, capture);
	wr_port_tick(0);
	assert(!wr_rx(arp, -1) && !wr_rx(arp, 13) && !wr_rx(arp, 1515));
	wr_rx(arp, 41);
	assert(!count);
	assert(wr_rx(arp, sizeof(arp)));
	assert(count == 1 && bytes >= 42 && out[21] == 2);
	assert(!memcmp(out + 22, mac, 6));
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
