# SPDX-License-Identifier: GPL-2.0+
ccflags-y += -I$(srctree)/$(src) -I$(obj)
obj-y += http.o session.o port.o backend.o debug.o link.o server.o uip/

quiet_cmd_recovery_page = PAGE    $@
      cmd_recovery_page = od -An -v -tu1 $< | awk '{for(i=1;i<=NF;i++) print $$i ","}' > $@
$(obj)/index.inc: $(src)/index.html FORCE
	$(call if_changed,recovery_page)
$(obj)/http.o: $(obj)/index.inc
targets += index.inc
