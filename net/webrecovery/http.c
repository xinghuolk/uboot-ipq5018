// SPDX-License-Identifier: GPL-2.0+
#ifdef USE_HOSTCC
#include <stdio.h>
#include <string.h>
#include <strings.h>
#else
#include <common.h>
#endif
#include <wr_debug.h>
#include "http.h"

static const unsigned char page[] = {
#include "index.inc"
};

void wr_http_open(struct wr_session *s, struct wr_http *h, unsigned int peer)
{
	memset(h, 0, sizeof(*h));
	h->peer = peer;
	s->conn = h;
	s->peer = peer;
}

static int owns_upload(struct wr_session *s, struct wr_http *h)
{
	return s->phase == WR_UPLOAD && h->upload_id == s->upload_id &&
	       h->peer == s->owner;
}

void wr_http_close(struct wr_session *s, struct wr_http *h)
{
	if (owns_upload(s, h))
		wr_abort(s, "Upload interrupted. Upload the file again.");
	if (s->conn == h)
		s->conn = NULL;
}

static int reply(struct wr_http *h, int code, const char *json)
{
	const char *status = code == 200 ? "200 OK" :
			     code == 202 ? "202 Accepted" :
			     code == 409 ? "409 Conflict" : "400 Bad Request";

	if (wr_http_trace())
		WR_LOG(1, "HTTP", "%s response=%d", json ? "API" : "GET /", code);
	h->body = json ? (const unsigned char *)json : page;
	h->body_len = json ? strlen(json) : sizeof(page);
	h->head_len = snprintf(h->head, sizeof(h->head),
		"HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\n"
		"Content-Length: %u\r\nCache-Control: no-store\r\n"
		"X-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\n"
		"Connection: close\r\n\r\n", status, json ? "application/json" :
		"text/html", (unsigned int)h->body_len);
	return code >= 400 ? -1 : 1;
}

static int bad(struct wr_http *h)
{
	return reply(h, 400, "{\"error\":\"Invalid request format, origin or length.\"}");
}

/* Encode display strings into no longer needed header storage. */
static char *quoted(char **buf, const char *text)
{
	char *start = *buf;

	while (*text) {
		if (*text == '"' || *text == '\\')
			*(*buf)++ = '\\';
		if (*text == '\n') {
			*(*buf)++ = '\\';
			*(*buf)++ = 'n';
		} else {
			*(*buf)++ = (unsigned char)*text < 32 ? ' ' : *text;
		}
		text++;
	}
	*(*buf)++ = 0;
	return start;
}

static int status(struct wr_session *s, struct wr_http *h, int code, int matched)
{
	static const char *const names[] = {
		"idle", "upload", "validate", "preview", "recheck", "flash",
		"success", "error", "failed"
	};
	char *p = h->request;
	char *device = quoted(&p, s->device);
	char *slots = quoted(&p, s->slots);
	char *targets = quoted(&p, s->targets);
	char *part = quoted(&p, s->partition);
	char *op = quoted(&p, s->operation);
	char *error = quoted(&p, s->error);
	int mine = matched && s->upload_id && s->owner == h->peer;
	int n;

	n = snprintf(h->json, sizeof(h->json),
		"{\"phase\":\"%s\",\"kind\":\"%s\",\"owner\":%d,\"readonly\":%d,"
		"\"upload_id\":%u,\"preview_id\":%u,\"arm_id\":%u,"
		"\"received\":%u,\"expected\":%u,\"done\":%u,\"total\":%u,"
		"\"device\":\"%s\",\"slots\":\"%s\",\"targets\":\"%s\","
		"\"partition\":\"%s\",\"operation\":\"%s\",\"error\":\"%s\"}",
		names[s->phase], s->phase < WR_PREVIEW || s->phase == WR_ERROR ?
		"" : s->kind == WR_APPS ? "Apps" : "Single", mine, s->readonly,
		mine ? s->upload_id : 0, mine ? s->preview_id : 0,
		mine ? s->arm_id : 0, s->received, s->expected, s->done,
		s->total, device, slots, targets, part, op, error);
	if (n < 0 || (size_t)n >= sizeof(h->json))
		return bad(h);
	return reply(h, code, h->json);
}

static int decimal(const char *value, unsigned int *out)
{
	unsigned int n = 0, digit;

	if (!*value)
		return -1;
	while (*value) {
		digit = *value++ - '0';
		if (digit > 9 || n > (~0U - digit) / 10)
			return -1;
		n = n * 10 + digit;
	}
	*out = n;
	return 0;
}

enum field { HOST, ORIGIN, LENGTH, TYPE, PREVIEW, ARM, CLIENT, FIELDS };

static int headers(char *p, char **values)
{
	static const char *const fields[] = {
		"Host", "Origin", "Content-Length", "Content-Type",
		"X-Preview-Id", "X-Arm-Id", "X-Client-Id"
	};
	char *end, *value;
	int i;

	while (strcmp(p, "\r\n")) {
		end = strstr(p, "\r\n");
		if (!end)
			return -1;
		*end = 0;
		value = strchr(p, ':');
		if (!value || value == p)
			return -1;
		*value++ = 0;
		for (i = 0; p[i]; i++)
			if (p[i] <= ' ' || (unsigned char)p[i] >= 127)
				return -1;
		if (!strcasecmp(p, "Transfer-Encoding") ||
		    !strcasecmp(p, "Expect"))
			return -1;
		while (*value == ' ' || *value == '\t')
			value++;
		for (i = 0; i < FIELDS; i++) {
			if (strcasecmp(p, fields[i]))
				continue;
			if (values[i])
				return -1;
			values[i] = value;
		}
		p = end + 2;
	}
	return 0;
}

