// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <limits.h>
#include "http.h"

static unsigned char data[16];
static int writes;
static int step(struct wr_session *s)
{
	if (s->phase == WR_FLASH)
		writes++;
	return 1;
}

static int failure(struct wr_session *s)
{
	return -1;
}

static struct wr_session fixture_preview(enum wr_kind kind)
{
	struct wr_session s = { .buffer = data, .work = step, .peer = 4 };

	assert(!wr_begin(&s, 4));
	s.received = 4;
	s.phase = WR_VALIDATE;
	s.kind = kind;
	wr_poll(&s, ULONG_MAX - 20);
	assert(s.phase == WR_PREVIEW && s.preview_id);
	return s;
}

static void test_reentry(void)
{
	struct wr_session s = { 0 };
	unsigned int preview = 0, arm = 0, i;

	for (i = 0; i < 2; i++) {
		wr_enter(&s, 123);
		s.buffer = data;
		s.work = step;
		s.peer = 4;
		assert(!wr_begin(&s, 4) && s.upload_id > 123);
		s.received = 4;
		s.phase = WR_VALIDATE;
		s.kind = WR_SINGLE;
		wr_poll(&s, 124);
		if (i)
			assert(wr_arm(&s, preview) < 0);
		assert(!wr_arm(&s, s.preview_id));
		if (i) {
			assert(wr_commit(&s, preview, arm) < 0);
			assert(wr_commit(&s, s.preview_id, arm) < 0);
		}
		preview = s.preview_id;
		arm = s.arm_id;
	}
}

int main(void)
{
	struct wr_session s = fixture_preview(WR_SINGLE);
	unsigned int id = s.preview_id;

	test_reentry();

	assert(wr_commit(&s, id, 0) < 0);
	s.peer++;
	assert(wr_arm(&s, id) < 0 && wr_cancel(&s) < 0);
	s.peer--;
	assert(!wr_arm(&s, id) && s.arm_id);
	assert(wr_arm(&s, id) < 0 && wr_commit(&s, id, id) < 0);
	assert(!wr_commit(&s, id, s.arm_id));
	assert(wr_commit(&s, s.preview_id, s.arm_id) < 0);
	assert(wr_begin(&s, 4) < 0 && wr_cancel(&s) < 0 && !writes);
	wr_poll(&s, 5);
	assert(s.phase == WR_FLASH && !writes);
	wr_poll(&s, 6);
	wr_poll(&s, 7);
	assert(writes == 1 && s.phase == WR_SUCCESS);
	s = fixture_preview(WR_APPS);
	assert(wr_arm(&s, s.preview_id) < 0);
	wr_poll(&s, 299978);
	assert(s.preview_id);
	wr_poll(&s, 299979);
	assert(!s.preview_id && wr_commit(&s, id, 0) < 0);
	assert(!wr_begin(&s, 4));
	wr_poll(&s, 329979);
	assert(s.phase == WR_ERROR && !s.received);
	assert(!wr_begin(&s, 4));
	s.work = failure;
	s.phase = WR_VALIDATE;
	wr_poll(&s, 329980);
	assert(!s.preview_id && s.phase == WR_ERROR);
	s = fixture_preview(WR_APPS);
	assert(!wr_commit(&s, s.preview_id, 0));
	s.work = failure;
	wr_poll(&s, 0);
	assert(s.phase == WR_ERROR && writes == 1 && !s.preview_id);
	assert(!wr_begin(&s, 4));
	s = fixture_preview(WR_APPS);
	assert(!wr_commit(&s, s.preview_id, 0));
	wr_poll(&s, 0);
	assert(s.phase == WR_FLASH);
	s.work = failure;
	wr_poll(&s, 1);
	assert(s.phase == WR_FAILED && writes == 1 && wr_begin(&s, 4) < 0);
	return 0;
}
