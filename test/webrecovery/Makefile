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
