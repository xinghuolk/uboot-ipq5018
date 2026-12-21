/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wr_ubi.h>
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
