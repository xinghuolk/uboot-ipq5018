/* SPDX-License-Identifier: GPL-2.0+ */
#ifdef USE_HOSTCC
#include <string.h>
#include "fdt_host.h"
#else
#include <common.h>
#include <libfdt.h>
#endif
#include <ipq_webrecovery.h>
#include <u-boot/crc.h>

unsigned int wr_crc32(const unsigned char *data, size_t len)
{
	unsigned int sum = 0;

	while (len) {
		size_t n = len > 65536 ? 65536 : len;

		sum = crc32(sum, data, n);
		len -= n;
		data += n;
		WR_SERVICE();
	}
	return sum;
}

static unsigned int word(const unsigned char *p)
{
	return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static int fits(size_t off, size_t len, size_t end)
{
	return off <= end && len <= end - off;
}

/* Check the extent of each token before using this tree's libfdt readers.
 * FITs have shallow nodes, short names and properties before children.
 * Consequently one set of property names suffices at any depth.
 */
static int structure(const unsigned char *p, size_t end,
		     const char *strings, size_t size)
{
	const char *props[32], *name;
	unsigned int depth = 0, nodes = 0, np = 0, i, tag, off, len;
	size_t pos = 0;
	int properties = 0;

	while (fits(pos, 4, end)) {
		tag = word(p + pos);
		pos += 4;
		switch (tag) {
		case FDT_BEGIN_NODE:
			if (++nodes > 1024 || ++depth > 8)
				return -1;
			len = strnlen((const char *)p + pos, end - pos);
			if (len == end - pos || len > 127 ||
			    (depth == 1 ? (nodes != 1 || len) : !len))
				return -1;
			pos = (pos + len + 4) & ~3U;
			properties = 1;
			np = 0;
			break;
		case FDT_PROP:
			if (!properties || np == 32 || !fits(pos, 8, end))
				return -1;
			len = word(p + pos);
			off = word(p + pos + 4);
			pos += 8;
			if (!fits(pos, len, end) || off >= size)
				return -1;
			name = strings + off;
			if (!*name || strnlen(name, size - off) > 127 ||
			    !strcmp(name, "data-offset") ||
			    !strcmp(name, "data-position") ||
			    !strcmp(name, "data-size"))
				return -1;
			for (i = 0; i < np; i++)
				if (!strcmp(name, props[i]))
					return -1;
			props[np++] = name;
			pos = (pos + len + 3) & ~3U;
			break;
		case FDT_END_NODE:
			if (!depth)
				return -1;
			--depth;
			properties = 0;
			break;
		case FDT_END:
			return nodes && !depth && pos == end ? 0 : -1;
		default:
			return -1;
		}
	}
	return -1;
}

int wr_check_fdt(struct wr_view file)
{
	const unsigned char *p = file.data;
	unsigned int rsv, tree, names, names_len, tree_len;

	if (!p || ((unsigned long)p & 3) || file.len < 40 ||
	    file.len > (64U << 20) || word(p) != FDT_MAGIC ||
	    word(p + 4) != file.len || word(p + 20) != 17 ||
	    word(p + 24) != 16)
		return -1;
	tree = word(p + 8);
	names = word(p + 12);
	rsv = word(p + 16);
	names_len = word(p + 32);
	tree_len = word(p + 36);
	if (rsv < 40 || (rsv & 7) || (tree & 3) ||
	    !fits(names, names_len, file.len) || !names_len ||
	    p[names + names_len - 1] || !fits(tree, tree_len, names))
		return -1;
	do {
		if (!fits(rsv, 16, tree))
			return -1;
		rsv += 16;
	} while (word(p + rsv - 16) || word(p + rsv - 12) ||
		 word(p + rsv - 8) || word(p + rsv - 4));

	return structure(p + tree, tree_len, (const char *)p + names, names_len);
}

/* pack_hk suffixes are stable digests of filenames, not payload hashes. */
static const struct {
	const char *name, *description;
	size_t offset;
} roles[] = {
#define ROLE(field, node, desc) { node, desc, offsetof(struct wr_image, field) }
	ROLE(script, "script", "flash.scr"),
	ROLE(ubi, "ubi-4049e62fbbe3d07598c224c9fe02ea661d241624",
	     "openwrt-ipq-ipq50xx-ubi-root.img"),
	ROLE(sbl1, "sbl1-73fb8022f5abb040c722a5d4674591b6463cfa1a",
	     "sbl1_nand.mbn.padded"),
	ROLE(mibib, "mibib-9735d5fe1279a5f6ff7ce35697001e4b63a7479a",
	     "nand-system-partition-ipq5018.bin"),
	ROLE(bootconfig, "bootconfig-f1050e638265203cd2a74f220c37aeaa88edfc7e",
	     "bootconfig.bin"),
	ROLE(bootconfig1, "bootconfig1-f1050e638265203cd2a74f220c37aeaa88edfc7e",
	     "bootconfig.bin"),
	ROLE(tz, "tz-7fb7fc3700e39853414a46c5956c80067bd3af08", "tz.mbn.padded"),
	ROLE(devcfg, "devcfg-6b7479a141ff6e98f3a688383da353b19493bb6a",
	     "devcfg.mbn.padded"),
	ROLE(ddr[0], "ddr-AP-MP03.3_256M16_DDR3-dcb3907bf9b05463301c546722089086a49cde27",
	     "cdt-AP-MP03.3_256M16_DDR3_LM512.bin.padded"),
	ROLE(ddr[1], "ddr-AP-MP02.1_128M16_DDR3-9e85d2f91e3189329e9755bd015f54a3a2ea2fa6",
	     "cdt-AP-MP02.1_128M16_DDR3_LM512.bin.padded"),
	ROLE(ddr[2], "ddr-AP-MP02.1-C3_128M16_DDR3-522a4722149b6c419344150d3b130f49958c0c07",
	     "cdt-AP-MP02.1-C3_128M16_DDR3_LM512.bin.padded"),
	ROLE(ddr[3], "ddr-AP-MP03.5-C1_512M16_DDR3-6a5ac8cc3d2e681c2b9cee08ac663122a0b11275",
	     "cdt-AP-MP03.5-C1_512M16_DDR3_LM512.bin.padded"),
	ROLE(uboot, "u-boot-c374622ee9710141053bfc74036a27db4964ab39",
	     "openwrt-ipq5018-u-boot.mbn.padded"),
#undef ROLE
};

static int matches(const void *f, int node, const char *key, const char *want)
{
	int len;
	const void *p = fdt_getprop(f, node, key, &len);

	return p && len == (int)strlen(want) + 1 && !memcmp(p, want, len);
}

static int prop_count(const void *f, int node)
{
	int n = 0, off;

	for (off = fdt_first_property_offset(f, node); off >= 0;
	     off = fdt_next_property_offset(f, off))
		n++;
	return n;
}

static int only_child(const void *f, int node, const char *name)
{
	int child = fdt_first_subnode(f, node);

	if (child < 0 || strcmp(fdt_get_name(f, child, NULL), name) ||
	    fdt_next_subnode(f, child) != -FDT_ERR_NOTFOUND)
		return -1;
	return child;
}

static int read_role(const void *f, int node, struct wr_image *im)
{
	const char *name = fdt_get_name(f, node, NULL);
	const unsigned char *value;
	struct wr_view *v;
	int hash, len;
	unsigned int i;

	for (i = 0; i < sizeof(roles) / sizeof(roles[0]); i++)
		if (!strcmp(name, roles[i].name))
			break;
	if (i == sizeof(roles) / sizeof(roles[0]))
		return -1;
	v = (struct wr_view *)((unsigned char *)im + roles[i].offset);
	if (v->data || prop_count(f, node) != 5 ||
	    !matches(f, node, "description", roles[i].description) ||
	    !matches(f, node, "type", v == &im->script ? "script" : "firmware") ||
	    !matches(f, node, "arch", "arm") ||
	    !matches(f, node, "compression", "none"))
		return -1;

	hash = only_child(f, node, "hash@1");
	if (hash < 0 || fdt_first_subnode(f, hash) != -FDT_ERR_NOTFOUND ||
	    prop_count(f, hash) != 2 || !matches(f, hash, "algo", "crc32"))
		return -1;
	value = fdt_getprop(f, hash, "value", &len);
	if (!value || len != 4)
		return -1;
	v->data = fdt_getprop(f, node, "data", &len);
	if (!v->data || len <= 0 ||
	    wr_crc32(v->data, len) != word(value))
		return -1;
	v->len = len;
	im->count++;
	return 0;
}

int wr_parse_fit(struct wr_view file, struct wr_image *out)
{
	struct wr_image im = { 0 };
	const void *f = file.data;
	int images, n, len;
	size_t pos;

	if (!out || wr_check_fdt(file) ||
	    !matches(f, 0, "description", "Flashing nand 800 20000") ||
	    prop_count(f, 0) != 2 || !fdt_getprop(f, 0, "timestamp", &len) ||
	    len != 4)
		return -1;
	for (pos = fdt_off_dt_strings(f) + fdt_size_dt_strings(f);
	     pos < file.len; pos++)
		if (file.data[pos])
			return -1;
	images = only_child(f, 0, "images");
	if (images < 0 || prop_count(f, images))
		return -1;
	for (n = fdt_first_subnode(f, images); n >= 0; n = fdt_next_subnode(f, n))
		if (read_role(f, n, &im))
			return -1;
	if (n != -FDT_ERR_NOTFOUND || !im.script.data || !im.ubi.data ||
	    (im.count != 2 && im.count != sizeof(roles) / sizeof(roles[0])))
		return -1;
	im.kind = im.count == 2 ? WR_APPS : WR_SINGLE;
	*out = im;
	return 0;
}
