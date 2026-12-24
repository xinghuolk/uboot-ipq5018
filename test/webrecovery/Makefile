# SPDX-License-Identifier: GPL-2.0+
ROOT := ../..
BOARD := $(ROOT)/board/qca/arm/ipq5018
CPPFLAGS += -DUSE_HOSTCC -I$(ROOT)/tools -idirafter $(ROOT)/include
CFLAGS ?= -O2 -g -Wall
FIT_SRCS := $(BOARD)/recovery_fit.c $(ROOT)/lib/crc32.c \
	$(addprefix $(ROOT)/lib/libfdt/,fdt.c fdt_ro.c fdt_strerror.c)
FIXTURE_SRCS := fixture.c

.PHONY: check-fit
check-fit: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_fit test_fit.c $(FIXTURE_SRCS) $(FIT_SRCS) $(LDLIBS)
	./build/test_fit

build:
	mkdir -p $@

-include $(wildcard *.mk)

.PHONY: check-link
check: check-link
check-link: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_link test_link.c
	./build/test_link

.PHONY: check-debug
check: check-debug
check-debug: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_debug test_debug.c
	./build/test_debug >build/debug.log
	test "$$(grep -c 'FRAME' build/debug.log)" = 2
	test "$$(grep -c 'ARP request' build/debug.log)" = 1
	grep -q 'RX=100' build/debug.log
