# SPDX-License-Identifier: GPL-2.0+
PLAN_SRCS := $(BOARD)/recovery_plan.c
.PHONY: check-plan
check-plan: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_plan test_plan.c board_fixture.c $(PLAN_SRCS) $(FIT_SRCS) $(FIXTURE_SRCS) $(LDLIBS)
	./build/test_plan
