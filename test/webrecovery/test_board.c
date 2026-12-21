/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#ifndef __USE_MISC
typedef long long loff_t;
#endif
#define NUM_ALT_PARTITION 16
#include "../../arch/arm/include/asm/arch-qca-common/smem.h"
#include "../../board/qca/arm/ipq5018/recovery_board.c"

int main(void)
{
	struct wr_board b = {0};
	qca_smem_bootconfig_info_t boot = {
		.magic_start = _SMEM_DUAL_BOOTINFO_MAGIC_START,
		.magic_end = _SMEM_DUAL_BOOTINFO_MAGIC_END,
		.age = 1, .numaltpart = 8,
		.per_part_entry = {
			{ "0:QSEE", 0 }, { "0:DEVCFG", 0 }, { "0:CDT", 0 },
			{ "0:APPSBL", 0 }, { "0:HLOS", 0 }, { "rootfs", 1 },
			{ "0:WIFIFW", 0 }, { "0:BTFW", 0 }
		}
	};
	assert(!selectors(&b, &boot) && b.rootfs == 1);
	boot.numaltpart = 17;
	assert(selectors(&b, &boot));
	boot.numaltpart = 8;
	boot.per_part_entry[5].primaryboot = 2;
	assert(selectors(&b, &boot));
	boot.per_part_entry[5] = boot.per_part_entry[0];
	assert(selectors(&b, &boot));
	assert(!reset_pin(0x08040002, 38));
	assert(!reset_pin(0x08040004, 19));
	assert(reset_pin(0x08040004, 38));
	assert(reset_pin(0x08040000, 19));
	assert(hold(0, 0) < 0);
	assert(hold(1, 59) == 0);
	assert(hold(1, 60) == 0);
	assert(hold(0, 2999) < 0);
	assert(hold(1, 3059) == 0);
	assert(hold(1, 3060) > 0);
	return 0;
}
