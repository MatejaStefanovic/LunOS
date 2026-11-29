DEFAULT_HOST!=../default-host.sh
HOST?=$(DEFAULT_HOST)
HOSTARCH!=../target-triplet-to-arch.sh $(HOST)

# When make is run directly (not through the scripts) CC is make's builtin
# default (host cc), so point it at the cross compiler instead
TOOLCHAIN_PREFIX?=$(HOME)/opt/cross
ifeq ($(origin CC),default)
CC:=$(TOOLCHAIN_PREFIX)/bin/$(HOST)-gcc
endif

# User adjustable flags, safe to override from the environment or the
# command line (e.g. make CFLAGS="-O0 -g" for a debug build)
CFLAGS?=-O2 -g
CPPFLAGS?=
LDFLAGS?=
LIBS?=
DESTDIR?=
PREFIX?=/usr/local
EXEC_PREFIX?=$(PREFIX)
BOOTDIR?=$(EXEC_PREFIX)/boot
INCLUDEDIR?=$(PREFIX)/include
ARCHDIR=arch/$(HOSTARCH)

# Separate flags the kernel always needs from the user flags
KERNEL_CFLAGS:=-ffreestanding -Wall -Wextra \
	-Wshadow -Wstrict-prototypes -Wmissing-prototypes -Wredundant-decls \
	-Werror
KERNEL_CPPFLAGS:=-D__is_kernel -Iinclude
KERNEL_LDFLAGS:=
KERNEL_LIBS:=-nostdlib -lgcc

.DEFAULT_GOAL:=all

BUILDDIR=build
KERNEL=$(BUILDDIR)/LunOS.kernel

include $(ARCHDIR)/make.config

KERNEL_CFLAGS:=$(KERNEL_CFLAGS) $(KERNEL_ARCH_CFLAGS)
KERNEL_CPPFLAGS:=$(KERNEL_CPPFLAGS) $(KERNEL_ARCH_CPPFLAGS)
KERNEL_LDFLAGS:=$(KERNEL_LDFLAGS) $(KERNEL_ARCH_LDFLAGS)
KERNEL_LIBS:=$(KERNEL_LIBS) $(KERNEL_ARCH_LIBS)

# Every .c and .S file outside of arch/, include/ and the build directory is
# compiled automatically, arch sources come from $(ARCHDIR)/make.config
KERNEL_SRCS:=$(sort $(patsubst ./%,%,$(shell find . \
	\( -path ./$(BUILDDIR) -o -path ./arch -o -path ./include \) -prune -o \
	\( -name '*.c' -o -name '*.S' \) -print)))

# tests/ is only compiled into SELFTEST=1 kernels
ifneq ($(SELFTEST),1)
KERNEL_SRCS:=$(filter-out tests/%,$(KERNEL_SRCS))
endif

SRCS=\
$(KERNEL_ARCH_SRCS) \
$(KERNEL_SRCS) \

OBJS:=$(patsubst %,$(BUILDDIR)/%.o,$(basename $(SRCS)))

# SELFTEST=1 builds a kernel that runs the tests in tests/ at boot
ifeq ($(SELFTEST),1)
KERNEL_CPPFLAGS:=$(KERNEL_CPPFLAGS) -DCONFIG_SELFTEST
SELFTEST_STAMP=$(BUILDDIR)/.selftest-on
else
SELFTEST_STAMP=$(BUILDDIR)/.selftest-off
endif

$(SELFTEST_STAMP):
	@mkdir -p $(BUILDDIR)
	@rm -f $(BUILDDIR)/.selftest-*
	@touch $@

$(OBJS): $(SELFTEST_STAMP)

# make only relinks when an object is newer than the kernel, so removing a
# source would keep the old kernel. This file changes whenever the list does
OBJS_LIST=$(BUILDDIR)/.objects
ifneq ($(strip $(shell cat $(OBJS_LIST) 2>/dev/null)),$(strip $(OBJS)))
$(shell mkdir -p $(BUILDDIR) && echo '$(OBJS)' > $(OBJS_LIST))
endif

LINK_LIST=\
$(LDFLAGS) \
$(KERNEL_LDFLAGS) \
$(OBJS) \
$(LIBS) \
$(KERNEL_LIBS) \

.PHONY: all clean install install-headers install-kernel
.SUFFIXES:

all: $(KERNEL)

$(KERNEL): $(OBJS) $(OBJS_LIST) $(KERNEL_ARCH_LINKER_SCRIPT)
	$(CC) -T $(KERNEL_ARCH_LINKER_SCRIPT) -o $@ $(CFLAGS) $(KERNEL_CFLAGS) $(LINK_LIST)

$(BUILDDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -MD -MP -c $< -o $@ -std=gnu11 $(CFLAGS) $(KERNEL_CFLAGS) $(CPPFLAGS) $(KERNEL_CPPFLAGS)

$(BUILDDIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) -MD -MP -c $< -o $@ $(CFLAGS) $(KERNEL_CFLAGS) $(CPPFLAGS) $(KERNEL_CPPFLAGS)

clean:
	rm -rf $(BUILDDIR)

install: install-headers install-kernel

install-headers:
	mkdir -p $(DESTDIR)$(INCLUDEDIR)
	cp -R --preserve=timestamps include/. $(DESTDIR)$(INCLUDEDIR)/.

install-kernel: $(KERNEL)
	mkdir -p $(DESTDIR)$(BOOTDIR)
	cp $(KERNEL) $(DESTDIR)$(BOOTDIR)

-include $(OBJS:.o=.d)
