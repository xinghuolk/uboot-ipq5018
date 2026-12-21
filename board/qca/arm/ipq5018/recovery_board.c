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

#if defined(CONFIG_IPQ5018_RECOVERY_BUTTON) || defined(USE_HOSTCC)
static int reset_pin(unsigned int id, unsigned int pin)
{
	return (id == 0x08040000 && pin == 19) ||
	       (id == 0x08040004 && pin == 38);
}

static int hold(int pressed, unsigned long elapsed_ms)
{
	/* Release during debounce or the following three seconds cancels. */
	return pressed ? elapsed_ms >= 60 + 3000 : -1;
}
#endif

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
	/* wr_make_plan checks every alias. B to A remains unverified. */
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
	printf("Web recovery preview, machid 0x%08x\n", smem_get_board_platform_type());
	if (!window_ok()) {
		puts("Recovery DDR window unavailable\n");
		return CMD_RET_FAILURE;
	}
	return wr_serve((unsigned char *)UPLOAD_START,
			(unsigned char *)SCRATCH_START) ? CMD_RET_FAILURE : 0;
}

#ifdef CONFIG_IPQ5018_RECOVERY_BUTTON
int wr_button_entry(void)
{
	const void *fdt = gd->fdt_blob;
	unsigned int id = smem_get_board_platform_type();
	unsigned int pin = fdtdec_get_uint(fdt, 0, "qcom,recovery-reset-gpio", ~0U);
	ulong start;
	int state;

	if (!reset_pin(id, pin) || id != fdtdec_get_uint(fdt, 0, "machid", 0))
		return 0;
	start = get_timer(0);
	while (!(state = hold(!gpio_get_value(pin), get_timer(start)))) {
		WATCHDOG_RESET();
		udelay(1000);
	}
	if (state < 0)
		return 0;
#ifdef CONFIG_IPQ_ETH_INIT_DEFER
	puts("\nNet:   ");
	eth_initialize();
#endif
	enter_recovery();
	return 1;
}
#endif

static int do_webrecovery(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	return enter_recovery();
}

U_BOOT_CMD(webrecovery, 1, 0, do_webrecovery,
	   "start read-only IPQ5018 recovery preview", "");
#endif
