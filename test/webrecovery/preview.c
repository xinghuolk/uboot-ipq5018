// SPDX-License-Identifier: GPL-2.0+
/* Local browser harness. Never link a hardware backend here. */
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "http.h"

extern int wr_preview_work(struct wr_session *s);
static unsigned char window[WR_LIMIT] __attribute__((aligned(64)));
static struct wr_session s = {
	.host = "127.0.0.1:18081",
	.buffer = window, .work = wr_preview_work,
	.device = "IPQ5018 · Local simulation (no device writes)"
};

static unsigned long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int serve(int fd, struct wr_http *h)
{
	unsigned char buf[16384];
	ssize_t n = read(fd, buf, sizeof(buf));

	if (n <= 0)
		return 0;
	if (!wr_http_receive(&s, h, buf, n, now_ms()))
		return 1;
	/* Responses are small. Close on a short send or disconnected peer. */
	if (send(fd, h->head, h->head_len, MSG_DONTWAIT) == (ssize_t)h->head_len)
		send(fd, h->body, h->body_len, MSG_DONTWAIT);
	return 0;
}

#define COUNT 8
int main(void)
{
	struct sockaddr_in addr = {
		.sin_family = AF_INET, .sin_port = htons(18081),
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK)
	};
	static struct wr_http connections[COUNT];
	static unsigned long last[COUNT];
	struct pollfd fds[COUNT];
	int i, fd, yes = 1;

	signal(SIGPIPE, SIG_IGN);
	for (i = 0; i < COUNT; i++) {
		fds[i].fd = -1;
		fds[i].events = POLLIN;
	}
	fd = socket(AF_INET, SOCK_STREAM, 0);
	fds[0].fd = fd;
	if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) ||
	    bind(fd, (struct sockaddr *)&addr, sizeof(addr)) || listen(fd, COUNT)) {
		perror("127.0.0.1:18081");
		return 1;
	}
	fprintf(stderr, "Recovery simulation http://127.0.0.1:18081/\n");
	for (;;) {
		int wait = s.phase == WR_VALIDATE || s.phase == WR_RECHECK ||
			   s.phase == WR_FLASH ? 0 : 100;
		if (poll(fds, COUNT, wait) < 0) {
			if (errno == EINTR)
				continue;
			perror("poll");
			return 1;
		}
		for (i = 1; i < COUNT; i++) {
			if (fds[i].fd < 0)
				continue;
			if (fds[i].revents) {
				last[i] = now_ms();
				if (serve(fds[i].fd, &connections[i]))
					continue;
			} else if (now_ms() - last[i] < 31000) {
				continue;
			}
			wr_http_close(&s, &connections[i]);
			close(fds[i].fd);
			fds[i].fd = -1;
		}
		if (fds[0].revents & POLLIN) {
			socklen_t len = sizeof(addr);
			int client = accept(fd, (struct sockaddr *)&addr, &len);

			for (i = 1; i < COUNT && fds[i].fd >= 0; i++)
				;
			if (i == COUNT) {
				close(client);
			} else if (client >= 0) {
				fds[i].fd = client;
				wr_http_open(&s, &connections[i], addr.sin_addr.s_addr);
				last[i] = now_ms();
			}
		}
		wr_poll(&s, now_ms());
	}
}
