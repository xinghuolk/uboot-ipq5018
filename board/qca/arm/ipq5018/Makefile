ccflags-y += -I$(srctree)/board/qca/arm/ipq5018
cppflags-y += -I$(srctree)/board/qca/arm/ipq5018
obj-y   := ipq5018.o
obj-y   += clock.o
obj-$(CONFIG_IPQ_BT_SUPPORT) += bt_ipc.o

obj-$(CONFIG_IPQ5018_WEB_RECOVERY) += recovery_board.o recovery_fit.o \
	recovery_ubi.o recovery_plan.o recovery_qpic.o recovery_flash.o bootslot.o
