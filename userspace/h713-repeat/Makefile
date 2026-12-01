# SPDX-License-Identifier: GPL-2.0
#
# h713-repeat -- the preload library that sets cage's key repeat from /etc/h713/keys.conf (h713-repeat.c, docs/tools/h713-repeat.md).
#
#   make              the library for this machine (the tests build it the same way)
#   make test         the host tests (tests/test_repeat.py: a stand-in for wlroots and a stand-in for cage)
#   make cross        libh713-repeat.aarch64-linux-gnu.so, with clang against the board root (SYSROOT)
#   make clean
CC        ?= cc
CFLAGS    ?= -O2 -g
CFLAGS    += -std=gnu11 -Wall -Wextra -Wshadow -Wvla -fPIC

SYSROOT   ?= /srv/h713-rootfs
TARGET    ?= aarch64-linux-gnu
CROSS_CC  ?= clang
# The A53 r0p0..r0p4 (this SoC's cores) have erratum 843419: an ADRP in the last bytes of a 4 KB page followed by a load or store can use a
# wrong address; lld routes such sequences through veneers. Empty for a build without the fix.
CROSS_LD  ?= -Wl,--fix-cortex-a53-843419
REPRO_CFLAGS = -ffile-prefix-map=$(abspath .)=. -ffile-prefix-map=$(abspath $(SYSROOT))=/sysroot

all: libh713-repeat.so

libh713-repeat.so: h713-repeat.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -shared $(LDFLAGS) -o $@ $< -ldl

test: libh713-repeat.so
	python3 -m unittest discover -s tests -v

cross: libh713-repeat.$(TARGET).so

libh713-repeat.$(TARGET).so: h713-repeat.c
	$(CROSS_CC) --target=$(TARGET) --sysroot=$(SYSROOT) -fuse-ld=lld $(CROSS_LD) -O2 -g -std=gnu11 -Wall -Wextra -fPIC $(REPRO_CFLAGS) \
	    -shared -o $@ $< -ldl

clean:
	rm -f libh713-repeat.so libh713-repeat.$(TARGET).so

.PHONY: all test cross clean
