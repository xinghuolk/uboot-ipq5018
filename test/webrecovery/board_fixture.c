/* SPDX-License-Identifier: GPL-2.0+ */
#include "board_fixture.h"

struct wr_board fixture_board(unsigned int active_offset)
{
	struct wr_board b = {
		.soc = 0x20180100, .machid = 0x08040004,
		.config_name = "config@mp03.5-c1",
		.nand0 = 1, .page_size = 2048, .block_size = 131072,
		.capacity = 0x8000000, .count = 17,
		.active_offset = active_offset, .active_size = 0x3a00000,
		.boot_valid = 1,
		.parts = {
			{ "0:SBL1", 0, 0x80000 },
			{ "0:MIBIB", 0x80000, 0x80000 },
			{ "0:BOOTCONFIG", 0x100000, 0x40000 },
			{ "0:BOOTCONFIG1", 0x140000, 0x40000 },
			{ "0:QSEE", 0x180000, 0x100000 },
			{ "0:QSEE_1", 0x280000, 0x100000 },
			{ "0:DEVCFG", 0x380000, 0x40000 },
			{ "0:DEVCFG_1", 0x3c0000, 0x40000 },
			{ "0:CDT", 0x400000, 0x40000 },
			{ "0:CDT_1", 0x440000, 0x40000 },
			{ "0:APPSBLENV", 0x480000, 0x80000 },
			{ "0:APPSBL", 0x500000, 0x140000 },
			{ "0:APPSBL_1", 0x640000, 0x140000 },
			{ "0:ART", 0x780000, 0x100000 },
			{ "0:TRAINING", 0x880000, 0x80000 },
			{ "rootfs", 0x900000, 0x3a00000 },
			{ "rootfs_1", 0x4300000, 0x3a00000 },
		}
	};

	if (active_offset == 0x4300000) {
		b.rootfs = 1;
		b.parts[15].name[6] = '_';
		b.parts[15].name[7] = '1';
		b.parts[16].name[6] = b.parts[16].name[7] = 0;
	}
	return b;
}
