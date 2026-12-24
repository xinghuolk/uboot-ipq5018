/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_PLAN_H
#define WR_PLAN_H

#include <ipq_webrecovery.h>

struct wr_partition {
	char name[16];
	unsigned int offset, size;
};

struct wr_board {
	unsigned int soc, machid;
	char config_name[32];
	unsigned int nand0, page_size, block_size;
	unsigned long long capacity;
	/* SMEM aliases in physical order, with byte extents. */
	unsigned int count;
	struct wr_partition parts[17];
	unsigned int active_offset, active_size;
	/* Validated current BOOTCONFIG primary_boot selectors. */
	unsigned int boot_valid, qsee, devcfg, cdt, appsbl, rootfs;
};

struct wr_item {
	unsigned int offset, size;
	struct wr_view data;
	const char *name;
	unsigned char good[58];
};

int wr_board_index(const struct wr_board *b);
int wr_appsbl_header(const unsigned char *p, size_t capacity);

struct wr_plan {
	unsigned int count;
	struct wr_item items[9];
};

int wr_make_plan(const struct wr_image *im, const struct wr_board *board,
		 struct wr_plan *out);

#endif
