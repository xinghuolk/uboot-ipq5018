# SPDX-License-Identifier: GPL-2.0+
FLASH_SRCS := fake_nand.c $(BOARD)/recovery_flash.c
.PHONY: check-flash
check-flash: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_flash test_flash.c $(FLASH_SRCS) $(LDLIBS)
	./build/test_flash
