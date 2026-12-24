/* SPDX-License-Identifier: GPL-2.0+ */
#ifdef USE_HOSTCC
#include <string.h>
#else
#include <common.h>
#endif
#include <wr_plan.h>

#define PAGE_BYTES 0x800
#define BLOCK_BYTES 0x20000
enum {
	SBL1, MIBIB, BOOT0, BOOT1, QSEE, QSEE_ALT, DEVCFG, DEVCFG_ALT,
	CDT, CDT_ALT, ENV_PART, APPSBL, APPSBL_ALT, ART, TRAINING,
	ROOT_A, ROOT_B, PART_COUNT
};

/* Immutable NAND layout in erase blocks. The last column is reserved KiB
 * included in the physical length by the MIBIB user partition table.
 */
static const struct {
	char name[16];
	unsigned int start, blocks, reserve;
} layout[] = {
	{ "0:SBL1", 0, 4, 256 }, { "0:MIBIB", 4, 4, 256 },
	{ "0:BOOTCONFIG", 8, 2, 128 }, { "0:BOOTCONFIG1", 10, 2, 128 },
	{ "0:QSEE", 12, 8, 512 }, { "0:QSEE_1", 20, 8, 512 },
	{ "0:DEVCFG", 28, 2, 128 }, { "0:DEVCFG_1", 30, 2, 128 },
	{ "0:CDT", 32, 2, 128 }, { "0:CDT_1", 34, 2, 128 },
	{ "0:APPSBLENV", 36, 4, 256 },
	{ "0:APPSBL", 40, 10, 256 }, { "0:APPSBL_1", 50, 10, 256 },
	{ "0:ART", 60, 8, 512 }, { "0:TRAINING", 68, 4, 256 },
	{ "rootfs", 72, 464, 256 }, { "rootfs_1", 536, 464, 256 },
};

static const struct {
	unsigned int id;
	const char *config;
	unsigned int rows, mb;
} machines[] = {
	{ 0x08040002, "config@mp03.3", 15, 512 },
	{ 0x08040000, "config@mp02.1", 14, 256 },
	{ 0x08040200, NULL, 14, 256 }, /* No verified C3 configuration */
	{ 0x08040004, "config@mp03.5-c1", 14, 512 },
};

int wr_board_index(const struct wr_board *b)
{
	unsigned int i, j;
	unsigned int alias[PART_COUNT];
	const unsigned int base[] = { QSEE, DEVCFG, CDT, APPSBL, ROOT_A };
	const unsigned int slot[] = {
		b->qsee, b->devcfg, b->cdt, b->appsbl, b->rootfs
	};

	if ((b->soc != 0x20180100 && b->soc != 0x20180101) ||
	    b->nand0 != 1 || b->page_size != PAGE_BYTES ||
	    b->block_size != BLOCK_BYTES || b->capacity % BLOCK_BYTES ||
	    b->count != PART_COUNT || b->boot_valid != 1)
		return -1;
	for (i = 0; i < PART_COUNT; i++)
		alias[i] = i;
	for (i = 0; i < sizeof(base) / sizeof(base[0]); i++) {
		if (slot[i] > 1)
			return -1;
		j = base[i];
		alias[j] = j + slot[i];
		alias[j + 1] = j + 1 - slot[i];
	}
	for (i = 0; i < PART_COUNT; i++) {
		const struct wr_partition *p = &b->parts[i];

		if (strncmp(p->name, layout[alias[i]].name, sizeof(p->name)) ||
		    p->offset != layout[i].start * BLOCK_BYTES ||
		    p->size != layout[i].blocks * BLOCK_BYTES ||
		    (unsigned long long)p->offset + p->size > b->capacity)
			return -1;
	}
	j = alias[ROOT_A];
	if (b->active_offset != b->parts[j].offset ||
	    b->active_size != b->parts[j].size)
		return -1;
	for (i = 0; i < 4; i++)
		if (machines[i].id == b->machid && machines[i].config &&
		    !strncmp(b->config_name, machines[i].config,
			     sizeof(b->config_name)))
			return i;
	return -1;
}

static unsigned int get16(const unsigned char *p)
{
	return p[0] | p[1] << 8;
}

static unsigned int get32(const unsigned char *p)
{
	return get16(p) | get16(p + 2) << 16;
}

static unsigned long long field(const unsigned char *p, int wide)
{
	return get32(p) | (wide ? (unsigned long long)get32(p + 4) << 32 : 0);
}

static int filled(const unsigned char *p, size_t n, unsigned char value)
{
	while (n--)
		if (*p++ != value)
			return 0;
	return 1;
}

