// SPDX-License-Identifier: GPL-2.0+
#include <stdlib.h>
#include <string.h>
#include "backend.h"
#include "board_fixture.h"
#include "fake_nand.h"

static int sample_board(struct wr_board *board)
{
	const char *slot = getenv("WR_PREVIEW_SLOT");

	*board = fixture_board(slot && !strcmp(slot, "B") ? 0x04300000 : 0x00900000);
	return 0;
}

int wr_preview_work(struct wr_session *s)
{
	static unsigned char scratch[WR_KERNEL_CAP] __attribute__((aligned(64)));
	static struct wr_backend backend = {
		.snapshot = sample_board, .io = &wr_fake_io, .scratch = scratch
	};

	if (s->upload_id != backend.upload_id)
		wr_fake_reset();
	s->ctx = &backend;
	return wr_backend_work(s);
}
