/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "fixture.h"
#include "board_fixture.h"

static void reject(struct wr_image im, struct wr_board b)
{
	struct wr_plan p = { .count = 9 };

	assert(wr_make_plan(&im, &b, &p) < 0 && !p.count);
}

static void corrupt(struct wr_image im, struct wr_board b, struct wr_view v,
		    size_t pos)
{
	unsigned char *p = (unsigned char *)v.data;

	assert(pos < v.len);
	p[pos] ^= 1;
	reject(im, b);
	p[pos] ^= 1;
}

static void check_single(struct wr_image im, struct wr_board b)
{
	const struct wr_view src[] = {
		im.ubi, im.tz, im.devcfg, im.ddr[3], im.uboot, im.mibib,
		im.sbl1, im.bootconfig1, im.bootconfig
	};
	const unsigned int targets[] = {15, 4, 6, 8, 11, 1, 0, 3, 2};
	const unsigned int protected[] = {5, 7, 9, 10, 12, 13, 14, 16};
	struct wr_board ref = fixture_board(0x900000);
	struct wr_plan p;
	int i, j;

	assert(!wr_make_plan(&im, &b, &p) && p.count == 9);
	for (i = 0; i < 9; i++) {
		struct wr_item *it = &p.items[i];
		struct wr_partition *r = &ref.parts[targets[i]];

		assert(it->offset == r->offset && it->size == r->size);
		assert(!strcmp(it->name, r->name));
		assert(it->data.data == src[i].data && it->data.len == src[i].len);
		for (j = 0; j < 8; j++) {
			r = &ref.parts[protected[j]];
			assert(it->offset + it->size <= r->offset ||
			       r->offset + r->size <= it->offset);
		}
	}
}

int main(void)
{
	struct wr_view apps = fixture("APPS"), single = fixture("SINGLE");
	struct wr_board b = fixture_board(0x4300000);
	struct wr_plan p;
	struct wr_image im;
	int i;

	assert(!wr_parse_fit(apps, &im));
	assert(!wr_make_plan(&im, &b, &p) && p.count == 1);
	assert(p.items[0].offset == 0x4300000 && p.items[0].size == 0x3a00000);
	assert(!strcmp(p.items[0].name, "rootfs_1"));
	b = fixture_board(0x900000);
	assert(!wr_make_plan(&im, &b, &p) && p.count == 1);
	assert(p.items[0].offset == 0x900000);
	reject(im, fixture_board(0));
#define INVALID(field, value) do { struct wr_board bad = b; \
	bad.field = (value); reject(im, bad); } while (0)
	INVALID(soc, 0);
	INVALID(machid, 0);
	INVALID(nand0, 0);
	INVALID(page_size, 4096);
	INVALID(block_size, 65536);
	INVALID(capacity, 0x7c00000);
	INVALID(active_size, 0);
	INVALID(parts[6].offset, 0x180000);
	INVALID(parts[16].size, 0xffffffff);
	INVALID(rootfs, 1);
	INVALID(boot_valid, 0);
	INVALID(config_name[0], 0);
	im.ubi.len = 0x3a20000;
	reject(im, b);

	assert(!wr_parse_fit(single, &im));
	check_single(im, b);
	/* U-Boot and rootfs can be selected independently. */
	b.appsbl = 1;
	strcpy(b.parts[11].name, "0:APPSBL_1");
	strcpy(b.parts[12].name, "0:APPSBL");
	check_single(im, b);
	b = fixture_board(0x4300000);
	check_single(im, b);
	INVALID(rootfs, 0);
	INVALID(active_offset, 0x900000);
	INVALID(appsbl, 1);
	b.appsbl = 1;
	strcpy(b.parts[11].name, "0:APPSBL_1");
	strcpy(b.parts[12].name, "0:APPSBL");
	check_single(im, b);
	/* Even matching BOOTCONFIG copies must select physical A. */
	for (i = 0; i < 8; i++) {
		size_t sel = 12 + i * 20 + 16;
		unsigned char *a = (unsigned char *)im.bootconfig.data;
		unsigned char *c = (unsigned char *)im.bootconfig1.data;

		a[sel] = c[sel] = 1;
		reject(im, b);
		a[sel] = c[sel] = 0;
	}
	b = fixture_board(0x900000);
	b.soc++;
	b.machid = 0x08040002;
	strcpy(b.config_name, "config@mp03.3");
	assert(!wr_make_plan(&im, &b, &p) && p.items[3].data.data == im.ddr[0].data);
	b.machid = 0x08040000;
	strcpy(b.config_name, "config@mp02.1");
	assert(!wr_make_plan(&im, &b, &p) && p.items[3].data.data == im.ddr[1].data);
	b.machid = 0x08040200;
	strcpy(b.config_name, "config@mp02.1-c3");
	reject(im, b);

	b = fixture_board(0x900000);
	for (i = 0; i < 4; i++)
		corrupt(im, b, im.ddr[i], 30);
	corrupt(im, b, im.ddr[3], 14);
	corrupt(im, b, im.ddr[3], 87);
	corrupt(im, b, im.mibib, 0);
	corrupt(im, b, im.mibib, 0x80c);
	corrupt(im, b, im.mibib, 0x828);
	corrupt(im, b, im.mibib, 0x180c);
	corrupt(im, b, im.mibib, 0x2180c);
	corrupt(im, b, im.mibib, 0x10000);
	corrupt(im, b, im.mibib, 0x20820);
	corrupt(im, b, im.bootconfig1, 4);
	im.bootconfig1 = im.bootconfig;
	corrupt(im, b, im.bootconfig, 4);
	corrupt(im, b, im.bootconfig, 12);
	corrupt(im, b, im.bootconfig, 128);
	corrupt(im, b, im.bootconfig, 332);
	corrupt(im, b, im.sbl1, 0);
	corrupt(im, b, im.sbl1, 0x2804);
	corrupt(im, b, im.tz, 4);
	corrupt(im, b, im.devcfg, 64 + 39);
	corrupt(im, b, im.uboot, 52 + 19);
	im.uboot.len = 0x140800;
	reject(im, b);
	free((void *)apps.data);
	free((void *)single.data);
	return 0;
}
