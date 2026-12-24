# SPDX-License-Identifier: GPL-2.0
#
# h713-warp -- the keystone warp daemon (plan stage S5).
#
#   make cross          cross-build for the board with clang against the board
#                       root (SYSROOT) and the S0 mesa stage (MESA_PREFIX:
#                       headers in $(MESA_PREFIX)/include, libraries in
#                       $(MESA_PREFIX)/lib). The binary carries rpath
#                       /usr/local/lib, where that tree lives on the device.
#                       `make` alone does the same.
#   make host           build natively against the host's mesa: a syntax and
#                       logic check. HOST_CPPFLAGS / HOST_LDLIBS override the
#                       pkg-config lookup when the host has no -dev files, e.g.
#                         make host HOST_CPPFLAGS="-I../tmp/hostinc -I/usr/include/drm" \
#                                   HOST_LDLIBS="-l:libEGL.so.1 -l:libGLESv2.so.2"
#   make test           build and run the host tests of tests/: the Wayland server against a
#                       client (no GPU, in the container), and T1a/T1b (the shaders, skipped
#                       without EGL/GLES development files); the matrix and warp.conf tests
#                       are in ../libh713geom
#   make install-cross  install the CROSS-built binary (DESTDIR=...)
#   make clean
#
# The cross recipe is h713-autofocus'/h713-gpu-probe's: the build container
# does not see the board root, so the cross build runs on the host with clang,
# reading only. There is no native target for the board: it has no compiler.
#
# NO -ldrm AND NO -lgbm, on purpose. h713-warp calls not one libdrm function:
# h713-tv owns card1 and does every commit, and the dma-bufs arrive as file
# descriptors (SCM_RIGHTS from h713-tv, VIDIOC_EXPBUF from the capture). All
# that is needed of libdrm is the uapi header drm_fourcc.h for the four
# fourccs. GBM is not needed either: the render node is taken through
# EGL_EXT_platform_device, and where that is absent through
# EGL_PLATFORM_SURFACELESS_MESA (gl.c). h713-gpu-probe used GBM because it also
# held a KMS node.

CFLAGS      ?= -O2 -g
CFLAGS      += -std=c11 -Wall -Wextra -Wshadow -Wvla
LIBS         = -lEGL -lGLESv2 -lwayland-server -lm

PREFIX      ?= /usr/local
BINDIR      ?= $(PREFIX)/bin
UNITDIR     ?= /etc/systemd/system

SYSROOT     ?= /srv/h713-rootfs
MESA_PREFIX ?= $(CURDIR)/../../../src/mainline/build/mesa-stage/usr/local
TARGET      ?= aarch64-linux-gnu
CROSS_CC    ?= clang
# The A53 r0p0..r0p4 (this SoC's cores) have erratum 843419: an ADRP in the last bytes of a 4 KB page followed by a load or store can use a
# wrong address. The kernel works around it for itself; lld routes such sequences through veneers. Empty for a build without the fix.
CROSS_LD ?= -Wl,--fix-cortex-a53-843419

HOST_CC       ?= cc
HOST_CPPFLAGS ?= $(shell pkg-config --cflags egl glesv2 libdrm 2>/dev/null)
HOST_LDLIBS   ?= $(shell pkg-config --libs egl glesv2 2>/dev/null || echo "$(LIBS)")

# the keystone geometry and warp.conf live in ../libh713geom, shared with h713-osd (TODO 2.44); they are
# compiled in here, in the order they always had, so the binary is the one it was before the move
GEOM = ../libh713geom
SRC = main.c $(GEOM)/config.c ctl.c peer.c capture.c gl.c $(GEOM)/matrix.c loop.c wayland.c $(PROTO_C)
HDR = warp.h $(GEOM)/geom.h $(PROTO_H)
CFLAGS += -I$(GEOM) -Igen

# The Wayland server: the three protocols outside libwayland, as wayland-scanner makes them
# from wayland-protocols' XML. The XML comes from the board root (wayland-protocols in the sysroot), the
# scanner from the build container (libwayland-bin).
WAYLAND_SCANNER ?= wayland-scanner
WL_PROTOCOLS    ?= $(SYSROOT)/usr/share/wayland-protocols
PROTOS  = xdg-shell linux-dmabuf-v1 presentation-time
PROTO_C = $(PROTOS:%=gen/%-protocol.c)
PROTO_H = $(PROTOS:%=gen/%-server-protocol.h)
xml = $(WL_PROTOCOLS)/stable/$(patsubst %-v1,%,$(1))/$(1).xml

gen/%-server-protocol.h:
	@mkdir -p gen
	$(WAYLAND_SCANNER) server-header $(call xml,$*) $@
gen/%-client-protocol.h:
	@mkdir -p gen
	$(WAYLAND_SCANNER) client-header $(call xml,$*) $@
gen/%-protocol.c:
	@mkdir -p gen
	$(WAYLAND_SCANNER) private-code $(call xml,$*) $@

cross: h713-warp.$(TARGET)

# Reproducible image: no absolute build, sysroot or mesa path in the DWARF info
# (-g); see userspace/h713-tv/Makefile.
REPRO_CFLAGS = -ffile-prefix-map=$(abspath .)=. -ffile-prefix-map=$(abspath $(SYSROOT))=/sysroot \
               -ffile-prefix-map=$(abspath $(MESA_PREFIX))=/mesa

h713-warp.$(TARGET): $(SRC) $(HDR)
	$(CROSS_CC) --target=$(TARGET) --sysroot=$(SYSROOT) -fuse-ld=lld $(CROSS_LD) \
	    $(CFLAGS) $(REPRO_CFLAGS) $(LDFLAGS) -I$(MESA_PREFIX)/include \
	    -I$(SYSROOT)/usr/include/libdrm \
	    -L$(MESA_PREFIX)/lib -L$(SYSROOT)/usr/lib/$(TARGET) \
	    -Wl,-rpath,/usr/local/lib -o $@ $(SRC) $(LIBS)

host: h713-warp

h713-warp: $(SRC) $(HDR)
	$(HOST_CC) $(HOST_CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) $(HOST_LDLIBS) -lwayland-server -lm

test: $(PROTO_C) $(PROTO_H) $(PROTOS:%=gen/%-client-protocol.h)
	$(MAKE) -C tests HOST_CPPFLAGS="$(HOST_CPPFLAGS)" HOST_LDLIBS="$(HOST_LDLIBS)" run

install-cross: h713-warp.$(TARGET)
	install -D -m 0755 h713-warp.$(TARGET) $(DESTDIR)$(BINDIR)/h713-warp
	install -D -m 0644 h713-warp.service $(DESTDIR)$(UNITDIR)/h713-warp.service
	install -D -m 0644 warp.conf.example $(DESTDIR)/usr/local/share/h713-warp/warp.conf.example

clean:
	rm -f h713-warp h713-warp.$(TARGET)
	rm -rf gen
	$(MAKE) -C tests clean

.PHONY: cross host test install-cross clean
