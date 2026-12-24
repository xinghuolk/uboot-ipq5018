/* SPDX-License-Identifier: GPL-2.0+ */
#include <assert.h>
#include <stdio.h>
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
	{
		static unsigned char dtb[65536];
		struct reset_button key = {0};
		FILE *file = fopen("build/button.dtb", "rb");

		assert(file && fread(dtb, 1, sizeof(dtb), file) > 0);
		fclose(file);
		assert(!reset_button(dtb, 0x08040000, &key));
		assert(reset_button(dtb, 0x08040004, &key));
		assert(key.pin == 38 && key.low && key.debounce == 60);
		{
			unsigned int pin, low;
			struct wr_led led = {0};
			assert(status_led(dtb, 0x08040004, &pin, &low));
			assert(pin == 30 && !low);
			assert(!status_led(dtb, 0x08040104, &pin, &low));
			assert(led_update(&led, WR_LED_OFF, 0) == -1);
			assert(led_update(&led, WR_LED_FAST, 0) == 1);
			assert(led_update(&led, WR_LED_FAST, 99) == -1);
			assert(led_update(&led, WR_LED_FAST, 100) == 0);
			assert(led_update(&led, WR_LED_OFF, 101) == 0);
			assert(led_update(&led, WR_LED_WEB, 200) == 1);
			assert(led_update(&led, WR_LED_WEB, 700) == 0);
			assert(led_update(&led, WR_LED_UPLOAD, 701) == 1);
			assert(led_update(&led, WR_LED_UPLOAD, 951) == 0);
			assert(led_update(&led, WR_LED_ON, 960) == 1);
			assert(led_update(&led, WR_LED_ON, 5960) == -1);
		}
		/* Press during the last second, keep holding past zero. */
		assert(sample_button(&key, 1, 4000) == WR_RELEASED);
		assert(sample_button(&key, 0, 4990) == WR_HOLDING);
		assert(sample_button(&key, 0, 5000) == WR_HOLDING);
		assert(sample_button(&key, 0, 8049) == WR_HOLDING);
		assert(sample_button(&key, 0, 8050) == WR_TRIGGERED);
		assert(sample_button(&key, 1, 8100) == WR_RELEASED);
		/* A short press cannot count towards the next hold. */
		assert(sample_button(&key, 0, 8200) == WR_HOLDING);
		assert(sample_button(&key, 1, 8500) == WR_RELEASED);
		assert(sample_button(&key, 0, 8600) == WR_HOLDING);
		assert(sample_button(&key, 0, 11260) == WR_HOLDING);
		assert(sample_button(&key, 1, 11270) == WR_RELEASED);
		key.low = 0;
		key.debounce = 20;
		assert(sample_button(&key, 1, 0) == WR_HOLDING);
		assert(sample_button(&key, 1, 3020) == WR_TRIGGERED);
		assert(sample_button(&key, 0, 3021) == WR_RELEASED);
	}
	return 0;
}
