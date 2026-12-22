/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_HTTP_H
#define WR_HTTP_H
#include <ipq_webrecovery.h>

#define WR_LIMIT (64U * 1024 * 1024)
#define WR_HEADER 4096
enum wr_phase {
	WR_IDLE, WR_UPLOAD, WR_VALIDATE, WR_PREVIEW, WR_RECHECK, WR_FLASH,
	WR_SUCCESS, WR_ERROR, WR_FAILED
};

/* Allocate one per TCP connection. Keep until response ACK or disconnect. */
struct wr_http {
	unsigned int peer, upload_id;
	char request[WR_HEADER + 1], head[256], json[2560];
	size_t used, head_len, body_len;
	const unsigned char *body;
};

struct wr_session {
	/* Caller supplies a zeroed session, DDR window, device summary and
	 * work hook. Return 0 to continue, 1 to advance, negative on error.
	 * Backend updates display fields with trusted, NUL-terminated text.
	 */
	unsigned char *buffer;
	void *ctx;
	int (*work)(struct wr_session *);
	char host[16], netmask[16];
	char device[128], targets[512], slots[64], partition[32];
	char operation[64], error[160];
	unsigned int done, total;
	enum wr_kind kind;
	enum wr_phase phase;
	unsigned int owner, peer, upload_id, preview_id, arm_id, serial;
	char client_id[33];
	unsigned int expected, received;
	unsigned long stamp, now;
	int busy, readonly;
	struct wr_http *conn;
};

void wr_poll(struct wr_session *s, unsigned long now);
void wr_expire(struct wr_session *s, unsigned long now);
int wr_arm(struct wr_session *s, unsigned int preview);
int wr_commit(struct wr_session *s, unsigned int preview, unsigned int arm);
int wr_cancel(struct wr_session *s);
void wr_enter(struct wr_session *s, unsigned long ticks);
int wr_begin(struct wr_session *s, unsigned int size);
void wr_abort(struct wr_session *s, const char *reason);

void wr_http_open(struct wr_session *s, struct wr_http *h, unsigned int peer);
void wr_http_close(struct wr_session *s, struct wr_http *h);
/* Zero needs more bytes. Otherwise send head then body and close. */
int wr_http_receive(struct wr_session *s, struct wr_http *h,
		    const unsigned char *bytes, size_t len, unsigned long now);
int wr_http_feed(struct wr_session *s, const unsigned char *bytes, size_t len);
#endif
