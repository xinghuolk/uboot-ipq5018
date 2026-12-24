/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef QPIC_ERASE_STATUS_H
#define QPIC_ERASE_STATUS_H

/* SPI NAND GET FEATURE C0h returns the status byte in FEATURES[15:8]. */
#define QPIC_SERIAL_STATUS_ADDR 0xc0
#define QPIC_SERIAL_OIP (1U << 0)
#define QPIC_SERIAL_E_FAIL (1U << 2)

static inline int qpic_serial_erase_result(int controller, int features)
{
	unsigned int status;

	if (controller)
		return controller;
	if (features < 0)
		return features;
	status = (unsigned int)features >> 8;
	if (status & QPIC_SERIAL_OIP)
		return -EBUSY;
	return (status & QPIC_SERIAL_E_FAIL) ? -EIO : 0;
}

#endif
