/* SPDX-License-Identifier: GPL-2.0+ */
#include <errno.h>
#include "../../drivers/mtd/nand/qpic_erase_status.h"
#include <assert.h>
#include <string.h>
#include "fake_nand.h"

static unsigned char expected[sizeof(flash_data)], data[464 * BLOCK + 1];
static struct wr_plan plan;
static struct wr_job job;

static void setup(int slot)
{
	static const unsigned int start[] = {72,12,28,32,40,4,0,10,8};
	static const unsigned int blocks[] = {464,8,2,2,10,4,4,2,2};
	unsigned int i;

	wr_fake_reset();
	plan.count = slot < 0 ? 9 : 1;
	for (i = 0; i < plan.count; i++) {
		struct wr_item *it = &plan.items[i];

		it->offset = (slot == 1 ? 536 : start[i]) * BLOCK;
		it->size = blocks[i] * BLOCK;
		it->data.data = data + 1;
		it->data.len = i ? it->size : 3 * BLOCK;
	}
}

static int run(void)
{
	int ret;
	unsigned int n, i, last;

	do {
		last = job.done;
		i = event_count;
		ret = wr_step(&job, &wr_fake_io);
		assert(job.done >= last && job.done <= job.total);
		for (n = 0; i < event_count; i++)
			n += events[i].op != 'p';
		assert(n <= 1);
	} while (!ret);
	i = event_count;
	assert(wr_step(&job, &wr_fake_io) == ret && event_count == i);
	return ret;
}

static void reject(void)
{
	assert(wr_preflight(&plan, &wr_fake_io) < 0);
	assert(erase_calls == 0 && write_calls == 0);
}

static void failures(unsigned int i, int last)
{
	struct wr_item *it;
	unsigned int b;
	int f;

	setup(-1);
	it = &plan.items[i];
	if (!i)
		it->data.len = it->size;
	b = it->offset / BLOCK + (last ? it->size / BLOCK - 1 : 0);
	wr_fake_probe[b] = 1;
	reject();
	wr_fake_probe[b] = 5;
	reject();
	wr_fake_probe[b] = 0;
	assert(!wr_preflight(&plan, &wr_fake_io));
	for (f = NONE; f <= MISMATCH; f++) {
		event_count = 0;
		fault = f;
		fault_off = b * BLOCK;
		wr_fake_probe[b] = f == NONE ? 5 : 0;
		assert(!wr_job_init(&job, &plan));
		assert(run() < 0 && job.error && job.reason && job.item == i);
		assert(events[event_count - 1].off == fault_off);
		assert(events[event_count - 1].op == "pewrr"[f]);
	}
}

static void success(int slot)
{
	unsigned int i, off;

	setup(slot);
	memcpy(expected, flash_data, sizeof(expected));
	off = plan.items[0].offset;
	wr_fake_probe[off / BLOCK + 1] = 5;
	wr_fake_probe[off / BLOCK + 463] = 5;
	memset(expected + off, 0xff, 463 * BLOCK);
	memcpy(expected + off, data + 1, BLOCK);
	memset(expected + off + BLOCK, 0x35, BLOCK);
	memcpy(expected + off + 2 * BLOCK, data + 1 + BLOCK, 2 * BLOCK);
	for (i = 1; i < plan.count; i++) {
		off = plan.items[i].offset;
		memset(expected + off, 0xff, plan.items[i].size);
		plan.items[i].data.len = 2048;
		memcpy(expected + off, data + 1, 2048);
	}
	assert(!wr_preflight(&plan, &wr_fake_io));
	assert(!wr_job_init(&job, &plan));
	memset(&plan, 0, sizeof(plan));
	assert(run() == 1 && job.done == job.total);
	assert(erase_calls == (slot < 0 ? 496 : 462));
	assert(!memcmp(expected, flash_data, sizeof(expected)));
}

int main(void)
{
	unsigned int i;

	assert(qpic_serial_erase_result(0, 0) == 0);
	assert(qpic_serial_erase_result(-EPERM, 0) == -EPERM);
	assert(qpic_serial_erase_result(0, -ETIMEDOUT) == -ETIMEDOUT);
	assert(qpic_serial_erase_result(0, 0x0100) == -EBUSY);
	assert(qpic_serial_erase_result(0, 0x0400) == -EIO);
	setup(1);
	assert(!wr_preflight(&plan, &wr_fake_io));
	assert(!wr_job_init(&job, &plan));
	fault_off = 536 * BLOCK;
	fault = ERASE_FAIL;
	assert(run() < 0 && erase_calls == 1 && !write_calls);
	assert(job.done == 0 && job.block == 0);
	assert(wr_classify_qpic(0) == WR_GOOD);
	assert(wr_classify_qpic(5) == WR_BAD);
	assert(wr_classify_qpic(1) == WR_IO_ERROR);
	assert(wr_classify_qpic(-1) == WR_IO_ERROR);
	assert(wr_classify_qpic(7) == WR_IO_ERROR);
	for (i = 0; i < sizeof(data); i++)
		data[i] = i ^ (i >> 17);
	for (i = 0; i < 9; i++) {
		failures(i, 0);
		failures(i, 1);
	}
	success(-1);
	success(0);
	success(1);
	return 0;
}
