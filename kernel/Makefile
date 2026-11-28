DEFAULT_HOST!=../default-host.sh
HOST?=DEFAULT_HOST
HOSTARCH!=../target-triplet-to-arch.sh $(HOST)
CFLAGS?=-O2 -g
CPPFLAGS?=
LDFLAGS?=
LIBS?=
DESTDIR?=
PREFIX?=/usr/local
EXEC_PREFIX?=$(PREFIX)
BOOTDIR?=$(EXEC_PREFIX)/boot
INCLUDEDIR?=$(PREFIX)/include
CFLAGS:=$(CFLAGS) -ffreestanding -Wall -Wextra -g
CPPFLAGS:=$(CPPFLAGS) -D__is_kernel -Iinclude
LDFLAGS:=$(LDFLAGS)
LIBS:=$(LIBS) -nostdlib -lgcc
ARCHDIR=arch/$(HOSTARCH)
LIMINE_CFG = limine.cfg

include $(ARCHDIR)/make.config

CFLAGS:=$(CFLAGS) $(KERNEL_ARCH_CFLAGS)
CPPFLAGS:=$(CPPFLAGS) $(KERNEL_ARCH_CPPFLAGS)
LDFLAGS:=$(LDFLAGS) $(KERNEL_ARCH_LDFLAGS)
LIBS:=$(LIBS) $(KERNEL_ARCH_LIBS)

KERNEL_OBJS=\
$(KERNEL_ARCH_OBJS) \
init/kernel.o \
mm/buddy_allocator.o \
mm/slab_allocator.o \
mm/pmm.o \
mm/memmgr.o \
sched/tasks.o \
sched/task_manager.o \
sched/scheduler.o \
fs/vfs.o \
fs/dentry_cache.o \
drivers/video/tty_font.o \
drivers/video/framebuffer.o \
drivers/tty/tty.o \
klib/klogging.o \
klib/string.o \
klib/utils.o \
klib/stdio.o \
tests/vmm_tests.o \
tests/malloc_tests.o \

OBJS=\
$(KERNEL_OBJS) \

LINK_LIST=\
$(LDFLAGS) \
$(KERNEL_OBJS) \
$(LIBS) \

.PHONY: all clean install install-headers install-kernel
.SUFFIXES: .o .c .S

all: LunOS.kernel

LunOS.kernel: $(OBJS) $(KERNEL_ARCH_LINKER_SCRIPT)
	$(CC) -T $(KERNEL_ARCH_LINKER_SCRIPT) -o $@ $(CFLAGS) $(LINK_LIST)

.c.o:
	$(CC) -MD -c $< -o $@ -std=gnu11 $(CFLAGS) $(CPPFLAGS)

.S.o:
	$(CC) -MD -c $< -o $@ $(CFLAGS) $(CPPFLAGS)

clean:
	rm -f LunOS.kernel
	rm -f $(OBJS) $(OBJS:.o=.d)
	find . -name '*.o' -delete
	find . -name '*.d' -delete

install: install-headers install-kernel

install-headers:
	mkdir -p $(DESTDIR)$(INCLUDEDIR)
	cp -R --preserve=timestamps include/. $(DESTDIR)$(INCLUDEDIR)/.

install-kernel: LunOS.kernel
	mkdir -p $(DESTDIR)$(BOOTDIR)
	cp LunOS.kernel $(DESTDIR)$(BOOTDIR)

-include $(OBJS:.o=.d)