static int dispatch(struct wr_session *s, struct wr_http *h, size_t body)
{
	char *v[FIELDS] = { NULL };
	char *line = h->request;
	char *end = strstr(line, "\r\n");
	unsigned int size = 0, preview = 0, arm = 0;
	int rc, matched, i;

	if (!end)
		return bad(h);
	*end = 0;
	if (headers(end + 2, v) || !v[HOST] || !s->host[0] ||
	    strcmp(v[HOST], s->host) ||
	    (v[LENGTH] && decimal(v[LENGTH], &size)) || body > size ||
	    (v[PREVIEW] && (decimal(v[PREVIEW], &preview) || !preview)) ||
	    (v[ARM] && (decimal(v[ARM], &arm) || !arm)))
		return bad(h);

	if (!size && !strcmp(line, "GET / HTTP/1.1"))
		return reply(h, 200, NULL);
	/* Match before status() reuses the request buffer for JSON. */
	if (v[CLIENT]) {
		if (strlen(v[CLIENT]) != sizeof(s->client_id) - 1)
			return bad(h);
		for (i = 0; v[CLIENT][i]; i++)
			if (!strchr("0123456789abcdef", v[CLIENT][i]))
				return bad(h);
	}
	matched = v[CLIENT] && !strcmp(v[CLIENT], s->client_id);
	if (!size && !strcmp(line, "GET /status HTTP/1.1"))
		return status(s, h, 200, matched);
	if (!v[CLIENT] || !v[ORIGIN] || !v[LENGTH] ||
	    strncmp(v[ORIGIN], "http://", 7) || strcmp(v[ORIGIN] + 7, s->host))
		return bad(h);

	if (!strcmp(line, "POST /upload HTTP/1.1")) {
		if (!size || size > WR_LIMIT || !v[TYPE] ||
		    strcasecmp(v[TYPE], "application/octet-stream"))
			return bad(h);
		if (!wr_begin(s, size)) {
			strcpy(s->client_id, v[CLIENT]);
			WR_LOG(1, "UPLOAD", "POST /upload bytes=%u", size);
			h->upload_id = s->upload_id;
			return 0;
		}
		rc = -1;
	} else if (!matched) {
		rc = -1;
	} else if (size) {
		return bad(h);
	} else if (!strcmp(line, "POST /cancel HTTP/1.1")) {
		rc = wr_cancel(s);
	} else if (!strcmp(line, "POST /arm HTTP/1.1") && !arm) {
		rc = wr_arm(s, preview);
	} else if (!strcmp(line, "POST /commit HTTP/1.1")) {
		rc = wr_commit(s, preview, arm);
	} else {
		return bad(h);
	}
	if (rc)
		return reply(h, 409, "{\"error\":\"Device busy, writes disabled or confirmation expired.\"}");
	return status(s, h, s->phase == WR_RECHECK ? 202 : 200, matched);
}

int wr_http_feed(struct wr_session *s, const unsigned char *bytes, size_t len)
{
	struct wr_http *h = s->conn;
	unsigned char c;
	int rc;

	if (!h || h->head_len)
		return -1;
	while (!h->upload_id && len) {
		c = *bytes++;
		len--;
		if ((c < 32 && c != '\r' && c != '\n' && c != '\t') ||
		    (c == '\n' && (!h->used || h->request[h->used - 1] != '\r')) ||
		    (h->used && h->request[h->used - 1] == '\r' && c != '\n'))
			return bad(h);
		h->request[h->used++] = c;
		if (h->used >= 4 && !memcmp(h->request + h->used - 4,
					     "\r\n\r\n", 4)) {
			rc = dispatch(s, h, len);
			if (rc)
				return rc;
		} else if (h->used == WR_HEADER) {
			return bad(h);
		}
	}
	if (!h->upload_id || !len)
		return 0;
	if (!owns_upload(s, h))
		return bad(h);
	if (len > s->expected - s->received) {
		wr_abort(s, "Received more data than declared.");
		return bad(h);
	}
	memcpy(s->buffer + s->received, bytes, len);
	if ((s->received + len) * 4 / s->expected != s->received * 4 / s->expected)
		WR_LOG(1, "UPLOAD", "%u%% (%u/%u)", (unsigned int)(s->received + len)
		       * 4 / s->expected * 25, (unsigned int)(s->received + len), s->expected);
	s->received += len;
	s->stamp = s->now;
	if (s->received < s->expected)
		return 0;
	s->phase = WR_VALIDATE;
	return status(s, h, 202, 1);
}

int wr_http_receive(struct wr_session *s, struct wr_http *h,
		    const unsigned char *bytes, size_t len, unsigned long now)
{
	wr_expire(s, now);
	s->conn = h;
	s->peer = h->peer;
	return wr_http_feed(s, bytes, len);
}
