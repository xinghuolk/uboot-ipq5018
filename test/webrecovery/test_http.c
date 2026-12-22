// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "http.h"

#define HOST "Host: 127.0.0.1:18081\r\n"
#define SAME HOST "Origin: http://127.0.0.1:18081\r\n"
#define FIRST "X-Client-Id: 11111111111111111111111111111111\r\n"
#define SECOND "X-Client-Id: 22222222222222222222222222222222\r\n"
#define CANCEL "POST /cancel HTTP/1.1\r\n" SAME "Content-Length: 0\r\n"
#define BASE "POST /upload HTTP/1.1\r\n" SAME "Content-Type: application/octet-stream\r\n"
#define UP BASE FIRST
#define REQ UP "Content-Length: 4\r\n\r\ndata"
#define STATUS "GET /status HTTP/1.1\r\n" HOST FIRST "\r\n"
static unsigned char data[8];
static struct wr_http h, other;
static struct wr_session s;
static int work(struct wr_session *job)
{
	job->kind = WR_APPS;
	return 1;
}

static int feed(struct wr_http *c, const char *str, size_t n)
{
	return wr_http_receive(&s, c, (const unsigned char *)str, n, 1);
}

static int request(const char *str, unsigned int peer)
{
	wr_http_open(&s, &h, peer);
	return feed(&h, str, strlen(str));
}

int main(void)
{
	size_t i;
	char buf[5000];
	const char *bad[] = {
		UP "Content-Length: 0\r\n\r\n",
		UP "Content-Length: 1\r\ncontent-length: 1\r\n\r\nx",
		UP "Content-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\nx",
		UP "Content-Length: 4294967297\r\n\r\nx",
		UP "Content-Length: +1\r\n\r\nx",
		UP "Content-Length: 67108865\r\n\r\n",
		UP "Content-Length: 1\r\n\r\nxy",
		"POST /upload HTTP/1.1\r\n" HOST "Origin: http://elsewhere\r\n"
		"Content-Type: application/octet-stream\r\nContent-Length: 1\r\n\r\nx",
		"GET / HTTP/1.1\r\nHost: elsewhere\r\n\r\n",
		"GET /status HTTP/1.1\r\n" HOST "\r\nx",
		"PUT / HTTP/1.1\r\n" HOST "\r\n", NULL
	};

	s.buffer = data;
	s.work = work;
	strcpy(s.host, "192.168.113.1");
	assert(request("GET / HTTP/1.1\r\nHost: 192.168.113.1\r\n\r\n", 1) > 0);
	assert(request("GET / HTTP/1.1\r\nHost: 192.168.1.1\r\n\r\n", 1) < 0);
	assert(request("POST /upload HTTP/1.1\r\nHost: 192.168.113.1\r\n"
		       "Origin: http://192.168.1.1\r\n" FIRST
		       "Content-Type: application/octet-stream\r\n"
		       "Content-Length: 1\r\n\r\nx", 1) < 0);
	assert(s.phase == WR_IDLE);
	assert(request("POST /upload HTTP/1.1\r\nHost: 192.168.113.1\r\n"
		       "Origin: http://192.168.113.1\r\n" FIRST
		       "Content-Type: application/octet-stream\r\n"
		       "Content-Length: 1\r\n\r\nx", 1) > 0);
	assert(!wr_cancel(&s));
	strcpy(s.host, "127.0.0.1:18081");
	for (i = 0; i < strlen(REQ); i++) {
		wr_http_open(&s, &h, 1);
		assert(!feed(&h, REQ, i));
		assert(feed(&h, REQ + i, strlen(REQ) - i) > 0);
		assert(s.phase == WR_VALIDATE && !memcmp(data, "data", 4));
		assert(strstr(h.head, "202") && strstr(h.head, "Connection: close"));
		assert(!wr_cancel(&s));
	}
	for (i = 0; bad[i]; i++) {
		assert(request(bad[i], 1) < 0);
		assert(s.phase != WR_VALIDATE);
	}
	memset(buf, 'X', sizeof(buf));
	wr_http_open(&s, &h, 1);
	assert(feed(&h, buf, sizeof(buf)) < 0);
	wr_http_open(&s, &other, 1);
	assert(!feed(&other, REQ, strlen(REQ) - 1));
	assert(request(REQ, 1) < 0);
	assert(request(STATUS, 2) > 0);
	wr_http_close(&s, &other);
	assert(s.phase == WR_ERROR);
	/* First tab disconnected before its cancel reached the server. */
	assert(request(BASE SECOND "Content-Length: 4\r\n\r\ndata", 1) > 0);
	assert(request(CANCEL FIRST "\r\n", 1) < 0);
	assert(request(CANCEL "\r\n", 1) < 0 && s.phase == WR_VALIDATE);
	wr_poll(&s, 1);
	assert(request(STATUS, 1) > 0 && strstr(h.json, "\"preview_id\":0"));
	assert(request(CANCEL FIRST "\r\n", 1) < 0 && s.phase == WR_PREVIEW);
	assert(request(CANCEL SECOND "\r\n", 2) < 0);
	assert(request(CANCEL SECOND "\r\n", 1) > 0 && s.phase == WR_IDLE);
	assert(request(BASE "Content-Length: 4\r\n\r\ndata", 1) < 0);
	assert(request(REQ, 1) > 0);
	wr_poll(&s, 1);
	assert(request(STATUS, 2) > 0 && strstr(h.json, "\"preview_id\":0"));
	assert(request(STATUS, 1) > 0 && s.preview_id);
	sprintf(buf, "POST /commit HTTP/1.1\r\n" SAME FIRST
		"Content-Length: 0\r\nX-Preview-Id: %u\r\n\r\n", s.preview_id);
	assert(request(buf, 2) < 0);
	assert(request(buf, 1) > 0);
	wr_http_close(&s, &h);
	assert(request(buf, 1) < 0 && s.phase == WR_RECHECK);
	assert(request("GET / HTTP/1.1\r\n" HOST "\r\n", 2) > 0);
	assert(h.body_len > 1000);
	return 0;
}
