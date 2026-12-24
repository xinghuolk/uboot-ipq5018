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

#define ROOT_A 0x00900000
#define ROOT_B 0x04300000

static void check_single(const struct wr_image *im)
{
	unsigned int i;

	for (i = 0; i < event_count; i++)
		if (events[i].op == 'e' || events[i].op == 'w')
			assert(events[i].off + events[i].len <= ROOT_B);
	assert(!memcmp(flash_data + ROOT_A, im->ubi.data, im->ubi.len));
	assert(!memcmp(flash_data + 0x100000, im->bootconfig.data,
		       im->bootconfig.len));
	assert(!memcmp(flash_data + 0x140000, im->bootconfig1.data,
		       im->bootconfig1.len));
}

static void exercise(const char *sample, unsigned int active, int changed)
{
	struct wr_view file = fixture(sample);
	struct wr_backend ctx = { .snapshot = snapshot, .io = &wr_fake_io,
				  .scratch = scratch };
	struct wr_session s = { .work = wr_backend_work, .ctx = &ctx,
		.buffer = (unsigned char *)file.data, .received = file.len,
		.phase = WR_VALIDATE, .upload_id = 1 };
	unsigned int ticks = 0;

	wr_fake_reset();
	board = fixture_board(active);
	if (active == ROOT_B && !strcmp(sample, "APPS")) {
		wr_fake_probe[active / BLOCK + 1] = 5;
		wr_fake_probe[active / BLOCK + 77] = 5;
		wr_fake_probe[active / BLOCK + 463] = 5;
	}
	if (changed >= 4) {
		unsigned int i;
		struct wr_image im;

		assert(!wr_parse_fit(file, &im));
		i = fixture_min_blocks(im.ubi) - (changed == 4);
		for (; i < 464; i++)
			wr_fake_probe[active / BLOCK + i] = 5;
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
	assert(s.kind == (!strcmp(sample, "SINGLE") ? WR_SINGLE : WR_APPS));
	if (s.kind == WR_SINGLE) {
		assert(!strcmp(s.slots, active == ROOT_B ? "B → A" : "A → A"));
		assert(!wr_arm(&s, s.preview_id));
	} else
		assert(!strcmp(s.slots, active == ROOT_B ? "B → B" : "A → A"));
	assert(!wr_commit(&s, s.preview_id, s.arm_id));
	switch (changed) {
	case 1: board = fixture_board(active == ROOT_B ? ROOT_A : ROOT_B); break;
	case 2: wr_fake_probe[active / BLOCK] = 5; break;
	case 3: s.buffer[1000] ^= 1; break;
	}
	while ((s.phase == WR_RECHECK || s.phase == WR_FLASH) && ++ticks < 100000)
		wr_poll(&s, ticks);
	if (changed) {
		assert(s.phase == WR_ERROR && !write_calls && !erase_calls);
		assert(!wr_begin(&s, file.len));
	} else {
		assert(s.phase == WR_SUCCESS && write_calls && erase_calls);
		if (s.kind == WR_SINGLE)
			check_single(&ctx.im);
		else {
			unsigned int e;
			assert(erase_calls == (active == ROOT_B ? 461 : 464));
			for (e = 0; e < event_count; e++) {
				assert(events[e].off >= active);
				assert(events[e].off + events[e].len <= active + 0x3a00000);
				if (events[e].op != 'p')
					assert(!wr_fake_probe[events[e].off / BLOCK]);
			}
		}
	}
	free(s.buffer);
}
int main(void)
{
	int i;
	exercise("APPS", ROOT_A, 4);
	exercise("APPS", ROOT_A, 5);
	for (i = 0; i < 4; i++)
		exercise("APPS", ROOT_A, i);
	exercise("APPS", ROOT_B, 0);
	exercise("SINGLE", ROOT_A, 0);
	exercise("SINGLE", ROOT_B, 0);
	exercise("SINGLE", ROOT_B, 1);
	puts("Backend checks passed");
	return 0;
}
