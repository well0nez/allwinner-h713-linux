#!/usr/bin/env bash
# Prepare a USB-stick (or card) root file system, extracted from a release build, for the X1BQ.
#
#   populate-stick-root.sh ROOT EXTRACT_OUT [--wifi-env FILE] [--ssh-key PUBKEY] [--no-chown]
#
#   ROOT         the mounted, writable root tree of the stick (the tar of rootfs/out/hy310-rootfs.tar already extracted)
#   EXTRACT_OUT  the output directory of installer/h713-extract (lib/firmware/..., pq/...), run on your own eMMC backup
#
# Why: the release rootfs ships no proprietary file ("tvconfig stays EMPTY", no firmware). The installer puts them on the eMMC;
# for a stick root they have to be placed by hand, and this X1BQ needs a few more things
# (see README.md here and boards/hy200-qz713df-a1/README.md). Everything below is a plain file write into ROOT; nothing touches the projector or its eMMC.
#
#  1. firmware: lib/firmware/{h713-arisc.bin,hy310-edid.bin,h713/msp-patch.bin,aic8800_fw/...}  -> ROOT/usr/lib/firmware
#     (hy310-edid.bin has to be there at boot: the ARISC driver reads it at probe; without it there is no /dev/video1,
#      no h713-tv and nothing reaches the panel)
#  2. the picture-quality tables + audio_config.ini                                             -> ROOT/etc/h713/tvconfig
#  2b. the display artefacts boot/mips/*  -> ROOT/boot/mips   (h713-tv's panel gamma control reads them)
#  3. fstab: LABEL=h713root / ext4 defaults,noatime,commit=30   (a stick's small synced writes stall for seconds)
#  4. journald volatile, systemd hardware watchdog off (the 16 s watchdog is the project's default for the eMMC; a write
#     stall of the stick can exceed it)
#  5. h713-remote-pair off (this unit's remote is infrared)
#  6. optional: /etc/h713/wifi.env and root's authorized_keys
set -euo pipefail
usage() { sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-2}"; }
ROOT=${1:-}; OUT=${2:-}; shift 2 2>/dev/null || usage
WIFI_ENV=; SSH_KEY=; CHOWN=1
while [ $# -gt 0 ]; do
	case $1 in
	--wifi-env) WIFI_ENV=${2:?}; shift 2 ;;
	--ssh-key) SSH_KEY=${2:?}; shift 2 ;;
	--no-chown) CHOWN=0; shift ;;
	*) usage ;;
	esac
done
HERE=$(cd "$(dirname "$0")" && pwd)
[ -d "$ROOT/etc" ] && [ -d "$ROOT/usr" ] || { echo "$ROOT does not look like a root tree" >&2; exit 1; }
[ -f "$OUT/lib/firmware/hy310-edid.bin" ] || { echo "$OUT has no lib/firmware/hy310-edid.bin (run installer/h713-extract)" >&2; exit 1; }
[ "$CHOWN" = 0 ] || [ "$(id -u)" = 0 ] || { echo "run as root (sudo), or pass --no-chown for a test tree" >&2; exit 1; }
say() { printf '%s\n' "$*"; }

# 1. firmware
install -d -m 755 "$ROOT/usr/lib/firmware"
cp -a "$OUT/lib/firmware/." "$ROOT/usr/lib/firmware/"
say "firmware: $(find "$OUT/lib/firmware" -type f | wc -l) files -> usr/lib/firmware"

# 2. picture-quality tables (the installer's layout.py list)
install -d -m 755 "$ROOT/etc/h713/tvconfig"
n=0
for f in portmap.cfg pq_colortemp.ini pq_factory_extern.ini pq_overscan_config.ini pq_picturemode.ini \
	 pqcontrol_config_setting.xml pqcontrol_custom_setting.xml tvpq.db audio_config.ini; do
	if [ -f "$OUT/pq/$f" ]; then install -m 644 "$OUT/pq/$f" "$ROOT/etc/h713/tvconfig/$f"; n=$((n + 1)); else say "  missing pq/$f"; fi
done
say "tvconfig: $n files"

# 2b. the display artefacts the installer puts on the boot partition (hy310-boot:/mips): h713-tv reads ProjectID_0x00NN.TSE from /boot/mips
# for the panel's own gamma curves; without them `h713-tv ctl get|set gamma` says "not available"
if [ -d "$OUT/boot/mips" ]; then
	install -d -m 755 "$ROOT/boot/mips"
	cp -a "$OUT/boot/mips/." "$ROOT/boot/mips/"
	say "display artefacts: $(find "$OUT/boot/mips" -type f | wc -l) files -> boot/mips (the gamma control)"
