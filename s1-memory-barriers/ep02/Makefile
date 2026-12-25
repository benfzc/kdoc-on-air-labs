# SPDX-License-Identifier: GPL-2.0
# KDIR：編好的 kernel 原始碼在哪裡。放在別的地方，就改成你的路徑。
KDIR ?= $(HOME)/kdoc-lab/linux

obj-m := reorder.o bitfield.o

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
