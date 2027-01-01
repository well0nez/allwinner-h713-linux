#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# rootfs/kodi/build-kodi.sh - Debian's kodi-bin with the patches of rootfs/kodi/patches/ (README.md there says why),
# cross-built amd64 -> arm64 with Debian's own packaging.
#
#   rootfs/kodi/build-kodi.sh            fetch + patch + build + check (run on the host: it starts its own container)
#   JOBS=... OUT=... rootfs/kodi/build-kodi.sh
#
# Why a container of its own: Kodi links some ninety of Debian trixie's libraries, and h713-build is Ubuntu. This one is
# docker.io/library/debian:trixie, thrown away afterwards. About a quarter of an hour with six jobs; release/build-all.sh
# (step 6e) runs it for the profile desktop and takes the result over as long as rootfs/kodi/ stays the same.
#
# The version is <Debian's>+0h713.<n>: above Debian's own, below a rebuild (+b1) and below a security update (+deb13u1),
# so that apt on the device takes those when they come. Then KODI_VER below has to follow.
#
# Output: $OUT/kodi-bin_<version>_arm64.deb (only kodi-bin differs from Debian's; kodi and kodi-data stay Debian's),
# $OUT/kodi-build.log
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
KODI_VER=2:21.2+dfsg-4          # Debian trixie's source version
H713_REV=1                      # counts up with every change of patches/ on the same KODI_VER
H713_DATE="Fri, 01 Jan 2027 00:00:00 +0000"     # the changelog entry's date, and with it SOURCE_DATE_EPOCH of the package
IMAGE=docker.io/library/debian:trixie

HERE="$ROOT/rootfs/kodi"
BUILD="$ROOT/mainline/build/kodi-build"
OUT="${OUT:-$ROOT/mainline/build/out}"
JOBS="${JOBS:-$(nproc)}"
LOG="$OUT/kodi-build.log"
VER="$KODI_VER+0h713.$H713_REV"
DEB="kodi-bin_${VER#*:}_arm64.deb"

say() { printf '==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

# --- inside the container ---------------------------------------------------
if [[ "${1:-}" == --inside ]]; then
	export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 DEB_BUILD_PROFILES="nocheck cross" DEB_BUILD_OPTIONS="nocheck noautodbgsym parallel=$JOBS"
	dpkg --add-architecture arm64
	sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/debian.sources
	apt-get -qq update
	# a newer Kodi in the suite (a security update) has to go into the image, not be held back by this package
	newest=$(apt-cache showsrc --only-source kodi | sed -n 's/^Version: //p' | sort -V | tail -1)
	[[ "$newest" == "$KODI_VER" ]] || die "Debian has kodi $newest, this script builds $KODI_VER: set KODI_VER, see whether the patches are still needed"
	apt-get -qq -y full-upgrade
	apt-get -qq -y install build-essential crossbuild-essential-arm64
	apt-get -qq -y -a arm64 build-dep "kodi=$KODI_VER"
	cd /build
	apt-get -qq source "kodi=$KODI_VER"
	cd kodi-*/
	n=0
	while read -r p; do
		[[ -n "$p" ]] || continue
		patch -p1 --fuzz=0 --no-backup-if-mismatch < "/kodi/patches/$p" || die "patch does not apply: $p"
		n=$((n + 1))
	done < /kodi/patches/series
	[[ "$n" -eq "$(ls /kodi/patches/0*.patch | wc -l)" ]] || die "series and patches/ do not match"
	echo "H713: $n patches applied to kodi $KODI_VER"
	{
		printf 'kodi (%s) trixie; urgency=medium\n\n' "$VER"
		while read -r p; do [[ -z "$p" ]] || sed -n "s/^Description: /  * /p" "/kodi/patches/$p"; done < /kodi/patches/series
		printf '\n -- well0nez <8986239+well0nez@users.noreply.github.com>  %s\n\n' "$H713_DATE"
		cat debian/changelog
	} > /build/changelog
	mv /build/changelog debian/changelog
	# -B: the architecture packages alone (the other half needs a native compiler and is Debian's in the image anyway);
	# -nc: the tree is fresh
	dpkg-buildpackage -a arm64 -B -uc -us -nc
	# checks: the package is the one wanted, and it is Debian's but for the patches - the same files, the same libraries
	cd /build; mkdir check; cd check
	[[ $(dpkg-deb -f "../$DEB" Version) == "$VER" && $(dpkg-deb -f "../$DEB" Architecture) == arm64 ]] || die "$DEB is not kodi-bin $VER arm64"
	apt-get -qq download "kodi-bin:arm64=$KODI_VER"
	dpkg-deb -x "../$DEB" ours; dpkg-deb -x kodi-bin_*.deb debian
	bin=usr/lib/aarch64-linux-gnu/kodi/kodi.bin
	for d in ours debian; do
		(cd $d; find . ! -type d | LC_ALL=C sort) > $d.files
		aarch64-linux-gnu-readelf -d $d/$bin | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | LC_ALL=C sort > $d.needed
	done
	diff debian.files ours.files || die "the package does not hold the files of Debian's"
	[[ -s ours.needed ]] && diff debian.needed ours.needed || die "kodi.bin does not link the libraries of Debian's"
	echo "H713: $(wc -l < ours.files) files and $(wc -l < ours.needed) libraries, as Debian's kodi-bin $KODI_VER"
	exit 0
fi

# --- on the host ------------------------------------------------------------
command -v podman >/dev/null || die "podman is missing (this script runs on the host, not in the build container)"
mkdir -p "$OUT"; : > "$LOG"
rm -rf "$BUILD"; mkdir -p "$BUILD"
NAME="h713-kodi-$$"
trap 'podman rm -f -t 2 "$NAME" >/dev/null 2>&1 || true' EXIT
trap 'exit 130' INT TERM
say "kodi $VER in $IMAGE, $JOBS jobs (log: $LOG)"
# in the background: wait gives way to a signal at once, and the trap above takes the container away
podman run --rm --name "$NAME" -e JOBS="$JOBS" -v "$BUILD:/build" -v "$HERE:/kodi:ro" -v "$HERE/build-kodi.sh:/rootfs/kodi/build-kodi.sh:ro" \
	"$IMAGE" nice -n 10 bash /rootfs/kodi/build-kodi.sh --inside >> "$LOG" 2>&1 &
wait $! || { grep -iE '^error:|^E: | error: |\*\*\*' "$LOG" | tail -8 || true; tail -5 "$LOG"; die "the kodi build failed (log: $LOG)"; }

[[ -f "$BUILD/$DEB" ]] || die "no $BUILD/$DEB"
rm -f "$OUT"/kodi-bin_*_arm64.deb
install -m 0644 "$BUILD/$DEB" "$OUT/$DEB"
grep '^H713: ' "$LOG" | sed 's/^H713: /    /'
say "done: $OUT/$DEB ($(stat -c %s "$OUT/$DEB") bytes)"
