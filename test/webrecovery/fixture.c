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
