/* SPDX-License-Identifier: GPL-2.0+ */
#ifdef USE_HOSTCC
#include <string.h>
#else
#include <common.h>
#endif
#include <wr_flash.h>

enum wr_block wr_classify_qpic(int raw)
{
	return raw == 0 ? WR_GOOD : raw == 5 ? WR_BAD : WR_IO_ERROR;
}

#define PAGE_BYTES 2048
#define BLOCK_BYTES 131072
#define BATCH_BYTES (8 * PAGE_BYTES)

/* Only one job can run. Never DMA into an inline, unaligned FIT node. */
static unsigned char bounce[BATCH_BYTES] __attribute__((aligned(PAGE_BYTES)));

static int good(const struct wr_item *it, unsigned int b)
{
	return it->good[b / 8] & (1U << (b % 8));
}

/* Defense in depth at the writer boundary, in wr_make_plan order. */
static int valid(const struct wr_plan *plan)
{
	static const unsigned int start[] = { 72, 12, 28, 32, 40, 4, 0, 10, 8 };
	static const unsigned int blocks[] = { 464, 8, 2, 2, 10, 4, 4, 2, 2 };
	unsigned int i;

	if (!plan || (plan->count != 1 && plan->count != 9))
		return 0;
	for (i = 0; i < plan->count; i++) {
		const struct wr_item *it = &plan->items[i];

		if (it->offset != start[i] * BLOCK_BYTES &&
		    !(plan->count == 1 && it->offset == 536 * BLOCK_BYTES))
			return 0;
		if (it->size != blocks[i] * BLOCK_BYTES || !it->data.data ||
		    !it->data.len || it->data.len > it->size ||
		    it->data.len % (i ? PAGE_BYTES : BLOCK_BYTES))
			return 0;
	}
	return 1;
}

static unsigned int capacity(const struct wr_item *it)
{
	unsigned int b, bytes = 0;

	for (b = 0; b < it->size / BLOCK_BYTES; b++)
		if (good(it, b))
			bytes += BLOCK_BYTES;
	return bytes;
}

int wr_preflight(struct wr_plan *plan, const struct wr_io *io)
{
	unsigned int i, b;

	if (!valid(plan) || !io || !io->probe)
		return -1;
	for (i = 0; i < plan->count; i++) {
		struct wr_item *it = &plan->items[i];

		memset(it->good, 0, sizeof(it->good));
		for (b = 0; b < it->size / BLOCK_BYTES; b++) {
			int raw = io->probe(it->offset + b * BLOCK_BYTES);
			enum wr_block state = wr_classify_qpic(raw);

			WR_SERVICE();

			if (state == WR_IO_ERROR || (i && state == WR_BAD))
				goto fail;
			if (state == WR_GOOD)
				it->good[b / 8] |= 1U << (b % 8);
		}
		if (capacity(it) < it->data.len)
			goto fail;
	}
	return 0;

fail:
	memset(plan->items[0].good, 0, sizeof(plan->items[0].good));
	return -1;
}

int wr_job_init(struct wr_job *job, const struct wr_plan *plan)
{
	unsigned int i, bytes;

	if (!job)
		return -1;
	memset(job, 0, sizeof(*job));
	if (!valid(plan))
		return -1;
	for (i = 0; i < plan->count; i++) {
		const struct wr_item *it = &plan->items[i];

		bytes = capacity(it);
		if (bytes < it->data.len || (i && bytes != it->size))
			return -1;
		job->total += bytes + 2 * it->data.len;
	}
	job->plan = *plan;
	job->phase = WR_JOB_ERASE;
	return 0;
}

static int stop_job(struct wr_job *job, const char *reason)
{
	job->reason = reason;
	job->error = -1;
	return job->error;
}

int wr_step(struct wr_job *job, const struct wr_io *io)
{
	const struct wr_item *it;
	const unsigned char *src;
	unsigned int blocks, off, len;

	if (!job || job->error || job->item >= job->plan.count)
		return -1;
	if (job->phase == WR_JOB_DONE)
		return 1;
	if (!io || !io->probe || !io->erase || !io->write || !io->read)
		return stop_job(job, "Missing NAND operations");
	it = &job->plan.items[job->item];
	blocks = it->size / BLOCK_BYTES;
	while (job->block < blocks && !good(it, job->block))
		job->block++;
	if (job->block == blocks) {
		if (job->phase != WR_JOB_ERASE)
			return stop_job(job, "NAND mapping exhausted");
		job->phase = WR_JOB_WRITE;
		job->block = 0;
		return 0;
	}
	off = it->offset + job->block * BLOCK_BYTES;
	if (!job->page && wr_classify_qpic(io->probe(off)) != WR_GOOD)
		return stop_job(job, "NAND block probe failed or new bad block");
	if (job->phase == WR_JOB_ERASE) {
		if (io->erase(off))
			return stop_job(job, "NAND erase failed");
		job->done += BLOCK_BYTES;
		job->block++;
		return 0;
	}

	off += job->page * PAGE_BYTES;
	src = it->data.data + job->source;
	len = it->data.len - job->source;
	if (len > BATCH_BYTES)
		len = BATCH_BYTES;
	if (job->phase == WR_JOB_WRITE) {
		memcpy(bounce, src, len);
		if (io->write(off, bounce, len))
			return stop_job(job, "NAND write failed");
	} else {
		if (io->read(off, bounce, len))
			return stop_job(job, "NAND read failed");
		if (memcmp(bounce, src, len))
			return stop_job(job, "NAND readback mismatch");
	}
	job->done += len;
	job->source += len;
	job->page += len / PAGE_BYTES;
	if (job->page == BLOCK_BYTES / PAGE_BYTES) {
		job->page = 0;
		job->block++;
	}
	if (job->source != it->data.len)
		return 0;
	job->block = job->page = job->source = 0;
	if (job->phase == WR_JOB_WRITE) {
		job->phase = WR_JOB_VERIFY;
	} else if (job->item + 1 < job->plan.count) {
		job->item++;
		job->phase = WR_JOB_ERASE;
	} else {
		job->phase = WR_JOB_DONE;
		return 1;
	}
	return 0;
}
