/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef USE_HOSTCC
#include <common.h>
#include <command.h>
#include <fdtdec.h>
#include <malloc.h>
#include <nand.h>
#include <net.h>
#include <watchdog.h>
#include <asm/arch-qca-common/qca_common.h>
#include <asm/arch-qca-common/scm.h>
#include <ipq5018.h>
#include <dt-bindings/qcom/gpio-ipq5018.h>
#else
#include "fdt_host.h"
#endif
#include <wr_board.h>
#include <wr_ubi.h>

static int selectors(struct wr_board *b, const qca_smem_bootconfig_info_t *bc)
{
	static const char *const keys[] = {
		"0:QSEE", "0:DEVCFG", "0:CDT", "0:APPSBL",
		"0:HLOS", "rootfs", "0:WIFIFW", "0:BTFW"
	};
	unsigned int *dest[] = {
		&b->qsee, &b->devcfg, &b->cdt, &b->appsbl,
		NULL, &b->rootfs, NULL, NULL
	};
	unsigned int i, j, seen = 0;

	if (bc->magic_start != _SMEM_DUAL_BOOTINFO_MAGIC_START ||
	    bc->magic_end != _SMEM_DUAL_BOOTINFO_MAGIC_END ||
	    bc->numaltpart != sizeof(keys) / sizeof(keys[0]))
		return -1;
	for (i = 0; i < bc->numaltpart; i++) {
		const struct per_part_info *p = &bc->per_part_entry[i];

		for (j = 0; j < bc->numaltpart; j++)
			if (!strncmp(p->name, keys[j], sizeof(p->name)))
				break;
		if (j == bc->numaltpart || (seen & (1U << j)) ||
		    p->primaryboot > 1)
			return -1;
		seen |= 1U << j;
		if (dest[j])
			*dest[j] = p->primaryboot;
	}
	return 0;
}

int wr_appsbl_index(const void *page)
{
	qca_smem_bootconfig_info_t bc;
	struct wr_board parsed;
	unsigned int i;

	memcpy(&bc, page, sizeof(bc));
	if (selectors(&parsed, &bc))
		return -1;
	for (i = 0; i < bc.numaltpart; i++)
		if (!strncmp(bc.per_part_entry[i].name, "0:APPSBL", 16))
			return i;
	return -1;
}

struct reset_button {
	unsigned int pin, low, debounce;
	unsigned long start;
	int pressed;
};

static int enabled(const void *fdt, int node)
{
	int len;
	const char *status = fdt_getprop(fdt, node, "status", &len);

	return !status || (len == 5 && !memcmp(status, "okay", 5)) ||
	       (len == 3 && !memcmp(status, "ok", 3));
}

static int named_gpio(const void *fdt, unsigned int id, const char *compatible,
		      const char *name, unsigned int *pin, unsigned int *low)
{
	const fdt32_t *cells;
	const char *label;
	int keys, node, controller, len;

	cells = fdt_getprop(fdt, 0, "machid", &len);
	if (!cells || len != 4 || !id || fdt32_to_cpu(*cells) != id)
		return 0;
	keys = fdt_node_offset_by_compatible(fdt, -1, compatible);
	if (keys < 0 || !enabled(fdt, keys))
		return 0;
	for (node = fdt_first_subnode(fdt, keys); node >= 0;
	     node = fdt_next_subnode(fdt, node)) {
		label = fdt_getprop(fdt, node, "label", &len);
		if (!label || len != strlen(name) + 1 || memcmp(label, name, len) ||
		    !enabled(fdt, node))
			continue;
		cells = fdt_getprop(fdt, node, "gpios", &len);
		if (!cells || len != 12)
			return 0;
		controller = fdt_node_offset_by_phandle(fdt, fdt32_to_cpu(cells[0]));
		if (controller < 0 || !enabled(fdt, controller) ||
		    fdt_node_check_compatible(fdt, controller, "qcom,ipq5018-pinctrl"))
			return 0;
		*pin = fdt32_to_cpu(cells[1]);
		*low = fdt32_to_cpu(cells[2]);
		return *pin < 47 && *low <= 1 ? node : 0;
	}
	return 0;
}

static int reset_button(const void *fdt, unsigned int id, struct reset_button *key)
{
	const fdt32_t *cells;
	int node, len;

	node = named_gpio(fdt, id, "gpio-keys", "reset", &key->pin, &key->low);
	if (!node)
		return 0;
	cells = fdt_getprop(fdt, node, "debounce-interval", &len);
	if (cells && len != 4)
		return 0;
	key->debounce = cells ? fdt32_to_cpu(*cells) : 5;
	return key->debounce <= 1000;
}

static int status_led(const void *fdt, unsigned int id, unsigned int *pin,
		      unsigned int *low)
{
	return named_gpio(fdt, id, "gpio-leds", "ezr5x:status", pin, low);
}

struct wr_led {
	enum wr_led_mode mode;
	unsigned long last;
	int on;
};

