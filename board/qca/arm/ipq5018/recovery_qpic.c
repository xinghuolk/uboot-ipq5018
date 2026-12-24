/* SPDX-License-Identifier: GPL-2.0+ */
#include <common.h>
#include <nand.h>
#include <wr_flash.h>

static int probe(unsigned long long off)
{
	struct mtd_info *mtd = &nand_info[0];

	/* mtd_block_isbad otherwise silently succeeds without a driver. */
	if (!mtd->_block_isbad || mtd->writesize != 2048 ||
	    mtd->erasesize != 131072 || off % 131072)
		return -EIO;
	return mtd_block_isbad(mtd, off);
}

static int erase_block(unsigned long long off)
{
	struct mtd_info *mtd = &nand_info[0];
	struct erase_info req = { 0 };

	req.mtd = mtd;
	req.addr = off;
	req.len = mtd->erasesize;
	if (mtd_erase(mtd, &req) || req.fail_addr != MTD_FAIL_ADDR_UNKNOWN)
		return -EIO;
	return 0;
}

static int write_pages(unsigned long long off, const void *buf, size_t len)
{
	unsigned long start = (unsigned long)buf;
	size_t actual = len;

	flush_dcache_range(start, start + len);
	if (nand_write(&nand_info[0], off, &actual, (unsigned char *)buf) ||
	    actual != len)
		return -EIO;
	return 0;
}

static int read_pages(unsigned long long off, void *buf, size_t len)
{
	unsigned long start = (unsigned long)buf;
	size_t actual = len;
	int ret;

	/* The dedicated page-aligned buffer owns every cache line. QPIC
	 * performs post-DMA cache maintenance before erased-page fixups.
	 */
	invalidate_dcache_range(start, start + len);
	ret = nand_read(&nand_info[0], off, &actual, buf);
	return ret || actual != len ? -EIO : 0;
}

/* Serial bootslot has a separate backend. Keep HTTP callbacks gated. */
const struct wr_io slot_io = {
	.probe = probe, .erase = erase_block, .write = write_pages, .read = read_pages,
};

const struct wr_io wr_qpic_io = {
	.probe = probe,
#ifdef CONFIG_IPQ5018_RECOVERY_WRITE
	.erase = erase_block,
	.write = write_pages,
	.read = read_pages,
#endif
};
