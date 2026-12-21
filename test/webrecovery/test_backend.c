/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fixture.h"
#include "fake_nand.h"
#include "board_fixture.h"
#include "backend.h"

static struct wr_board board;
static unsigned char scratch[WR_KERNEL_CAP];
static int snapshot(struct wr_board *out)
{
	*out = board;
	return 0;
}

static void exercise(const char *sample, int changed)
{
	struct wr_view file = fixture(sample);
	struct wr_backend ctx = { .snapshot = snapshot, .io = &wr_fake_io,
				  .scratch = scratch };
	struct wr_session s = { .work = wr_backend_work, .ctx = &ctx,
		.buffer = (unsigned char *)file.data, .received = file.len,
		.phase = WR_VALIDATE, .upload_id = 1 };
	unsigned int ticks = 0;

	wr_fake_reset();
	board = fixture_board(0x900000);
	/* 230 reserved by volumes plus two layout, one WL and one EBA. */
	if (changed >= 4) {
		unsigned int i;
		for (i = changed == 4 ? 233 : 234; i < 464; i++)
			wr_fake_probe[0x900000 / BLOCK + i] = 5;
	}
	while (s.phase == WR_VALIDATE && ++ticks < 100)
		wr_poll(&s, ticks);
	if (changed >= 4) {
		assert(s.phase == (changed == 4 ? WR_ERROR : WR_PREVIEW));
		assert(!erase_calls && !write_calls);
		free(s.buffer);
		return;
	}
	assert(s.phase == WR_PREVIEW && !erase_calls && !write_calls);
	if (s.kind == WR_SINGLE)
		assert(!wr_arm(&s, s.preview_id));
	assert(!wr_commit(&s, s.preview_id, s.arm_id));
	switch (changed) {
	case 1: board = fixture_board(0x4300000); break;
	case 2: wr_fake_probe[0x900000 / BLOCK] = 5; break;
	case 3: s.buffer[1000] ^= 1; break;
	}
	while ((s.phase == WR_RECHECK || s.phase == WR_FLASH) && ++ticks < 100000)
		wr_poll(&s, ticks);
	if (changed) {
		assert(s.phase == WR_ERROR && !write_calls && !erase_calls);
		assert(!wr_begin(&s, file.len));
	} else
		assert(s.phase == WR_SUCCESS && write_calls && erase_calls);
	free(s.buffer);
}
int main(void)
{
	int i;
	exercise("APPS", 4);
	exercise("APPS", 5);
	for (i = 0; i < 4; i++)
		exercise("APPS", i);
	exercise("SINGLE", 0);
	puts("Backend checks passed");
	return 0;
}