/* Return -1 when the GPIO does not need updating. */
static int led_update(struct wr_led *led, enum wr_led_mode mode, unsigned long now)
{
	if (mode != led->mode) {
		led->mode = mode;
		led->last = now;
		led->on = mode != WR_LED_OFF;
	} else if (mode > WR_LED_ON && now - led->last >= mode) {
		unsigned long steps = (now - led->last) / mode;

		led->last += steps * mode;
		led->on ^= steps & 1;
	} else {
		return -1;
	}
	return led->on;
}

static enum wr_button_state sample_button(struct reset_button *key, int level,
					  unsigned long now)
{
	if (level != !key->low) {
		key->pressed = 0;
		return WR_RELEASED;
	}
	if (!key->pressed) {
		key->start = now;
		key->pressed = 1;
	}
	return now - key->start >= key->debounce + 3000 ?
		WR_TRIGGERED : WR_HOLDING;
}

#ifndef USE_HOSTCC
DECLARE_GLOBAL_DATA_PTR;

#define UPLOAD_START CONFIG_SYS_LOAD_ADDR
#define SCRATCH_START (UPLOAD_START + (64U << 20))
#define WINDOW_END (SCRATCH_START + WR_KERNEL_CAP)

/* Fixed SMEM wire format from arch/arm/cpu/armv7/qca/common/smem.c.
 * Read a private copy to validate len before calling smem_getpart().
 */
extern unsigned smem_read_alloc_entry(smem_mem_type_t type, void *buf, int len);

struct wr_ptable {
	u32 magic[2], version, count;
	struct {
		char name[16];
		u32 start, blocks, attr;
	} entry[32];
};

static int partitions(struct wr_board *b)
{
	struct wr_ptable t;
	unsigned int i, j, start, blocks;
	const u32 block = b->block_size;

	if (smem_read_alloc_entry(SMEM_AARM_PARTITION_TABLE, &t, sizeof(t)) ||
	    t.magic[0] != 0x55ee73aa || t.magic[1] != 0xe35ebddb ||
	    t.version != 4 || t.count != ARRAY_SIZE(b->parts))
		return -1;
	for (i = 0; i < t.count; i++) {
		struct wr_partition p;
		u32 first = t.entry[i].start, n = t.entry[i].blocks;

		if (t.entry[i].attr >> 24 || !n || first > ~0U / block ||
		    n > ~0U / block - first ||
		    !memchr(t.entry[i].name, 0, sizeof(p.name)))
			return -1;
		memcpy(p.name, t.entry[i].name, sizeof(p.name));
		p.offset = first * block;
		p.size = n * block;
		if (p.offset + p.size > b->capacity)
			return -1;
		for (j = i; j && b->parts[j - 1].offset > p.offset; j--)
			b->parts[j] = b->parts[j - 1];
		b->parts[j] = p;
	}
	if (smem_getpart("rootfs", &start, &blocks) || blocks != 464 ||
	    start != (b->rootfs ? 536 : 72))
		return -1;
	b->active_offset = start * block;
	b->active_size = blocks * block;
	b->count = t.count;
	return 0;
}

int wr_snapshot(struct wr_board *b)
{
	qca_smem_bootconfig_info_t bc;
	u32 type, index, cs, block;
	const char *config;
	int len;
	u8 auth = 0xff;

	memset(b, 0, sizeof(*b));
	b->soc = get_soc_hw_version();
	b->machid = smem_get_board_platform_type();
	if (qca_scm_call(SCM_SVC_FUSE, QFPROM_IS_AUTHENTICATE_CMD,
			 &auth, sizeof(auth)) || auth) {
		puts("Recovery requires a verified non-secure boot state\n");
		return -1;
	}
	config = fdt_getprop(gd->fdt_blob, 0, "config_name", &len);
	if ((b->soc != 0x20180100 && b->soc != 0x20180101) ||
	    !b->machid || b->machid != fdtdec_get_uint(gd->fdt_blob, 0,
						      "machid", 0) ||
	    !config || len < 2 || len > sizeof(b->config_name) ||
	    memchr(config, 0, len) != config + len - 1)
		return -1;
	memcpy(b->config_name, config, len);
	/* smem_get_boot_flash silently defaults missing index and CS to 0. */
	if (smem_read_alloc_entry(SMEM_BOOT_FLASH_TYPE, &type, sizeof(type)) ||
	    smem_read_alloc_entry(SMEM_BOOT_FLASH_INDEX, &index, sizeof(index)) ||
	    smem_read_alloc_entry(SMEM_BOOT_FLASH_CHIP_SELECT, &cs, sizeof(cs)) ||
	    smem_read_alloc_entry(SMEM_BOOT_FLASH_BLOCK_SIZE, &block, sizeof(block)) ||
	    (type != SMEM_BOOT_NAND_FLASH && type != SMEM_BOOT_QSPI_NAND_FLASH) ||
	    index || cs || block != 0x20000 || !nand_info[0].name ||
	    nand_info[0].writesize != 0x800 || nand_info[0].erasesize != block)
		return -1;
	b->nand0 = 1;
	b->page_size = nand_info[0].writesize;
	b->block_size = block;
	b->capacity = nand_info[0].size;
	if (smem_read_alloc_entry(SMEM_BOOT_DUALPARTINFO, &bc, sizeof(bc)) ||
	    selectors(b, &bc) || partitions(b))
		return -1;
	/* wr_make_plan checks every alias against the physical layout. */
	b->boot_valid = 1;
	return 0;
}

