/* SPDX-License-Identifier: GPL-2.0+ */
#include <errno.h>
#define PROG_ERASE_OP_RESULT (1U << 7)
#include "../../drivers/mtd/nand/qpic_erase_status.h"
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include "fake_nand.h"

struct event events[100000];
unsigned int event_count, erase_calls, write_calls, fault_off;
enum fault fault;
int wr_fake_probe[1024];
unsigned char flash_data[1024 * BLOCK];

void wr_fake_reset(void)
{
	event_count = erase_calls = write_calls = 0;
	fault = NONE;
	memset(wr_fake_probe, 0, sizeof(wr_fake_probe));
	memset(flash_data, 0x35, sizeof(flash_data));
}

static void record(char op, unsigned long long off, size_t len)
{
	assert(off < sizeof(flash_data) && len <= BLOCK - off % BLOCK);
	assert(!(off % 2048) && !(len % 2048));
	assert(event_count < sizeof(events) / sizeof(events[0]));
	events[event_count++] = (struct event){ op, off, len };
}

static int probe(unsigned long long off)
{
	record('p', off, BLOCK);
	return wr_fake_probe[off / BLOCK];
}

static int erase(unsigned long long off)
{
	record('e', off, BLOCK);
	erase_calls++;
	if (fault == ERASE_FAIL && fault_off == off)
		return qpic_erase_result(0x80);
	memset(flash_data + off, 0xff, BLOCK);
	return 0;
}

static int program(unsigned long long off, const void *buf, size_t len)
{
	int short_write = fault == SHORT_WRITE && fault_off == off;

	assert(!((uintptr_t)buf % 2048));
	record('w', off, len);
	write_calls++;
	memcpy(flash_data + off, buf, len - short_write);
	return short_write ? -1 : 0;
}

static int readback(unsigned long long off, void *buf, size_t len)
{
	assert(!((uintptr_t)buf % 2048));
	record('r', off, len);
	if (fault == ECC_FAIL && fault_off == off)
		return -1;
	memcpy(buf, flash_data + off, len);
	if (fault == MISMATCH && fault_off == off)
		((unsigned char *)buf)[len - 1] ^= 1;
	return 0;
}

const struct wr_io wr_fake_io = { probe, erase, program, readback };
