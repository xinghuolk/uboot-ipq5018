/* SPDX-License-Identifier: GPL-2.0+ */
#include <stdio.h>
#include <stdlib.h>
#include "fixture.h"

struct wr_view fixture(const char *env_name)
{
	const char *path = getenv(env_name);
	FILE *f = path ? fopen(path, "rb") : NULL;
	unsigned char *data;
	long len;

	if (!f || fseek(f, 0, SEEK_END) || (len = ftell(f)) <= 0 ||
	    fseek(f, 0, SEEK_SET) || !(data = malloc(len)) ||
	    fread(data, 1, len, f) != (size_t)len || fclose(f)) {
		fprintf(stderr, "Failed to load fixture %s\n", env_name);
		exit(EXIT_FAILURE);
	}
	return (struct wr_view){ data, len };
}

/* Two layout blocks, WL and EBA, plus the five volume reservations. */
unsigned int fixture_min_blocks(struct wr_view ubi)
{
	unsigned int i, blocks = 4;

	if (ubi.len < 4096 + 5 * 172)
		abort();
	for (i = 0; i < 5; i++) {
		const unsigned char *r = ubi.data + 4096 + i * 172;

		blocks += ((unsigned int)r[0] << 24) | (r[1] << 16) |
			  (r[2] << 8) | r[3];
	}
	return blocks;
}
