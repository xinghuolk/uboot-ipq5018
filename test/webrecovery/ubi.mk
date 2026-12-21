# SPDX-License-Identifier: GPL-2.0+
UBI_SRCS := $(BOARD)/recovery_ubi.c
.PHONY: check-ubi
check-ubi: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_ubi test_ubi.c $(UBI_SRCS) $(FIXTURE_SRCS) $(FIT_SRCS) $(LDLIBS)
	./build/test_ubi
