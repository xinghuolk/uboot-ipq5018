/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wr_ubi.h>
#include <u-boot/crc.h>

static void fix_crc(unsigned char *p, unsigned int len, unsigned char *out)
{
	unsigned int crc = crc32_no_comp(~0U, p, len);

	out[0] = crc >> 24;
	out[1] = crc >> 16;
	out[2] = crc >> 8;
	out[3] = crc;
}
#include "fixture.h"

static void exercise(const char *name)
{
	struct wr_view file = fixture(name);
	struct wr_image im;
	unsigned char *p, *scratch = malloc(WR_KERNEL_CAP);
	const char *config = "config@mp03.5-c1";
	unsigned char *second;
	size_t i, mutated[] = { 0, 17, 2048, 4112, 0x21000, 0x41000 };
	assert(scratch && !wr_parse_fit(file, &im));
	p = (unsigned char *)im.ubi.data;
	assert(!wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP));
	assert(!wr_check_ubi(im.ubi, "config@mp02.1", scratch, WR_KERNEL_CAP));
	assert(wr_check_ubi(im.ubi, "config@unsupported", scratch, WR_KERNEL_CAP) < 0);
	assert(wr_check_ubi(im.ubi, config, scratch, 1024) < 0);
	for (i = 0; i < sizeof(mutated)/sizeof(*mutated); i++) {
		p[mutated[i]] ^= 1;
		assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
		p[mutated[i]] ^= 1;
	}
	/* Valid CRC with excessive EC in a noninitial PEB. */
	second = p + 0x20000;
	for (i = 8; i <= 12; i += 4) {
		second[i] ^= 0x80;
		fix_crc(second, 60, second + 60);
		assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
		second[i] ^= 0x80;
		fix_crc(second, 60, second + 60);
	}
	/* Truncate just the last dynamic rootfs block. */
	im.ubi.len -= 0x20000;
	assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
	im.ubi.len += 0x20000;
	{
		unsigned int fields[] = {7, 11, 13, 144}, j, k, minimum;
		unsigned char *v = p + im.ubi.len - 0x20000 + 2048;

		/* Changing a static reservation must change the attach minimum. */
		for (j = 0; j < 2; j++) {
			for (k = 0; k < 2; k++) {
				unsigned char *r = p + k * 0x20000 + 4096;

				r[3] ^= 1;
				fix_crc(r, 168, r + 168);
			}
			assert(!wr_check_ubi_space(im.ubi, config, scratch,
						   WR_KERNEL_CAP, &minimum));
			assert(minimum == fixture_min_blocks(im.ubi));
		}
		for (i = 0; i < 4; i++) {
			for (j = 0; j < 2; j++) {
				for (k = 0; k < 2; k++) {
					unsigned char *r = p + k * 0x20000 + 4096;

					r[fields[i]] ^= 1;
					fix_crc(r, 168, r + 168);
				}
				if (!j)
					assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
			}
		}
		for (i = 23; i <= 35; i += 4) {
			v[i] ^= 1;
			fix_crc(v, 60, v + 60);
			assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
			v[i] ^= 1;
			fix_crc(v, 60, v + 60);
		}
	}
	/* Duplicate the selected configuration with valid static data CRC. */
	for (i = 0; i + 17 < im.ubi.len; i++)
		if (!memcmp(p + i, "config@mp03.5-c2", 17))
			break;
	assert(i + 17 < im.ubi.len);
	{
		unsigned char *v = p + i / 0x20000 * 0x20000 + 2048;
		unsigned int len = v[21] * 65536U + v[22] * 256U + v[23];

		p[i + 15] = '1';
		fix_crc(v + 2048, len, v + 32);
		fix_crc(v, 60, v + 60);
		assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
		p[i + 15] = '2';
		fix_crc(v + 2048, len, v + 32);
		fix_crc(v, 60, v + 60);
	}
	assert(!wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP));
	/* Two valid headers describing the same logical block. */
	second = p + 3 * 0x20000;
	memcpy(second, p + 2 * 0x20000, 0x20000);
	assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
	--im.ubi.len;
	assert(wr_check_ubi(im.ubi, config, scratch, WR_KERNEL_CAP) < 0);
	free((void *)file.data);
	free(scratch);
}

int main(void)
{
	exercise("APPS");
	exercise("SINGLE");
	puts("UBI checks passed");
	return 0;
}
