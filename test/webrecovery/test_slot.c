// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#define NUM_ALT_PARTITION 16
#include "../../arch/arm/include/asm/arch-qca-common/smem.h"
#include "board_fixture.h"
#include "fixture.h"
#include "../../board/qca/arm/ipq5018/recovery_board.c"
#include "../../board/qca/arm/ipq5018/bootslot.c"

static unsigned char flash[2][BLOCK], image[PAGE], scratch[BLOCK + 65536];
static int erases, fail_write, corrupt, bad, accept = 1;

static int probe(unsigned long long off)
{
	return bad;
}

static int index_of(unsigned long long off)
{
	assert(off == 0x100000 || off == 0x140000);
	return off == 0x140000;
}

static int erase(unsigned long long off)
{
	int i = index_of(off);
	assert(i == !(erases % 2));
	erases++;
	memset(flash[i], 255, BLOCK);
	return 0;
}

static int write_page(unsigned long long off, const void *buf, size_t len)
{
	int i = index_of(off);
	assert(len == PAGE || len == 65536);
	if (fail_write == erases)
		return -1;
	memcpy(flash[i], buf, len);
	if (corrupt)
		flash[i][0] ^= 1;
	return 0;
}

static int read_data(unsigned long long off, void *buf, size_t len)
{
	if (off == 0x500000 || off == 0x640000) {
		assert(len == PAGE);
		memcpy(buf, image, len);
	} else {
		assert(len <= BLOCK);
		memcpy(buf, flash[index_of(off)], len);
	}
	return 0;
}

static int approve(void) { return accept; }

int main(int argc, char **argv)
{
	struct wr_board b = fixture_board(0x4300000);
	const struct wr_io io = {probe, erase, write_page, read_data};
	qca_smem_bootconfig_info_t bc = {
		.magic_start = 0xa3a2a1a0, .magic_end = 0xb3b2b1b0,
		.age = 82, .numaltpart = 8,
		.per_part_entry = {
			{"0:QSEE", 1}, {"0:DEVCFG", 1}, {"0:CDT", 1}, {"0:APPSBL", 1},
			{"0:HLOS", 0}, {"rootfs", 1}, {"0:WIFIFW", 0}, {"0:BTFW", 0}
		}
	};
	unsigned char original[BLOCK];
	int i;

	memset(original, 255, BLOCK);
	memset(original, 0, PAGE);
	memcpy(original, &bc, sizeof(bc));
	if (argc == 3) {
		FILE *f = fopen(argv[1], "rb");
		assert(f && fread(original, 1, BLOCK, f) == BLOCK);
		fclose(f);
	} else {
		assert(argc == 1);
	}
	for (i = 0; i < 2; i++)
		memcpy(flash[i], original, BLOCK);
#define RUN(x) slot_run(&b, &io, scratch, x, approve)
	assert(!RUN(-1) && !RUN(1) && !erases);
	assert(RUN(0) && !erases);
	{
		if (argc == 3) {
			FILE *f = fopen(argv[2], "rb");
			assert(f && fread(image, 1, PAGE, f) == PAGE);
			fclose(f);
		} else {
			struct wr_image im;
			assert(!wr_parse_fit(fixture("SINGLE"), &im));
			memcpy(image, im.uboot.data, PAGE);
		}
	}
	bad = 1;
	assert(RUN(0) && !erases);
	bad = 0;
	flash[1][4]++;
	assert(RUN(0) && !erases);
	flash[1][4]--;
	accept = 0;
	assert(RUN(0) && !erases);
	accept = 1;
	assert(!RUN(0) && erases == 2);
	original[4]++;
	original[88] = 0;
	assert(!memcmp(flash[0], original, BLOCK) && !memcmp(flash[1], original, BLOCK));
	assert(!RUN(1) && erases == 4);
	original[4]++;
	original[88] = 1;
	assert(!memcmp(flash[0], original, BLOCK) && !memcmp(flash[1], original, BLOCK));
	memset(flash[0] + PAGE, 0, 65536 - PAGE);
	memset(flash[1] + PAGE, 0, 65536 - PAGE);
	memset(original + PAGE, 0, 65536 - PAGE);
	assert(!RUN(0) && erases == 6);
	assert(!RUN(1) && erases == 8);
	original[4] += 2;
	assert(!memcmp(flash[0], original, BLOCK) && !memcmp(flash[1], original, BLOCK));
	corrupt = 1;
	assert(RUN(0) && erases == 9 && !memcmp(flash[0], original, BLOCK));
	memcpy(flash[1], original, BLOCK);
	corrupt = 0;
	erases = 0;
	fail_write = 2;
	assert(RUN(0) && erases == 2 && flash[1][88] == 0);
	puts("bootslot tests passed");
}