static int table_padding(const unsigned char *page)
{
	const unsigned int used = 16 + PART_COUNT * 28;
	const unsigned int end = 16 + 32 * 28;

	return filled(page + used, end - used, 0) &&
	       filled(page + end, PAGE_BYTES - end, 0xff);
}

/* Only this exact pair of v4 layouts and ages is supported. All bytes
 * covered by each vendor checksum, including padding, are fixed here.
 */
static int mibib_copy(const unsigned char *p, unsigned int age)
{
	const unsigned char *sys = p + PAGE_BYTES, *user = sys + PAGE_BYTES;
	const unsigned char *crc = user + PAGE_BYTES;
	unsigned int i;

	if (get32(p) != 0xfe569fac || get32(p + 4) != 0xcd7f127a ||
	    get32(p + 8) != 4 || get32(p + 12) != age ||
	    get32(sys) != 0x55ee73aa || get32(sys + 4) != 0xe35ebddb ||
	    get32(sys + 8) != 4 || get32(sys + 12) != PART_COUNT ||
	    get32(user) != 0xaa7d1b9a || get32(user + 4) != 0x1f7d48bc ||
	    get32(user + 8) != 4 || get32(user + 12) != PART_COUNT ||
	    get32(crc) != 0x9d41bea1 || get32(crc + 4) != 0xf1ded2ea ||
	    get32(crc + 8) != 1 ||
	    get32(crc + 12) != (age ? 0x69a67774 : 0xc45017e9) ||
	    !filled(p + 16, PAGE_BYTES - 16, 0xff) ||
	    !table_padding(sys) || !table_padding(user) ||
	    !filled(crc + 16, BLOCK_BYTES - 3 * PAGE_BYTES - 16, 0xff))
		return -1;
	sys += 16;
	user += 16;
	for (i = 0; i < PART_COUNT; i++, sys += 28, user += 28)
		if (memcmp(sys, layout[i].name, 16) ||
		    get32(sys + 16) != layout[i].start ||
		    get32(sys + 20) != layout[i].blocks ||
		    get32(sys + 24) != 0xffff ||
		    memcmp(user, layout[i].name, 16) ||
		    get32(user + 16) != 128 * layout[i].blocks - layout[i].reserve ||
		    get32(user + 20) != layout[i].reserve ||
		    get32(user + 24) != 0xff00ffff)
			return -1;
	return 0;
}

static int boot_pair(struct wr_view a, struct wr_view b)
{
	static const char names[][16] = {
		"0:QSEE", "0:DEVCFG", "0:CDT", "0:APPSBL",
		"0:HLOS", "rootfs", "0:WIFIFW", "0:BTFW"
	};
	const unsigned char *p = a.data;
	unsigned int i;

	if (a.len != 65536 || b.len != a.len || memcmp(p, b.data, a.len) ||
	    get32(p) != 0xa3a2a1a0 || get32(p + 4) != 1 ||
	    get32(p + 8) != 8 || get32(p + 332) != 0xb3b2b1b0)
		return -1;
	p += 12;
	for (i = 0; i < 8; i++, p += 20)
		if (memcmp(p, names[i], 16) || get32(p + 16))
			return -1;
	for (; p < a.data + 332; p++)
		if (*p)
			return -1;
	return 0;
}

static int valid_elf(const unsigned char *p, size_t len, int wide)
{
	unsigned int hdr = wide ? 64 : 52, stride = wide ? 56 : 32;
	unsigned int count, i, loads = 0;
	unsigned long long pos, off, size;

	if (len < hdr || memcmp(p, "\177ELF", 4) || p[4] != 1 + wide ||
	    p[5] != 1 || p[6] != 1 || get32(p + 20) != 1 ||
	    (get16(p + 16) != 2 && get16(p + 16) != 3) ||
	    get16(p + 18) != (wide ? 183 : 40) ||
	    get16(p + hdr - 12) != hdr || get16(p + hdr - 10) != stride)
		return 0;
	pos = field(p + (wide ? 32 : 28), wide);
	count = get16(p + hdr - 8);
	if (pos < hdr || pos > len || count * stride > len - pos)
		return 0;
	for (i = 0; i < count; i++, pos += stride) {
		const unsigned char *ph = p + pos;

		off = field(ph + (wide ? 8 : 4), wide);
		size = field(ph + (wide ? 32 : 16), wide);
		if (off > len || size > len - off)
			return 0;
		if (get32(ph) == 1 && size) {
			if (size > field(ph + (wide ? 40 : 20), wide))
				return 0;
			loads++;
		}
	}
	return loads != 0;
}

