// SPDX-License-Identifier: GPL-2.0+
#ifdef USE_HOSTCC
#include <string.h>
#else
#include <common.h>
#endif
#include "http.h"

/* Static session starts zeroed. Keep IDs advancing within this boot,
 * including repeated entries at the same tick, until counter wrap.
 */
void wr_enter(struct wr_session *s, unsigned long ticks)
{
	unsigned int serial = s->serial;
	unsigned int seed = ticks;

	memset(s, 0, sizeof(*s));
	s->serial = seed > serial ? seed : serial;
}

static unsigned int next_id(struct wr_session *s)
{
	if (!++s->serial)
		s->serial++;
	return s->serial;
}

static void clear_upload(struct wr_session *s)
{
	s->owner = s->upload_id = s->preview_id = s->arm_id = 0;
	s->received = s->expected = s->done = s->total = 0;
	s->operation[0] = s->partition[0] = s->error[0] = 0;
	s->targets[0] = s->slots[0] = 0;
	s->phase = WR_IDLE;
}

int wr_begin(struct wr_session *s, unsigned int size)
{
	if ((s->phase != WR_IDLE && s->phase != WR_ERROR) || s->busy ||
	    !s->buffer || !s->work || !size || size > WR_LIMIT)
		return -1;
	clear_upload(s);
	s->phase = WR_UPLOAD;
	s->owner = s->peer;
	s->upload_id = next_id(s);
	s->expected = size;
	s->stamp = s->now;
	return 0;
}

void wr_abort(struct wr_session *s, const char *reason)
{
	clear_upload(s);
	s->phase = WR_ERROR;
	strncpy(s->error, reason, sizeof(s->error) - 1);
	s->error[sizeof(s->error) - 1] = 0;
}

int wr_cancel(struct wr_session *s)
{
	if (s->owner != s->peer || (s->phase != WR_UPLOAD &&
	    s->phase != WR_VALIDATE && s->phase != WR_PREVIEW))
		return -1;
	clear_upload(s);
	return 0;
}

void wr_expire(struct wr_session *s, unsigned long now)
{
	s->now = now;
	if (s->phase == WR_UPLOAD && now - s->stamp >= 30000)
		wr_abort(s, "Upload stalled for 30 seconds. Upload the file again.");
	if (s->phase == WR_PREVIEW && now - s->stamp >= 300000)
		wr_abort(s, "Preview expired. Upload the file again.");
}

static int matches(struct wr_session *s, unsigned int id)
{
	return !s->readonly && s->phase == WR_PREVIEW && id &&
	       s->preview_id == id && s->peer == s->owner;
}

int wr_arm(struct wr_session *s, unsigned int preview)
{
	if (!matches(s, preview) || s->kind != WR_SINGLE || s->arm_id)
		return -1;
	s->arm_id = next_id(s);
	return 0;
}

int wr_commit(struct wr_session *s, unsigned int preview, unsigned int arm)
{
	if (!matches(s, preview) || s->arm_id != arm ||
	    (s->kind == WR_SINGLE && !arm))
		return -1;
	s->preview_id = s->arm_id = 0;
	s->phase = WR_RECHECK;
	return 0;
}

void wr_poll(struct wr_session *s, unsigned long now)
{
	enum wr_phase phase = s->phase;
	int rc;

	wr_expire(s, now);
	if (s->busy || (phase != WR_VALIDATE && phase != WR_RECHECK &&
			phase != WR_FLASH))
		return;

	s->busy = 1;
	rc = s->work(s);
	s->busy = 0;
	/* A network poll during validation may have cancelled the job. */
	if (s->phase != phase) {
		clear_upload(s);
		return;
	}
	if (!rc)
		return;
	if (rc < 0 || (phase == WR_VALIDATE && s->kind != WR_SINGLE &&
		       s->kind != WR_APPS)) {
		s->phase = phase == WR_FLASH ? WR_FAILED : WR_ERROR;
		if (!s->error[0])
			strcpy(s->error, "Operation failed. Check the serial console.");
		return;
	}
	if (phase == WR_VALIDATE) {
		s->phase = WR_PREVIEW;
		s->stamp = s->now;
		if (!s->readonly)
			s->preview_id = next_id(s);
	} else {
		s->phase = phase == WR_RECHECK ? WR_FLASH : WR_SUCCESS;
	}
}
