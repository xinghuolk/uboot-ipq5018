/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef QPIC_ERASE_STATUS_H
#define QPIC_ERASE_STATUS_H

/* NAND_FLASH_ERR omits the program/erase operation result. */
static inline int qpic_erase_result(unsigned int raw)
{
	return (raw & PROG_ERASE_OP_RESULT) ? -EIO : 0;
}

#endif
