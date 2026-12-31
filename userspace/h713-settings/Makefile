# SPDX-License-Identifier: GPL-2.0
#
# h713-settings -- the settings page of the box (README.md). Six C files (and the host's test sink) plus libh713osd (the shapes' library, and
# its text: FreeType's).
#
#   make host           h713-settings for the host (in the container h713-build), for the tests
#   make test           the host tests (tests/test_settings.py: fake h713-tv and h713-warp, stand-in tools)
#   make cross          the board's binary, with clang against the board root (SYSROOT), FreeType (FT) linked in
#   make clean
#
# OSD is where libh713osd lives (osd.c, text.c, osd.h); FT_CFLAGS/FT_LIBS name FreeType.
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wshadow -Wvla
OSD      = ../libh713osd
SRC      = main.c ui.c rows.c backend.c input.c page.c $(OSD)/osd.c $(OSD)/text.c
TESTSRC  = testsink.c
HDR      = settings.h ui.h $(OSD)/osd.h
INC      = -I$(OSD)
HOST_CC ?= cc
FT_CFLAGS ?= $(shell pkg-config --cflags freetype2)
FT_LIBS   ?= $(shell pkg-config --libs freetype2)
SYSROOT ?= /srv/h713-rootfs
FT      ?= $(SYSROOT)
TARGET  ?= aarch64-linux-gnu
CROSS_CC ?= clang
# The A53 r0p0..r0p4 (this SoC's cores) have erratum 843419: an ADRP in the last bytes of a 4 KB page followed by a load or store can use a
# wrong address. The kernel works around it for itself; lld routes such sequences through veneers. Empty for a build without the fix.
CROSS_LD ?= -Wl,--fix-cortex-a53-843419
REPRO_CFLAGS = -ffile-prefix-map=$(abspath .)=. -ffile-prefix-map=$(abspath ..)=.. \
               -ffile-prefix-map=$(abspath $(SYSROOT))=/sysroot
# FreeType and what it needs are linked statically (as h713-osd's text is): the base image carries no FreeType package
STATIC  = -Wl,-Bstatic -lfreetype -lpng16 -lbz2 -lbrotlidec -lbrotlicommon -lz -Wl,-Bdynamic

cross: h713-settings.$(TARGET)

h713-settings.$(TARGET): $(SRC) $(HDR)
	$(CROSS_CC) --target=$(TARGET) --sysroot=$(SYSROOT) -fuse-ld=lld $(CROSS_LD) $(CFLAGS) $(REPRO_CFLAGS) $(INC) \
	    -isystem $(FT)/usr/include/freetype2 -o $@ $(SRC) -L$(FT)/usr/lib/$(TARGET) $(STATIC) -lm

host: h713-settings

# the host's build has the test sink (testsink.c, -DH713_TEST); the board's does not
h713-settings: $(SRC) $(TESTSRC) $(HDR)
	$(HOST_CC) $(CFLAGS) -DH713_TEST $(INC) $(FT_CFLAGS) -o $@ $(SRC) $(TESTSRC) $(FT_LIBS) -lm

test: h713-settings
	python3 -m unittest discover -s tests -v

clean:
	rm -f h713-settings h713-settings.aarch64-linux-gnu

.PHONY: host cross test clean
