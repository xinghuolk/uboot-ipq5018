// SPDX-License-Identifier: GPL-2.0+
#ifndef USE_HOSTCC
#include <common.h>
#include <command.h>
#include <console.h>
#include <malloc.h>
#include <asm/arch-qca-common/smem.h>
#endif
#include <wr_board.h>
#include <wr_flash.h>

#define PAGE  0x800
#define BLOCK 0x20000

/* Both records must agree before any erase. Only touch their first blocks. */
static int slot_run(const struct wr_board *board, const struct wr_io *io,
		    unsigned char *buf, int target, int (*approve)(void))
{
	qca_smem_bootconfig_info_t bc;
	unsigned char *page = buf + BLOCK;
	unsigned int i, off, next, used = 0, length;
	int index, copy;

	if (target < -1 || target > 1 || wr_board_index(board) < 0) {
		puts("Unsupported NAND partition layout\n");
		return -1;
	}
	printf("Running APPSBL=%c rootfs=%c\n", 'A' + board->appsbl,
	       'A' + board->rootfs);
	for (copy = 0; copy < 2; copy++) {
		off = board->parts[2 + copy].offset;
		if (io->probe(off) || io->read(off, buf, BLOCK) ||
		    (index = wr_appsbl_index(buf)) < 0) {
			printf("Invalid or unreadable BOOTCONFIG at 0x%x\n", off);
			return -1;
		}
		memcpy(&bc, buf, sizeof(bc));
		next = bc.per_part_entry[index].primaryboot;
		printf("%s age=%u APPSBL=%c\n", board->parts[2 + copy].name,
		       bc.age, 'A' + next);
		if (copy && memcmp(page, buf, PAGE)) {
			puts("BOOTCONFIG copies disagree. No changes.\n");
			return -1;
		}
		memcpy(page, buf, PAGE);
		/* Linux writes one page. Factory images may pad to 64 KiB. */
		length = buf[PAGE] == 0 ? 65536 : PAGE;
		if (copy && length != used) {
			puts("BOOTCONFIG padding differs\n");
			return -1;
		}
		used = length;
		for (i = PAGE; i < BLOCK; i++)
			if (buf[i] != (i < used ? 0 : 0xff)) {
				puts("Unexpected BOOTCONFIG data\n");
				return -1;
			}
	}
	printf("Next APPSBL=%c\n", 'A' + next);
	if (target < 0 || target == next)
		return 0;
	if (bc.age == ~0U) {
		puts("BOOTCONFIG age overflow\n");
		return -1;
	}
	off = board->parts[11 + target].offset;
	if (io->probe(off) || io->read(off, buf, PAGE) ||
	    !wr_appsbl_header(buf, board->parts[11 + target].size)) {
		printf("Cannot validate APPSBL header at 0x%x\n", off);
		return -1;
	}
	printf("Set next APPSBL to %c (0x%x), leave rootfs unchanged. Write both BOOTCONFIG copies? [y/N] ",
	       'A' + target, off);
	if (!approve()) {
		puts("Cancelled\n");
		return -1;
	}
	bc.age++;
	bc.per_part_entry[index].primaryboot = target;
	memcpy(page, &bc, sizeof(bc));
	memset(page + PAGE, 0, used - PAGE);
	for (copy = 1; copy >= 0; copy--) {
		off = board->parts[2 + copy].offset;
		if (io->probe(off) || io->erase(off) ||
		    io->write(off, page, used) || io->read(off, buf, used) ||
		    memcmp(page, buf, used)) {
			printf("Update failed at 0x%x. Selection may have changed. Do not reset.\n", off);
			return -1;
		}
		printf("%s verified, age=%u\n", board->parts[2 + copy].name, bc.age);
	}
	printf("Next APPSBL=%c. Run reset when ready.\n", 'A' + target);
	return 0;
}

#ifndef USE_HOSTCC
extern const struct wr_io slot_io;

static int do_bootslot(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	struct wr_board board;
	unsigned char *buf;
	int target, ret;

	if (argc == 2 && !strcmp(argv[1], "show"))
		target = -1;
	else if (argc == 3 && !strcmp(argv[1], "uboot") &&
		 (!strcmp(argv[2], "a") || !strcmp(argv[2], "b")))
		target = argv[2][0] - 'a';
	else
		return CMD_RET_USAGE;
	if (wr_snapshot(&board)) {
		puts("Cannot verify board or SMEM boot state\n");
		return CMD_RET_FAILURE;
	}
	buf = memalign(PAGE, BLOCK + 65536);
	if (!buf)
		return CMD_RET_FAILURE;
	ret = slot_run(&board, &slot_io, buf, target, confirm_yesno);
	free(buf);
	return ret ? CMD_RET_FAILURE : 0;
}

U_BOOT_CMD(bootslot, 3, 0, do_bootslot,
	   "show or change next IPQ5018 U-Boot slot",
	   "show\nbootslot uboot a|b - confirm persistent APPSBL selection");
#endif
