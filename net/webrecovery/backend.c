// SPDX-License-Identifier: GPL-2.0+
#ifdef USE_HOSTCC
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/types.h>
#else
#include <common.h>
#endif
#include <u-boot/crc.h>
#include <wr_debug.h>
#include "backend.h"

static int fail(struct wr_session *s, const char *msg)
{
	snprintf(s->error, sizeof(s->error), "%s", msg);
	return -1;
}

static int describe(struct wr_session *s, const struct wr_plan *p,
		    const struct wr_board *b)
{
	unsigned int i, pos = 0;
	int n;

	snprintf(s->slots, sizeof(s->slots), "%s → %s", b->rootfs ? "B" : "A",
		 p->items[0].offset == 0x900000 ? "A" : "B");
	for (i = 0; i < p->count; i++) {
		const struct wr_item *it = &p->items[i];

		n = snprintf(s->targets + pos, sizeof(s->targets) - pos,
			     "%s%s @0x%08x +0x%08x", i ? ", " : "",
			     it->name, it->offset, it->size);
		if (n < 0 || (unsigned int)n >= sizeof(s->targets) - pos)
			return -1;
		pos += n;
	}
	return 0;
}

static int same_plan(const struct wr_plan *a, const struct wr_plan *b)
{
	unsigned int i;

	if (a->count != b->count)
		return 0;
	for (i = 0; i < a->count; i++) {
		const struct wr_item *x = a->items + i, *y = b->items + i;

		if (x->offset != y->offset || x->size != y->size ||
		    x->data.data != y->data.data || x->data.len != y->data.len ||
		    strcmp(x->name, y->name) ||
		    memcmp(x->good, y->good, sizeof(x->good)))
			return 0;
	}
	return 1;
}

/* One step per poll. The client can neither provide an address nor
 * change the job which was frozen when the preview was generated.
 */
int wr_backend_work(struct wr_session *s)
{
	struct wr_backend *b = s->ctx;
	struct wr_view file = { s->buffer, s->received };
	struct wr_job *j = &b->job;
	struct wr_board board;
	unsigned int crc, bit, good = 0;
	int rc;

	if (s->phase == WR_FLASH) {
		if (s->readonly || j->item >= j->plan.count)
			return fail(s, "Writing is not authorized.");
		strcpy(s->operation, j->phase == WR_JOB_ERASE ? "Erasing" :
		       j->phase == WR_JOB_WRITE ? "Writing" : "Verifying");
		snprintf(s->partition, sizeof(s->partition), "%s",
			 j->plan.items[j->item].name);
		rc = wr_step(j, b->io);
		s->done = j->done;
		s->total = j->total;
		return rc < 0 ? fail(s, j->reason ? j->reason : "NAND operation failed.") : rc;
	}

	if (s->upload_id != b->upload_id) {
		b->upload_id = s->upload_id;
		b->stage = 0;
	}
	s->done = b->stage;
	s->total = 4;
	switch (b->stage++) {
	case 0:
		strcpy(s->operation, "Reading device information");
		memset(&board, 0, sizeof(board));
		if (b->snapshot(&board))
			return fail(s, "Cannot verify the device, boot records or authentication policy.");
		if (s->phase == WR_RECHECK &&
		    memcmp(&b->board, &board, sizeof(board)))
			return fail(s, "The device or boot slot has changed.");
		memcpy(&b->board, &board, sizeof(board));
		break;
	case 1:
		strcpy(s->operation, "Checking the FIT image");
		if (wr_parse_fit(file, &b->im))
			return fail(s, "Invalid image structure or CRC32 mismatch.");
		crc = wr_crc32(file.data, file.len);
		if (s->phase == WR_RECHECK && crc != b->crc)
			return fail(s, "The firmware differs from the preview.");
		WR_LOG(1, "FIT", "%s CRC32=%08x OK",
		       b->im.kind == WR_APPS ? "Apps" : "Single", crc);
		b->crc = crc;
		s->kind = b->im.kind;
		break;
	case 2:
		strcpy(s->operation, "Checking system volumes and board type");
		if (wr_check_ubi_space(b->im.ubi, b->board.config_name,
				 b->scratch, WR_KERNEL_CAP, &b->minimum_pebs))
			return fail(s, "System volumes or kernel configuration do not match.");
		break;
	case 3:
		strcpy(s->operation, "Checking partitions and bad blocks");
		if (wr_make_plan(&b->im, &b->board, &b->plan))
			return fail(s, "Incompatible board, boot configuration or partition layout.");
		if (wr_preflight(&b->plan, b->io))
			return fail(s, "Bad block check failed or insufficient usable space.");
		for (bit = 0; bit < sizeof(b->plan.items[0].good) * 8; bit++)
			if (b->plan.items[0].good[bit / 8] & (1U << (bit % 8)))
				good++;
		if (good < b->minimum_pebs)
			return fail(s, "Bad block check failed or insufficient usable space.");
		if (s->phase == WR_RECHECK) {
			if (!same_plan(&j->plan, &b->plan))
				return fail(s, "The partition layout or bad block map has changed.");
		} else if (wr_job_init(j, &b->plan) ||
			   describe(s, &b->plan, &b->board)) {
			return fail(s, "Cannot generate the partition list.");
		}
		b->stage = 0;
		WR_LOG(1, "NAND", "plan OK readonly=%d", s->readonly);
		s->done = s->total;
		return 1;
	default:
		return fail(s, "Unexpected validation state.");
	}
	return 0;
}
