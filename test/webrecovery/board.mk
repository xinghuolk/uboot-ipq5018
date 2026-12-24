# SPDX-License-Identifier: GPL-2.0+
.PHONY: check check-button
check-button: | build
	$(CC) -E -P -x assembler-with-cpp -nostdinc -I$(ROOT)/include $(ROOT)/arch/arm/dts/ipq5018-mp03.5-c1.dts -o build/button.dts
	dtc -q -I dts -O dtb -o build/button.dtb build/button.dts
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_board test_board.c $(addprefix $(ROOT)/lib/libfdt/,fdt.c fdt_ro.c)
	./build/test_board
check-port: check-button
check: check-fit check-ubi check-plan check-flash check-http check-session check-port check-backend

.PHONY: check-slot
check: check-slot
check-slot: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_slot test_slot.c board_fixture.c $(PLAN_SRCS) $(FIT_SRCS) $(FIXTURE_SRCS)
	./build/test_slot
