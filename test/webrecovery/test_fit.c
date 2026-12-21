/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "fdt_host.h"
#include "fixture.h"

static void corrupt(struct wr_view v, const void *at)
{
	struct wr_image im;
	unsigned char *p = (unsigned char *)at;

	assert(p >= v.data && p < v.data + v.len);
	*p ^= 1;
	assert(wr_parse_fit(v, &im) < 0);
	*p ^= 1;
}

static void malformed(struct wr_view v)
{
	struct wr_image im;
	unsigned char *p = (unsigned char *)v.data;
	int images = fdt_path_offset(p, "/images");
	int script = fdt_first_subnode(p, images);
	int hash = fdt_first_subnode(p, script);
	int prop = fdt_first_property_offset(p, script);
	int next = fdt_next_property_offset(p, prop);
	struct fdt_property *d = (void *)fdt_get_property_by_offset(p, next, NULL);
	const struct fdt_property *desc = fdt_get_property_by_offset(p, prop, NULL);
	fdt32_t saved;
	unsigned int i;

	for (i = 0; i < 40; i++)
		assert(wr_check_fdt((struct wr_view){ p, i }) < 0);
	assert(wr_parse_fit((struct wr_view){ p, v.len + 1 }, &im) < 0);
	corrupt(v, p + v.len - 1); /* nonzero padding */
	corrupt(v, p + 11); /* unaligned structure */
	corrupt(v, p + 55); /* missing reservation terminator */
	corrupt(v, p + 36); /* oversized strings */
	corrupt(v, p + fdt_off_dt_strings(p) + fdt_size_dt_strings(p) - 1);
	corrupt(v, fdt_get_name(p, hash, NULL));
	corrupt(v, fdt_getprop(p, hash, "algo", NULL));
	corrupt(v, fdt_getprop(p, script, "arch", NULL));
	corrupt(v, fdt_getprop(p, script, "data", NULL));
	corrupt(v, fdt_get_name(p, fdt_next_subnode(p, script), NULL) + 4);
	saved = d->nameoff;
	d->nameoff = desc->nameoff;
	assert(wr_check_fdt(v) < 0);
	d->nameoff = ~0U;
	assert(wr_check_fdt(v) < 0);
	d->nameoff = saved;
	saved = d->len;
	d->len = ~0U;
	assert(wr_check_fdt(v) < 0);
	d->len = saved;
}

static void single(struct wr_view s, struct wr_image *im)
{
	const void *p = s.data;
	int first, second;
	char *name, saved[80];
	const char *other;
	int len, len2;

	corrupt(s, im->ddr[3].data + 100);
	corrupt(s, im->ubi.data + im->ubi.len - 1);
	first = fdt_path_offset(p, "/images");
	first = fdt_first_subnode(p, first);
	while (first >= 0 && strncmp(fdt_get_name(p, first, NULL), "ddr-", 4))
		first = fdt_next_subnode(p, first);
	assert(first >= 0);
	second = fdt_next_subnode(p, first);
	name = (char *)fdt_get_name(p, first, &len);
	other = fdt_get_name(p, second, &len2);
	assert(len == len2 && len < (int)sizeof(saved));
	memcpy(saved, name, len);
	memcpy(name, other, len);
	assert(wr_parse_fit(s, im) < 0);
	memcpy(name, saved, len);

	/* Keep script, sbl1 and ubi in an otherwise well-formed FIT. */
	{
		unsigned char *copy = malloc(s.len);
		int script = fdt_first_subnode(p, fdt_path_offset(p, "/images"));
		int start = fdt_next_subnode(p, fdt_next_subnode(p, script));
		int ubi = start, next;
		size_t gap;

		while ((next = fdt_next_subnode(p, ubi)) >= 0)
			ubi = next;
		assert(copy && ubi > start);
		gap = ubi - start;
		memcpy(copy, p, s.len);
		memmove(copy + fdt_off_dt_struct(p) + start,
			copy + fdt_off_dt_struct(p) + ubi,
			s.len - fdt_off_dt_struct(p) - ubi);
		fdt_set_size_dt_struct(copy, fdt_size_dt_struct(p) - gap);
		fdt_set_off_dt_strings(copy, fdt_off_dt_strings(p) - gap);
		fdt_set_totalsize(copy, s.len - gap);
		s = (struct wr_view){ copy, s.len - gap };
		assert(!wr_check_fdt(s));
		assert(wr_parse_fit(s, im) < 0);
		free(copy);
	}
}

int main(void)
{
	struct wr_image im;
	struct wr_view a = fixture("APPS"), s = fixture("SINGLE");

	assert(wr_parse_fit(a, &im) == 0 && im.kind == WR_APPS && im.count == 2);
	malformed(a);
	assert(wr_parse_fit(a, &im) == 0);
	assert(wr_parse_fit(s, &im) == 0 && im.kind == WR_SINGLE && im.count == 13);
	single(s, &im);
	assert(wr_parse_fit(s, &im) == 0);
	--s.len;
	assert(wr_parse_fit(s, &im) < 0);
	free((void *)a.data);
	free((void *)s.data);
	return 0;
}