static int window_ok(void)
{
	struct smem_ram_ptable ram __aligned(4);
	const void *fdt = gd->fdt_blob;
	unsigned int i;
	int found = 0;

	/* Stack grows down. Keep 1 MiB below the current frame free. */
	if (UPLOAD_START != 0x44000000 || WINDOW_END != 0x48600000 ||
	    WINDOW_END > 0x4a400000 ||
	    gd->ram_size < WINDOW_END - CONFIG_SYS_SDRAM_BASE ||
	    gd->relocaddr < WINDOW_END || mem_malloc_start < WINDOW_END ||
	    gd->start_addr_sp < WINDOW_END || (ulong)&ram < WINDOW_END + (1 << 20) ||
	    !fdt || fdt_check_header(fdt) ||
	    ((ulong)fdt < WINDOW_END &&
	     (ulong)fdt + (u64)fdt_totalsize(fdt) > UPLOAD_START))
		return 0;
	/* The supported loader DTBs have no reserved-memory subtree. */
	if (fdt_path_offset(fdt, "/reserved-memory") != -FDT_ERR_NOTFOUND ||
	    fdt_num_mem_rsv(fdt) || !smem_ram_ptable_init(&ram) ||
	    ram.len > ARRAY_SIZE(ram.parts))
		return 0;
	for (i = 0; i < ram.len; i++) {
		const struct smem_ram_ptn *p = &ram.parts[i];

		if (p->start >= WINDOW_END || !p->size ||
		    (p->start < UPLOAD_START && p->size <= UPLOAD_START - p->start))
			continue;
		if (p->category != RAM_PARTITION_SDRAM ||
		    p->type != RAM_PARTITION_SYS_MEMORY || p->start > UPLOAD_START ||
		    p->size > ~0ULL - p->start || p->size < WINDOW_END - p->start)
			return 0;
		found++;
	}
	return found == 1;
}

static int enter_recovery(void)
{
	printf("Web recovery, machid 0x%08x\n", smem_get_board_platform_type());
	if (!window_ok()) {
		puts("Recovery DDR window unavailable\n");
		return CMD_RET_FAILURE;
	}
	return wr_serve((unsigned char *)UPLOAD_START,
			(unsigned char *)SCRATCH_START) ? CMD_RET_FAILURE : 0;
}

static struct reset_button key;
static int button_enabled;

void wr_led_set(enum wr_led_mode mode)
{
	static struct wr_led led;
	static unsigned int pin, low;
	static int initialized;
	int on;

	if (!initialized) {
		struct qca_gpio_config gpio = { 0 };

		if (mode == WR_LED_OFF)
			return;
		if (!status_led(gd->fdt_blob, smem_get_board_platform_type(), &pin, &low) ||
		    (button_enabled && pin == key.pin)) {
			initialized = -1;
			return;
		}
		gpio.gpio = pin;
		gpio.drvstr = GPIO_8MA;
		gpio.pull = GPIO_NO_PULL;
		gpio.oe = GPIO_OE_DISABLE;
		gpio_tlmm_config(&gpio);
		gpio_direction_output(pin, !low);
		initialized = 1;
	}
	if (initialized < 0)
		return;
	on = led_update(&led, mode, get_timer(0));
	if (on >= 0)
		gpio_set_value(pin, on ^ low);
}

void wr_button_init(void)
{
	struct qca_gpio_config gpio = { 0 };

	key.pressed = 0;
	button_enabled = reset_button(gd->fdt_blob, smem_get_board_platform_type(), &key);
	if (!button_enabled)
		return;
	gpio.gpio = key.pin;
	gpio.pull = key.low ? GPIO_PULL_UP : GPIO_PULL_DOWN;
	gpio.drvstr = GPIO_8MA;
	gpio.oe = GPIO_OE_DISABLE;
	gpio_tlmm_config(&gpio);
	udelay(100);
}

enum wr_button_state wr_button_poll(void)
{
	enum wr_button_state state;

	if (!button_enabled)
		return WR_RELEASED;
	state = sample_button(&key, gpio_get_value(key.pin), get_timer(0));
	wr_led_set(state == WR_HOLDING ? WR_LED_FAST : WR_LED_OFF);
	if (state == WR_HOLDING)
		WATCHDOG_RESET();
	return state;
}

void wr_button_enter(void)
{
	printf("[WR][BUTTON] Reset GPIO%u held, entering recovery\n", key.pin);
#ifdef CONFIG_IPQ_ETH_INIT_DEFER
	puts("\nNet:   ");
	eth_initialize();
#endif
	enter_recovery();
}

static int do_webrecovery(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	return enter_recovery();
}

U_BOOT_CMD(webrecovery, 1, 0, do_webrecovery,
	   "start IPQ5018 web recovery", "");
#endif