else
	say "  no boot/mips in $OUT: h713-tv's gamma control stays unavailable"
fi

# 3. fstab
# the backup is of the root's own fstab: a second run finds this script's file and leaves the first backup alone
if [ -f "$ROOT/etc/fstab" ] && ! grep -q 'populate-stick-root.sh' "$ROOT/etc/fstab"; then cp -a "$ROOT/etc/fstab" "$ROOT/etc/fstab.before-stick"; fi
printf '# stick root (tools/x1bq-stick/populate-stick-root.sh): commit=30 because small synced writes stall for seconds\nLABEL=h713root\t/\text4\tdefaults,noatime,commit=30\t0\t1\n' > "$ROOT/etc/fstab"
say "fstab: LABEL=h713root, commit=30"

# 4. journald, watchdog
install -d -m 755 "$ROOT/etc/systemd/journald.conf.d" "$ROOT/etc/systemd/system.conf.d"
printf '[Journal]\n# the root device is a USB stick with multi-second write stalls: keep the journal in RAM\nStorage=volatile\nRuntimeMaxUse=48M\n' \
	> "$ROOT/etc/systemd/journald.conf.d/zz-x1bq-volatile.conf"
printf '[Manager]\n# a write stall of the stick can exceed the 16 s hardware watchdog of 10-h713-watchdog.conf; remove this file on an eMMC install\nRuntimeWatchdogSec=off\nRebootWatchdogSec=off\n' \
	> "$ROOT/etc/systemd/system.conf.d/90-x1bq-no-watchdog.conf"
say "journald volatile, watchdog off"

# 4b. h713-hdcp-key.service waits for the hy310-keys partition (90 s by default), which a stick does not have, and that delays the HDMI-RX
# driver, h713-tv and with them the picture by the same time. A drop-in shortens the device job to 5 s; the helper then searches the raw
# device for the key (read only). It is written here, not into the shared overlay, so that no other board's image changes.
install -d -m 755 "$ROOT/etc/systemd/system/dev-disk-by\x2dpartlabel-hy310\x2dkeys.device.d"
printf '[Unit]\nJobTimeoutSec=5s\n' > "$ROOT/etc/systemd/system/dev-disk-by\x2dpartlabel-hy310\x2dkeys.device.d/10-fast-timeout.conf"
say "hy310-keys device wait: 5 s"

# 5. the remote
# (The input switch as KEY_RECORD comes with the image: the board's IR_KEYS, etc/udev/rules.d/71-h713-ir-keys.rules.)
# This unit's remote is infrared. h713-remote-pair watches for the stock BLE remote and scans for it for ever while none is bonded; that
# scan takes radio time from Bluetooth audio and from the Wi-Fi next to it (one chip, one antenna), so it is not enabled here.
rm -f -- "${ROOT:?}/etc/systemd/system/multi-user.target.wants/h713-remote-pair.service"
say "remote: h713-remote-pair (the BLE remote's scan) off"

# 6. optional
if [ -n "$WIFI_ENV" ]; then install -m 600 "$WIFI_ENV" "$ROOT/etc/h713/wifi.env"; say "wifi.env installed (mode 600)"; fi
if [ -n "$SSH_KEY" ]; then
	install -d -m 700 "$ROOT/root/.ssh"
	# each line of the key file once: a second run does not add it again
	touch "$ROOT/root/.ssh/authorized_keys"
	added=0
	while IFS= read -r line || [ -n "$line" ]; do
		[ -n "$line" ] || continue
		grep -qxF -- "$line" "$ROOT/root/.ssh/authorized_keys" || { printf '%s\n' "$line" >> "$ROOT/root/.ssh/authorized_keys"; added=$((added + 1)); }
	done < "$SSH_KEY"
	chmod 600 "$ROOT/root/.ssh/authorized_keys"
	say "ssh: $added key(s) added to root's authorized_keys"
fi

# ownership: everything written above is root's
if [ "$CHOWN" = 1 ]; then
	chown -R 0:0 "$ROOT/usr/lib/firmware" "$ROOT/etc/h713/tvconfig" "$ROOT/etc/systemd/journald.conf.d" "$ROOT/etc/systemd/system.conf.d" \
		"$ROOT/etc/fstab"
	[ -d "$ROOT/boot/mips" ] && chown -R 0:0 "$ROOT/boot/mips"	# copied with cp -a, which keeps the owner of the extract
	[ -d "$ROOT/root/.ssh" ] && chown -R 0:0 "$ROOT/root/.ssh"
	say "ownership: root"
fi
say "done. The root needs the ext4 label h713root."
