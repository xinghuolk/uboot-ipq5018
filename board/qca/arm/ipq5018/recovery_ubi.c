/* SPDX-License-Identifier: GPL-2.0+ */
/* Validate a fresh QSDK ubinize image in memory without attaching MTD. */
#ifdef USE_HOSTCC
#include <string.h>
#include "fdt_host.h"
#else
#include <common.h>
#include <libfdt.h>
#endif
#include <u-boot/crc.h>
#include <wr_ubi.h>

#define PEB 0x20000U
#define VID 0x800
#define DATA 0x1000
#define LEB (PEB - DATA)
#define LAYOUT 0x7fffefff
#define RECORD 172
#define RECORDS 128
#define MAX_BLOCKS 464

static unsigned int be(const unsigned char *p)
{
	return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static int valid_crc(const unsigned char *p, size_t len, const unsigned char *crc)
{
	return crc32_no_comp(~0U, p, len) == be(crc);
}

static const char *string_prop(const void *fit, int node, const char *name)
{
	int len;
	const char *v = fdt_getprop(fit, node, name, &len);

	if (!v || len <= 1 || v[len - 1] || memchr(v, 0, len - 1))
		return NULL;
	return v;
}

/* Reject duplicate names and ambiguous unit-address matches. */
static int unique_child(const void *fit, int parent, const char *name)
{
	int node, found = -1;
	size_t len = strlen(name);

	fdt_for_each_subnode(fit, node, parent) {
		const char *n = fdt_get_name(fit, node, NULL);

		if (strncmp(n, name, len))
			continue;
		if (n[len] == '@' && !strchr(name, '@'))
			return -1;
		if (n[len])
			continue;
		if (found >= 0)
			return -1;
		found = node;
	}
	return node == -FDT_ERR_NOTFOUND ? found : -1;
}

static int check_inner(struct wr_view fit, const char *config)
{
	const void *p = fit.data;
	const char *roles[] = { "kernel", "fdt" };
	const char *types[] = { "kernel", "flat_dt" };
	const char *ref, *type, *arch;
	int cfg, images, node, len, i;

	if (wr_check_fdt(fit))
		return -1;
	cfg = unique_child(p, 0, "configurations");
	images = unique_child(p, 0, "images");
	if (cfg < 0 || images < 0)
		return -1;
	cfg = unique_child(p, cfg, config);
	if (cfg < 0)
		return -1;
	for (i = 0; i < 2; ++i) {
		ref = string_prop(p, cfg, roles[i]);
		if (!ref)
			return -1;
		node = unique_child(p, images, ref);
		if (node < 0)
			return -1;
		type = string_prop(p, node, "type");
		arch = string_prop(p, node, "arch");
		if (!type || strcmp(type, types[i]) || !arch || strcmp(arch, "arm") ||
		    !fdt_getprop(p, node, "data", &len) || len <= 0)
			return -1;
	}
	return 0;
}

static int check_table(const unsigned char *table, const unsigned int *counts)
{
	static const char * const names[] = {
		"kernel", "wifi_fw", "bt_fw", "ubi_rootfs", "rootfs_data"
	};
	/* Two layout blocks and one each for wear leveling and EBA. */
	unsigned int i, n, reserved = 4;
	static const unsigned char empty[RECORD - 4];
	const unsigned char *r;

	for (i = 0; i < RECORDS; ++i) {
		r = table + i * RECORD;
		n = be(r);
		if (!valid_crc(r, RECORD - 4, r + RECORD - 4))
			return -1;
		if (i >= 5) {
			if (memcmp(r, empty, sizeof(empty)))
				return -1;
			continue;
		}
		if (!n || n > MAX_BLOCKS - reserved || n < counts[i] ||
		    be(r + 4) != 1 || be(r + 8) || r[13] || r[144] != (i == 4) ||
		    (i == 3 && n != counts[i]) || (i == 4 && counts[i]) ||
		    (i < 4 && !counts[i]) || r[12] != (i < 3 ? 2 : 1) ||
		    r[14] || r[15] != strlen(names[i]) ||
		    memcmp(r + 16, names[i], r[15] + 1))
			return -1;
		reserved += n;
	}
	return reserved;
}

int wr_check_ubi_space(struct wr_view ubi, const char *config,
		       unsigned char *scratch, size_t capacity,
		       unsigned int *minimum)
{
	const unsigned char *p, *v, *table[2] = { NULL, NULL };
	unsigned char seen[5][MAX_BLOCKS / 8] = {{0}};
	unsigned int counts[5] = {0}, used[3] = {0};
	unsigned int off, id, lnum, size, blocks, max[5] = {0}, i;
	int required;
	struct wr_view kernel = { scratch, 0 };

	if (!ubi.data || !config || !scratch || !ubi.len ||
	    ubi.len > MAX_BLOCKS * PEB || ubi.len % PEB)
		return -1;
	if (capacity > WR_KERNEL_CAP)
		capacity = WR_KERNEL_CAP;
	for (off = 0; off < ubi.len; off += PEB) {
		WR_SERVICE();
		p = ubi.data + off;
		v = p + VID;
		if (be(p) != 0x55424923 || p[4] != 1 || be(p + 16) != VID ||
		    be(p + 8) || be(p + 12) > 0x7fffffffU ||
		    be(p + 20) != DATA || be(p + 24) != be(ubi.data + 24) ||
		    !valid_crc(p, 60, p + 60) || be(v) != 0x55424921 ||
		    v[4] != 1 || !valid_crc(v, 60, v + 60))
			return -1;
		id = be(v + 8);
		lnum = be(v + 12);
		if (v[6] || v[7] != (id == LAYOUT ? 5 : 0) || be(v + 28) ||
		    (v[5] == 1 && (be(v + 20) || be(v + 24) || be(v + 32))))
			return -1;
		if (id == LAYOUT) {
			if (lnum > 1 || table[lnum] || v[5] != 1)
				return -1;
			table[lnum] = p + DATA;
			continue;
		}
		if (id >= 5 || lnum >= MAX_BLOCKS || v[5] != (id < 3 ? 2 : 1) ||
		    (seen[id][lnum / 8] & (1U << (lnum % 8))))
			return -1;
		seen[id][lnum / 8] |= 1U << (lnum % 8);
		counts[id]++;
		if (lnum + 1 > max[id])
			max[id] = lnum + 1;
		if (id >= 3)
			continue;
		size = be(v + 20);
		blocks = be(v + 24);
		if (lnum >= blocks || blocks > MAX_BLOCKS || !size || size > LEB ||
		    (lnum + 1 < blocks && size != LEB) ||
		    (used[id] && used[id] != blocks) ||
		    !valid_crc(p + DATA, size, v + 32))
			return -1;
		used[id] = blocks;
		if (id == 0) {
			if (lnum * LEB + size > capacity)
				return -1;
			memcpy(scratch + lnum * LEB, p + DATA, size);
			kernel.len += size;
		}
	}
	for (i = 0; i < 5; ++i)
		if (counts[i] != max[i] || (i < 3 && counts[i] != used[i]))
			return -1;
	if (!table[0] || !table[1] ||
	    memcmp(table[0], table[1], RECORDS * RECORD))
		return -1;
	required = check_table(table[0], counts);
	if (required < 0 || check_inner(kernel, config))
		return -1;
	if (minimum)
		*minimum = required;
	return 0;
}

int wr_check_ubi(struct wr_view ubi, const char *config,
		 unsigned char *scratch, size_t capacity)
{
	return wr_check_ubi_space(ubi, config, scratch, capacity, NULL);
}