/* Only the first page is resident. Bound all program headers to that page. */
int wr_appsbl_header(const unsigned char *p, size_t capacity)
{
	unsigned int pos = get32(p + 28);

	return pos <= PAGE_BYTES && get16(p + 44) <= (PAGE_BYTES - pos) / 32 &&
	       get32(p + 24) == 0x4a920000 && valid_elf(p, capacity, 0);
}

static int valid_sbl(struct wr_view v)
{
	unsigned int i;

	if (v.len <= 5 * PAGE_BYTES)
		return 0;
	for (i = 0; i < 4; i++) {
		const unsigned char *p = v.data + i * PAGE_BYTES;

		if (get32(p) != 0x844bdcd1 || get32(p + 4) != 0x73d71034 ||
		    get32(p + 8) != 0x7d0b435a)
			return 0;
	}
	return valid_elf(v.data + 5 * PAGE_BYTES, v.len - 5 * PAGE_BYTES, 0);
}

static int valid_cdt(struct wr_view v, unsigned int idx)
{
	const unsigned char *p = v.data;
	unsigned int i, off = 26, id;
	static const unsigned int lengths[] = { 5, 512, 4 };

	if (!p || v.len != PAGE_BYTES || memcmp(p, "CDT\0", 4) ||
	    get16(p + 4) != 2)
		return 0;
	for (i = 0; i < 3; i++) {
		const unsigned char *entry = p + 14 + 4 * i;

		if (get16(entry) != off || get16(entry + 2) != lengths[i])
			return 0;
		off += lengths[i];
	}
	p += get16(p + 14);
	id = (unsigned int)p[1] << 24 | p[2] << 16 | p[3] << 8 | p[4];
	if (p[0] != 2 || id != machines[idx].id)
		return 0;
	p = v.data + get16(v.data + 18);
	if (get32(p) != 3 || get32(p + 4) != 0x44445200 ||
	    get32(p + 16) != 232)
		return 0;
	for (i = 0; i < 2; i++, p += 232)
		if (get32(p + 56) != machines[idx].rows ||
		    get32(p + 68) != 16 || get32(p + 92) != machines[idx].mb)
			return 0;
	return 1;
}

static int append(struct wr_plan *plan, unsigned int idx, struct wr_view v)
{
	struct wr_item *it = &plan->items[plan->count];

	it->name = layout[idx].name;
	it->offset = layout[idx].start * BLOCK_BYTES;
	it->size = layout[idx].blocks * BLOCK_BYTES;
	if (!v.data || !v.len || v.len > it->size || v.len % PAGE_BYTES)
		return -1;
	it->data = v;
	plan->count++;
	return 0;
}

int wr_make_plan(const struct wr_image *im, const struct wr_board *b,
		 struct wr_plan *out)
{
	struct wr_plan p = { 0 };
	int idx, i;

	if (!out)
		return -1;
	out->count = 0;
	/* Apps follows the active rootfs. Both Single boot records select A. */
	if (!im || !b || (idx = wr_board_index(b)) < 0 ||
	    im->ubi.len % BLOCK_BYTES ||
	    append(&p, im->kind == WR_APPS ? ROOT_A + b->rootfs : ROOT_A,
		   im->ubi))
		return -1;
	if (im->kind == WR_APPS && im->count == 2) {
		*out = p;
		return 0;
	}
	if (im->kind != WR_SINGLE || im->count != 13 ||
	    append(&p, QSEE, im->tz) || append(&p, DEVCFG, im->devcfg) ||
	    append(&p, CDT, im->ddr[idx]) || append(&p, APPSBL, im->uboot) ||
	    append(&p, MIBIB, im->mibib) || append(&p, SBL1, im->sbl1) ||
	    append(&p, BOOT1, im->bootconfig1) || append(&p, BOOT0, im->bootconfig))
		return -1;
	for (i = 0; i < 4; i++)
		if (!valid_cdt(im->ddr[i], i))
			return -1;
	if (im->mibib.len != 2 * BLOCK_BYTES ||
	    mibib_copy(im->mibib.data, 0) ||
	    mibib_copy(im->mibib.data + BLOCK_BYTES, 1) ||
	    boot_pair(im->bootconfig, im->bootconfig1) || !valid_sbl(im->sbl1) ||
	    !valid_elf(im->tz.data, im->tz.len, 1) ||
	    !valid_elf(im->devcfg.data, im->devcfg.len, 1) ||
	    !valid_elf(im->uboot.data, im->uboot.len, 0))
		return -1;
	*out = p;
	return 0;
}
