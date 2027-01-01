#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
#
# install-projekt.sh -- install the project-specific parts into an unpacked
# rootfs tree. Called by build-rootfs.sh, but explicitly usable ON ITS OWN too:
#
#     ./install-projekt.sh /srv/h713-rootfs-neu      # e.g. the NFS root
#     ./install-projekt.sh --dry-run /path/to/tree
#
# The second case is the reason for a script of its own: by 109 §4.2 the same
# build is put in TWO places (hy310-rootfs on the eMMC and the NFS root on the
# host), and when h713-tv or the modules are rebuilt you want to pull them over
# without bootstrapping the whole rootfs again.
#
# What is installed:
#   1. h713-tv (cross-built) + unit + udev rule + gamma-standard.bin
#   2. the kernel modules of the GOOD revision + the aic8800 modules (WLAN) + depmod
#   3. h713-pq
#   4. h713-focus
#   5. h713-cam
#   5b. h713-autofocus
#   5c. h713-warp (cross-built) + unit + /etc/h713/warp.conf (warp = on) - the keystone
#       warp; needs the mesa stage in the tree (build-rootfs.sh --mesa)
#   5d. h713-keystone + model + unit (enabled; after_move = off in keystone.conf is the switch)
#       + udev rule (starts the unit when an accelerometer appears)
#   5e. h713-panel + page + unit (enabled; port 8080, password made at the first start)
#   5g. h713-features + unit (enabled), /etc/h713/features from boards/$H713_BOARD/board.env
#   5h. crust (H713_CRUST_BIN, our own build) as /lib/firmware/$H713_BOARD-crust.bin, without
#       H713_STANDBY=1 as the experimental choice behind /etc/modprobe.d/h713-arisc.conf firmware=vendor; with
#       H713_STANDBY=1 the standby sleep.conf.d and h713-power + unit (enabled) + power.conf,
#       and h713-mips-restart, which h713-sleep-post.service (h713-mode sleep-post) runs after a sleep to start the parked MIPS
#       (h713-mode everywhere, the two sleep units with --standby)
#   5i. h713-keys + unit (enabled) + keys.conf - the stock remote's keys (volume, mute, focus) -
#       and h713-osd (cross-built) + unit (enabled) + osd.conf - the overlays over the picture
#   5j. h713-cpufreq + unit (enabled) - schedutil's rate limit and the GPU's interrupt threads
#       out of the real-time class, once per boot (replaces the tmpfiles line of 11.10.)
#   5k. h713-lamp + unit (enabled) - the lamp mode kept in /etc/h713/lamp.conf, set at boot;
#       does nothing on a board without lamp modes (all but the L018)
#
# What is NOT installed is any proprietary blob (107 §5). At the end there is a
# guard that searches the tree afterwards and stops the run if one is in there
# after all -- namely hy310-hdcp22.bin, which today sits in the netboot root
# under /lib/firmware and must never come along.

set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# Project root: the next parent directory with mainline/build/build.sh -- that way
# the script works in the working directory (analyse/release/arbeit/...) as well as
# in the release repository (rootfs/ and installer/ directly under the root), doku/116 P3.
project_root() { local d=$1; while [ "$d" != / ]; do [ -f "$d/mainline/build/build.sh" ] && { echo "$d"; return; }; d=$(dirname "$d"); done; return 1; }
PROJECT_ROOT=$(project_root "$HERE") || { echo "no project root (mainline/build/build.sh) found above $HERE" >&2; exit 1; }

DRY_RUN=0
if [[ "${1:-}" == "--dry-run" ]]; then DRY_RUN=1; shift; fi
TREE=${1:-}
[[ -n "$TREE" ]] || { echo "usage: ${0##*/} [--dry-run] TREE" >&2; exit 2; }

# Set by build-rootfs.sh through the environment, else defaults.
MODROOT=${MODROOT:-$PROJECT_ROOT/mainline/build/modroot.GUT-bad2f16b}
H713_TV_SRC=${H713_TV_SRC:-$PROJECT_ROOT/userspace/h713-tv}
H713_TV_BIN=${H713_TV_BIN:-$H713_TV_SRC/h713-tv.aarch64-linux-gnu}
H713_PQ_SRC=${H713_PQ_SRC:-$PROJECT_ROOT/userspace/h713-pq}
H713_FOCUS_SRC=${H713_FOCUS_SRC:-$PROJECT_ROOT/userspace/h713-focus}
H713_CAM_SRC=${H713_CAM_SRC:-$PROJECT_ROOT/userspace/h713-cam}
H713_WARP_SRC=${H713_WARP_SRC:-$PROJECT_ROOT/userspace/h713-warp}
H713_WARP_BIN=${H713_WARP_BIN:-$H713_WARP_SRC/h713-warp.aarch64-linux-gnu}
H713_KS_SRC=${H713_KS_SRC:-$PROJECT_ROOT/userspace/h713-keystone}
H713_PANEL_SRC=${H713_PANEL_SRC:-$PROJECT_ROOT/userspace/h713-panel}
H713_AF_SRC=${H713_AF_SRC:-$PROJECT_ROOT/userspace/h713-autofocus}
H713_REMOTE_SRC=${H713_REMOTE_SRC:-$PROJECT_ROOT/userspace/h713-remote-pair}
H713_FEATURES_SRC=${H713_FEATURES_SRC:-$PROJECT_ROOT/userspace/h713-features}
H713_POWER_SRC=${H713_POWER_SRC:-$PROJECT_ROOT/userspace/h713-power}
H713_KEYS_SRC=${H713_KEYS_SRC:-$PROJECT_ROOT/userspace/h713-keys}
H713_OSD_SRC=${H713_OSD_SRC:-$PROJECT_ROOT/userspace/h713-osd}
H713_OSD_BIN=${H713_OSD_BIN:-$H713_OSD_SRC/h713-osd.aarch64-linux-gnu}
H713_SETTINGS_SRC=${H713_SETTINGS_SRC:-$PROJECT_ROOT/userspace/h713-settings}
H713_SETTINGS_BIN=${H713_SETTINGS_BIN:-$H713_SETTINGS_SRC/h713-settings.aarch64-linux-gnu}
H713_CPUFREQ_SRC=${H713_CPUFREQ_SRC:-$PROJECT_ROOT/userspace/h713-cpufreq}
H713_LAMP_SRC=${H713_LAMP_SRC:-$PROJECT_ROOT/userspace/h713-lamp}
# crust, built by release/build-all.sh from crust-h713/ - a build product of ours, not a vendor file,
# so it is not in FORBIDDEN_NAMES. The name is the board's: the rootfs can be built without a board,
# and a board's device tree names its own image (hy310-crust.bin). Standby only together with it.
H713_CRUST_BIN=${H713_CRUST_BIN:-}
H713_STANDBY=${H713_STANDBY:-0}
# The board this tree is for (build-rootfs.sh --board). Its FEATURES become
# /etc/h713/features (5g): what the board should have of the camera, the
# accelerometer and the focus motor. Without a board there is no record and
# the device's nodes alone decide (boards/README.md, FEATURES).
H713_BOARD=${H713_BOARD:-}
H713_VARIANT=${H713_VARIANT:-}  # a board with variants: variants/<name>/variant.env over board.env
FEATURE_NAMES="camera accelerometer focus-motor lamp-modes"
# The C metric beside h713-autofocus. OPTIONAL on purpose: without it the tool
# measures in Python, which works and is only slower (Q11 item 2).
H713_AF_BIN=${H713_AF_BIN:-$H713_AF_SRC/h713-afmetric.aarch64-linux-gnu}
# build.sh builds the WLAN modules OUTSIDE the kernel tree (out-of-tree, radxa
# source + patches/aic8800/) and puts them into build/out/modules/ -- they are
# in no modroot. Without this step the image would have packages, service and
# wifi.env, but no driver (noticed 12.09.).
AIC8800_MODULES=${AIC8800_MODULES:-$PROJECT_ROOT/mainline/build/out/modules}

say()  { printf '    -- %s\n' "$*"; }
info() { printf '       %s\n' "$*"; }
warn() { printf '!!     %s\n' "$*" >&2; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }

# ---------------------------------------------------------------------------
# Blob guard: what must NEVER go into the image
# ---------------------------------------------------------------------------
# Firmware and PQ data come later from the installer out of h713-extract
# (107 §5, 108 §2/§6). They lie around in the working tree and in today's
# netboot root, so copying one along by accident is the most likely mistake
# -- hence a guard and not just a sentence in the plan.
#
# hy310-hdcp22.bin is explicitly first: HDCP key material. Today it sits in
# /srv/h713-rootfs/lib/firmware/ and must never reach the image.
FORBIDDEN_NAMES=(
	'hy310-hdcp22.bin'      # HDCP 2.2 -- key material, never into the image
	'hdcp_v22.bin'          # the same under the vendor name
	'h713-arisc.bin'        # ARISC firmware, vendor (108 §2) -> installer
	'hy310-edid.bin'        # read out of the stock -> installer
	'hy310-edid-nodc.bin'
	'msp-patch.bin'         # MSP DSP patch, vendor -> installer
	'fmacfw*'               # aic8800 WLAN firmware: NOT in the image, comes from
	'fmacfwbt*'             #   the installer out of the dump (h713-extract, 12.09.).
	                        #   The modules themselves (GPL) are in extra/, see step 2.
)
FORBIDDEN_PATHS=(
	'lib/firmware/h713'
	'lib/firmware/aic8800_fw'
	'usr/lib/firmware/h713'
)

blob_guard() {
	local tree=$1 found=0 n p hit
	for n in "${FORBIDDEN_NAMES[@]}"; do
		while IFS= read -r hit; do
			warn "FORBIDDEN in the tree: ${hit#"$tree"}"
			found=1
		done < <(find "$tree" -name "$n" -print 2>/dev/null)
	done
	for p in "${FORBIDDEN_PATHS[@]}"; do
		if [[ -e "$tree/$p" ]]; then
			warn "FORBIDDEN in the tree: /$p"
			found=1
		fi
	done
	# tvconfig has to be empty: since 107 §8 the path means ONLY the directory
	# with the extracted PQ files. The service configuration is called
	# /etc/h713/tv.conf and is something else.
	if [[ -d "$tree/etc/h713/tvconfig" ]] && [[ -n "$(ls -A "$tree/etc/h713/tvconfig")" ]]; then
		warn "FORBIDDEN: /etc/h713/tvconfig is not empty"
		found=1
	fi
	((found == 0)) || die "blob guard: the image carries files it must not carry (107 §5)"
	say "blob guard: clean (${#FORBIDDEN_NAMES[@]} names, ${#FORBIDDEN_PATHS[@]} paths checked, tvconfig empty)"
}

# FEATURES of boards/$H713_BOARD/board.env as the line /etc/h713/features
# carries ("features = NAME..."), or nothing when board.env leaves it unset
# (not recorded). A name outside FEATURE_NAMES is a typo and stops the build.
board_features() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got name
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1; [[ "${BOARD_ID:-}" == "$H713_BOARD" ]] || exit 1
		if [[ -n "$H713_VARIANT" ]]; then
			. "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
			[[ "${VARIANT:-}" == "$H713_VARIANT" ]] || exit 1
		fi
		[[ -z "${FEATURES+set}" ]] || printf 'features = %s' "$FEATURES" ) || \
		{ warn "H713_BOARD=$H713_BOARD${H713_VARIANT:+ H713_VARIANT=$H713_VARIANT}: board.env or" \
		       "variant.env missing, not sourceable or naming another board or variant"; return 1; }
	for name in ${got#features =}; do
		[[ " $FEATURE_NAMES " == *" $name "* ]] || \
			{ warn "boards/$H713_BOARD FEATURES: '$name' is not one of $FEATURE_NAMES"; return 1; }
	done
	printf '%s' "$got"
}

# HOSTNAME of boards/$H713_BOARD (variant.env over board.env), else the board's id - every image
# was "hy310" before, and two boxes in one network collided (TODO 5.18). RFC 1123 label, 1..63.
board_hostname() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${HOSTNAME_BOARD:-$BOARD_ID}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ "$got" =~ ^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$ ]] || \
		{ warn "boards/$H713_BOARD: HOSTNAME_BOARD '$got' is no host name (a-z 0-9 -, 1..63)"; return 1; }
	printf '%s' "$got"
}

# HOSTNAME_PRETTY of boards/$H713_BOARD (variant.env over board.env): the device's name for people, in /etc/machine-info as PRETTY_HOSTNAME.
# Other devices see it (bluez names the Bluetooth controller after it, over the network hostname). Unset: nothing is written, and the
# plain hostname stays the name. Letters, digits, spaces and . _ ( ) -, 1..63 characters; anything else stops the build.
board_hostname_pretty() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${HOSTNAME_PRETTY:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ -z "$got" || "$got" =~ ^[A-Za-z0-9][A-Za-z0-9\ ._\(\)-]{0,62}$ ]] || \
		{ warn "boards/$H713_BOARD: HOSTNAME_PRETTY '$got' is not a name (letters, digits, space . _ ( ) -, 1..63 characters)"; return 1; }
	printf '%s' "$got"
}

# PRETTY_HOSTNAME into the tree's /etc/machine-info, over an existing line of its own and beside any other line already there.
set_pretty_hostname() {
	local file="$1/etc/machine-info" name="$2"
	install -d -m 0755 "$1/etc"
	if [[ -f "$file" ]] && grep -q '^PRETTY_HOSTNAME=' "$file"; then
		sed -i "s/^PRETTY_HOSTNAME=.*/PRETTY_HOSTNAME=\"$name\"/" "$file"
	else
		printf 'PRETTY_HOSTNAME="%s"\n' "$name" >> "$file"
	fi
}

# KEYSTONE of boards/$H713_BOARD (variant.env over board.env): "key=value ..." over h713-keystone's
# defaults - the IIO name and axes of an accelerometer that is not the HY310's SC7A20, the throw
# ratio of other optics. Unset: the tool's defaults.
board_keystone() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env"
	( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${KEYSTONE:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
}

# IR_KEYS of boards/$H713_BOARD (variant.env over board.env): "SCANCODE=KEY_NAME" words, the keys of this board's IR remote that the shared kernel
# keymap gives another key (a source key that is the HY300's focus key there). etc/udev/rules.d/71-h713-ir-keys.rules, which udev's keyboard
# builtin applies to the IR receiver when it appears, like 70-h713-remote.rules does for OK and Menu. Empty: no file.
board_ir_keys() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got word
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${IR_KEYS:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	for word in $got; do
		[[ "$word" =~ ^0x[0-9a-fA-F]{1,6}=KEY_[A-Z0-9_]+$ ]] || \
			{ warn "boards/$H713_BOARD: IR_KEYS '$word' is not SCANCODE=KEY_NAME like 0x98=KEY_RECORD"; return 1; }
	done
	printf '%s' "$got"
}
set_ir_keys() {
	local tree="$1" words="$2" word code name lines=""
	for word in $words; do
		code=${word%%=*}; code=${code#0x}; name=${word#*=KEY_}
		lines+=" ENV{KEYBOARD_KEY_${code,,}}=\"${name,,}\","
	done
	install -d -m 0755 "$tree/etc/udev/rules.d"
	{
		echo "# Written by install-projekt.sh from IR_KEYS of the board ($words): keys of this board's IR remote that the shared kernel keymap"
		echo "# (rc-h713-fd02) gives another key. The properties first, the builtin on a line of its own (see 70-h713-remote.rules)."
		echo 'ACTION=="remove", GOTO="h713_ir_keys_end"'
		echo 'SUBSYSTEM!="input", GOTO="h713_ir_keys_end"'
		echo 'KERNEL!="event[0-9]*", GOTO="h713_ir_keys_end"'
		echo "ATTRS{name}==\"sunxi-ir\",${lines} ENV{.H713_IR_KEYS}=\"1\""
		echo 'ENV{.H713_IR_KEYS}=="1", IMPORT{builtin}="keyboard"'
		echo 'LABEL="h713_ir_keys_end"'
	} > "$tree/etc/udev/rules.d/71-h713-ir-keys.rules"
}

# VOLUME_CURVE of boards/$H713_BOARD (variant.env over board.env): "vendor" -- h713-tv takes the volume curve of the
# device's own audio_config.ini (the installer puts it into /etc/h713/tvconfig) -- or "builtin"; unset: nothing is written
# and h713-tv keeps its built-in curve, the HY310's. Another word stops the build.
board_volume_curve() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${VOLUME_CURVE:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ -z "$got" || "$got" == vendor || "$got" == builtin ]] || \
		{ warn "boards/$H713_BOARD: VOLUME_CURVE '$got' is neither vendor nor builtin"; return 1; }
	printf '%s' "$got"
}

# VOLUME_OFFSET_DB of boards/$H713_BOARD (variant.env over board.env): a number 0..9.5 -- h713-tv raises its volume curve by
# that many dB (the top ends at 0 dB). Unset: nothing is written and the curve stays as it is. Anything else stops the build.
board_volume_offset() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${VOLUME_OFFSET_DB:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ -z "$got" ]] || { [[ "$got" =~ ^[0-9]+(\.[0-9]+)?$ ]] && awk -v v="$got" 'BEGIN { exit !(v <= 9.5) }'; } || \
		{ warn "boards/$H713_BOARD: VOLUME_OFFSET_DB '$got' is not a number from 0 to 9.5"; return 1; }
	printf '%s' "$got"
}

# UNDER_PAGE of boards/$H713_BOARD (variant.env over board.env): "off" -- no black frame on the video plane under an
# opaque page, the output on the RGB channel alone (the HY320, whose mix rolls the RGB channel) -- or "black"; unset:
# nothing is written and h713-tv keeps its default, black. Another word stops the build.
board_under_page() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${UNDER_PAGE:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ -z "$got" || "$got" == black || "$got" == off ]] || \
		{ warn "boards/$H713_BOARD: UNDER_PAGE '$got' is neither black nor off"; return 1; }
	printf '%s' "$got"
}

# OSD_DIM of boards/$H713_BOARD (variant.env over board.env): a number 0.3..0.94 -- the opacity h713-osd's launcher page and the settings
# page draw what is not selected with (osd.conf `dim`; the default 0.42 is the mock-up's, calm on a monitor in a dark room). Unset: the file
# keeps the default. Anything else stops the build.
board_osd_dim() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${OSD_DIM:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	[[ -z "$got" ]] || { [[ "$got" =~ ^[0-9]*\.?[0-9]+$ ]] && awk -v v="$got" 'BEGIN { exit !(v >= 0.3 && v <= 0.94) }'; } || \
		{ warn "boards/$H713_BOARD: OSD_DIM '$got' is not a number from 0.3 to 0.94"; return 1; }
	printf '%s' "$got"
}

# FOCUS_HOMING and FOCUS_STEPS of boards/$H713_BOARD (variant.env over board.env), as "HOMING STEPS" with "-" for unset:
# FOCUS_HOMING=0 keeps the focus motor's reference run at probe off (/etc/modprobe.d/h713-focus.conf, hy310_focus_motor
# homing=0), FOCUS_STEPS=N (1..100) is h713-keys' focus_steps, the travel of one press of a focus key. Unset: the driver
# homes, a press is keys.conf's 20. Another value stops the build.
board_focus() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got h s
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s %s' "${FOCUS_HOMING:--}" "${FOCUS_STEPS:--}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	read -r h s <<< "$got"
	[[ "$h" == - || "$h" == 0 || "$h" == 1 ]] || { warn "boards/$H713_BOARD: FOCUS_HOMING '$h' is neither 0 nor 1"; return 1; }
	[[ "$s" == - ]] || { [[ "$s" =~ ^[0-9]+$ ]] && ((s >= 1 && s <= 100)); } || \
		{ warn "boards/$H713_BOARD: FOCUS_STEPS '$s' is not 1..100"; return 1; }
	printf '%s %s' "$h" "$s"
}

# LAUNCHER_KEYS of boards/$H713_BOARD (variant.env over board.env): the kernel key names that open and close the launcher (keys.conf
# launcher_keys, default KEY_HOMEPAGE). Unset: the file keeps its default. Only keys that open the launcher and have no other meaning:
# KEY_HOMEPAGE and the names h713-settings knows as launcher keys (its launcher_keys_load, all of them in h713-keys' CODES table); a
# key with a meaning of its own (power, volume, the arrows) would lose it, and a name h713-keys does not know makes it reject the
# whole line. Anything else stops the build.
board_launcher_keys() {
	local env="$PROJECT_ROOT/boards/$H713_BOARD/board.env" got word
	local allowed=" KEY_HOMEPAGE KEY_RECORD KEY_MENU KEY_F3 KEY_F6 KEY_SEARCH KEY_VOICECOMMAND KEY_MICMUTE "
	got=$( set +u; . "$env" >/dev/null 2>&1 || exit 1
		[[ -z "$H713_VARIANT" ]] || . "${env%/board.env}/variants/$H713_VARIANT/variant.env" >/dev/null 2>&1 || exit 1
		printf '%s' "${LAUNCHER_KEYS:-}" ) || { warn "boards/$H713_BOARD: board.env not sourceable"; return 1; }
	for word in $got; do
		[[ "$word" =~ ^KEY_[A-Z0-9_]+$ ]] || \
			{ warn "boards/$H713_BOARD: LAUNCHER_KEYS '$word' is not a kernel key name like KEY_RECORD"; return 1; }
		[[ "$allowed" == *" $word "* ]] || \
			{ warn "boards/$H713_BOARD: LAUNCHER_KEYS '$word' is not a key that can open the launcher (one of:$allowed)"; return 1; }
	done
	printf '%s' "$got"
}

# launcher_keys into the tree's keys.conf. A launcher that Home does not open leaves Home to Kodi (its Home screen), so Kodi's keymap
# that sends Home to nothing (h713-home.xml, which only the launcher's Home needs) is taken out of the tree then.
set_launcher_keys() {
	local tree="$1" keys="$2" conf="$1/etc/h713/keys.conf"
	grep -q '^launcher_keys *=' "$conf" || return 1
	sed -i "s/^launcher_keys *=.*/launcher_keys = $keys/" "$conf"
	case " $keys " in
	*" KEY_HOMEPAGE "*) ;;
	*) rm -f -- "$tree/var/lib/h713-kodi/.kodi/userdata/keymaps/h713-home.xml" ;;
	esac
}

# /etc/h713/keystone.conf as the image carries it: the tool's defaults with the board's KEYSTONE over
# them. A key the tool does not have, or a value it cannot read, stops the build.
keystone_conf() {
	local over=""
	if [[ -n "$H713_BOARD" ]]; then over=$(board_keystone) || return 1; fi
	printf '# h713-keystone: the automatic after a move. after_move = off leaves the picture\n'
	printf '# alone and only logs a move; keystone or keystone+focus run the automatic ONCE\n'
	printf '# after the projector has moved and settled. The settings page writes this key.\n'
	[[ -z "$over" ]] || printf '# Board %s: KEYSTONE of boards/%s/board.env over the defaults.\n' "$H713_BOARD" "$H713_BOARD"
	# shellcheck disable=SC2086 # KEYSTONE is a list of key=value words
	python3 - "$H713_KS_SRC/h713-keystone" $over <<'PY'
import sys
from importlib.machinery import SourceFileLoader
m = SourceFileLoader("h713_keystone", sys.argv[1]).load_module()
parse = dict((name, p) for name, _, p in m.DEFAULTS)
over = {}
for pair in sys.argv[2:]:
    name, eq, value = pair.partition("=")
    if not eq or name not in parse:
        sys.exit("KEYSTONE: %s is not key=value of keystone.conf" % pair)
    try:
        parse[name](value)
    except ValueError as exc:
        sys.exit("KEYSTONE: %s: %s" % (pair, exc))
    over[name] = value
for name, default, _ in m.DEFAULTS:
    if name == "turn_to_wall":
        print("# degrees, -30..30: + when the RIGHT side of the picture is the higher one; the settings page writes it")
    print("%s = %s" % (name, over.get(name, default)))
PY
}

# ---------------------------------------------------------------------------
# Check the sources
# ---------------------------------------------------------------------------
check_sources() {
	local errors=0

	if [[ -x "$H713_TV_BIN" ]]; then
		local kind; kind=$(file -b "$H713_TV_BIN" 2>/dev/null || echo '?')
		case "$kind" in
		*aarch64*|*ARM\ aarch64*) : ;;
		'?') warn "file(1) is missing -- the architecture of h713-tv is unchecked" ;;
		*) warn "h713-tv is NOT aarch64: $kind"; errors=1 ;;
		esac
	else
		warn "h713-tv is missing: $H713_TV_BIN"
		info "cross-build it:  make -C ${H713_TV_SRC#"$PROJECT_ROOT"/} cross"
		info "  (host clang against /srv/h713-rootfs as the sysroot -- see the Makefile)"
		errors=1
	fi

	local f
	for f in h713-tv@.service 99-h713-tv.rules gamma-standard.bin h713-tv.tmpfiles; do
		[[ -r "$H713_TV_SRC/$f" ]] || { warn "missing: $H713_TV_SRC/$f"; errors=1; }
	done

	if [[ -x "$H713_OSD_BIN" ]]; then
		local okind; okind=$(file -b "$H713_OSD_BIN" 2>/dev/null || echo '?')
		case "$okind" in
		*aarch64*|*ARM\ aarch64*) : ;;
		'?') warn "file(1) is missing -- the architecture of h713-osd is unchecked" ;;
		*) warn "h713-osd is NOT aarch64: $okind"; errors=1 ;;
		esac
	else
		warn "h713-osd is missing: $H713_OSD_BIN"
		info "cross-build it:  make -C ${H713_OSD_SRC#"$PROJECT_ROOT"/} cross SYSROOT=..."
		errors=1
	fi
	if [[ -x "$H713_SETTINGS_BIN" ]]; then
		local skind; skind=$(file -b "$H713_SETTINGS_BIN" 2>/dev/null || echo '?')
		case "$skind" in
		*aarch64*|*ARM\ aarch64*) : ;;
		'?') warn "file(1) is missing -- the architecture of h713-settings is unchecked" ;;
		*) warn "h713-settings is NOT aarch64: $skind"; errors=1 ;;
		esac
	else
		warn "h713-settings is missing: $H713_SETTINGS_BIN"
		info "cross-build it:  make -C ${H713_SETTINGS_SRC#"$PROJECT_ROOT"/} cross SYSROOT=..."
		errors=1
	fi
	for f in "$H713_OSD_SRC/h713-osd.service" "$H713_OSD_SRC/osd.conf" "$H713_OSD_SRC/README.md" \
		 "$H713_KEYS_SRC/h713-keys.service" "$H713_KEYS_SRC/keys.conf" "$H713_KEYS_SRC/README.md" "$H713_KEYS_SRC/70-h713-remote.rules"; do
		[[ -r "$f" ]] || { warn "missing: $f"; errors=1; }
	done
	[[ -x "$H713_KEYS_SRC/h713-keys" ]] || { warn "missing: $H713_KEYS_SRC/h713-keys"; errors=1; }

	if [[ -d "$MODROOT/lib/modules" ]]; then
		local rel
		rel=$(ls -1 "$MODROOT/lib/modules" | head -1)
		[[ -n "$rel" ]] || { warn "no kernel release in $MODROOT/lib/modules"; errors=1; }
	else
		warn "module tree is missing: $MODROOT/lib/modules"
		errors=1
	fi

	[[ -x "$H713_PQ_SRC/h713-pq" ]] || { warn "missing: $H713_PQ_SRC/h713-pq"; errors=1; }
	[[ -d "$H713_PQ_SRC/h713_pq" ]] || { warn "missing: $H713_PQ_SRC/h713_pq/"; errors=1; }

	[[ -x "$H713_FOCUS_SRC/h713-focus" ]] || \
		{ warn "missing: $H713_FOCUS_SRC/h713-focus"; errors=1; }
	[[ -x "$H713_CAM_SRC/h713-cam" ]] || \
		{ warn "missing: $H713_CAM_SRC/h713-cam"; errors=1; }
	[[ -x "$H713_AF_SRC/h713-autofocus" ]] || \
		{ warn "missing: $H713_AF_SRC/h713-autofocus"; errors=1; }
	if [[ -x "$H713_WARP_BIN" ]]; then
		local wkind; wkind=$(file -b "$H713_WARP_BIN" 2>/dev/null || echo aarch64)
		case "$wkind" in
		*aarch64*) : ;;
		*) warn "h713-warp is NOT aarch64: $wkind"; errors=1 ;;
		esac
	else
		warn "missing: $H713_WARP_BIN (make -C ${H713_WARP_SRC#"$PROJECT_ROOT"/} cross ...)"; errors=1
	fi
	[[ -f "$H713_WARP_SRC/h713-warp.service" && -f "$H713_WARP_SRC/warp.conf.example" ]] || \
		{ warn "missing: h713-warp.service or warp.conf.example in $H713_WARP_SRC"; errors=1; }
	[[ -x "$H713_KS_SRC/h713-keystone" && -d "$H713_KS_SRC/model" && -f "$H713_KS_SRC/h713-keystone-auto.service" ]] || \
		{ warn "missing: h713-keystone, model/ or h713-keystone-auto.service in $H713_KS_SRC"; errors=1; }
	[[ -x "$H713_PANEL_SRC/h713-panel" && -f "$H713_PANEL_SRC/page.html" && -f "$H713_PANEL_SRC/h713-panel.service" ]] || \
		{ warn "missing: h713-panel, page.html or h713-panel.service in $H713_PANEL_SRC"; errors=1; }
	[[ -f "$H713_KS_SRC/99-h713-keystone.rules" ]] || { warn "missing: $H713_KS_SRC/99-h713-keystone.rules"; errors=1; }
	[[ -x "$H713_FEATURES_SRC/h713-features" && -f "$H713_FEATURES_SRC/h713-features.service" ]] || \
		{ warn "missing: h713-features or h713-features.service in $H713_FEATURES_SRC"; errors=1; }
	[[ -x "$H713_CPUFREQ_SRC/h713-cpufreq" && -f "$H713_CPUFREQ_SRC/h713-cpufreq.service" ]] || \
		{ warn "missing: h713-cpufreq or h713-cpufreq.service in $H713_CPUFREQ_SRC"; errors=1; }
	[[ -x "$H713_LAMP_SRC/h713-lamp" && -f "$H713_LAMP_SRC/h713-lamp.service" ]] || \
		{ warn "missing: h713-lamp or h713-lamp.service in $H713_LAMP_SRC"; errors=1; }
	if [[ -n "$H713_BOARD" ]] && ! board_features >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_hostname >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_hostname_pretty >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_volume_curve >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_volume_offset >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_focus >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_osd_dim >/dev/null; then errors=1; fi
	if [[ -x "$H713_KS_SRC/h713-keystone" ]] && ! keystone_conf >/dev/null; then errors=1; fi
	if [[ -n "$H713_BOARD" ]] && ! board_launcher_keys >/dev/null; then errors=1; fi
	if [[ -n "$H713_CRUST_BIN" ]]; then
		[[ -f "$H713_CRUST_BIN" && -n "$H713_BOARD" ]] || \
			{ warn "H713_CRUST_BIN=$H713_CRUST_BIN: missing, or no H713_BOARD to name it after"; errors=1; }
	fi
	if [[ -n "$H713_BOARD" ]] && ! board_ir_keys >/dev/null; then errors=1; fi
	if ((H713_STANDBY)); then
		[[ -n "$H713_CRUST_BIN" ]] || { warn "H713_STANDBY=1 without H713_CRUST_BIN: no standby without crust"; errors=1; }
	fi
	[[ -x "$H713_POWER_SRC/h713-power" && -f "$H713_POWER_SRC/h713-power.service" && -f "$H713_POWER_SRC/power.conf" ]] || \
		{ warn "missing: h713-power, h713-power.service or power.conf in $H713_POWER_SRC"; errors=1; }
	[[ -x "$H713_POWER_SRC/h713-mips-restart" ]] || \
		{ warn "missing: $H713_POWER_SRC/h713-mips-restart (without it the picture stays off after a standby)"; errors=1; }
	[[ -x "$H713_POWER_SRC/h713-mode" && -f "$H713_POWER_SRC/h713-sleep-pre.service" && -f "$H713_POWER_SRC/h713-sleep-post.service" ]] || \
		{ warn "missing: h713-mode, h713-sleep-pre.service or h713-sleep-post.service in $H713_POWER_SRC"; errors=1; }
	if [[ -x "$H713_AF_BIN" ]]; then
		local afkind; afkind=$(file -b "$H713_AF_BIN" 2>/dev/null || echo aarch64)
		case "$afkind" in
		*aarch64*) : ;;
		*) warn "h713-afmetric is NOT aarch64: $afkind"; errors=1 ;;
		esac
	else
		warn "h713-afmetric is missing: $H713_AF_BIN -- h713-autofocus will measure in Python (slower, same numbers)"
		info "cross-build it:  make -C ${H713_AF_SRC#"$PROJECT_ROOT"/} cross"
	fi
	for ko in aic8800_bsp aic8800_fdrv; do
		[[ -f "$AIC8800_MODULES/$ko.ko" ]] || \
			{ warn "missing: $AIC8800_MODULES/$ko.ko (build/build.sh aic8800)"; errors=1; }
	done

	return $errors
}

# ---------------------------------------------------------------------------
# Dry run
# ---------------------------------------------------------------------------
if ((DRY_RUN)); then
	printf '    project parts (install-projekt.sh --dry-run)\n'
	check_sources || warn "sources incomplete -- the real run would stop here"
	local_rel=$(ls -1 "$MODROOT/lib/modules" 2>/dev/null | head -1 || true)
	if [[ -z "$H713_BOARD" ]]; then DRY_FEAT="not written (no H713_BOARD: the nodes decide)"
	elif f=$(board_features 2>/dev/null); then DRY_FEAT="board = $H713_BOARD, ${f:-features not recorded}"
	else DRY_FEAT="refused: boards/$H713_BOARD/board.env is not usable"; fi
	cat <<EOF
    1. h713-tv
       ${H713_TV_BIN#"$PROJECT_ROOT"/}
           -> /usr/local/sbin/h713-tv                     0755
       h713-tv@.service   -> /etc/systemd/system/          0644
       99-h713-tv.rules   -> /etc/udev/rules.d/            0644
       gamma-standard.bin  -> /usr/local/share/h713-tv/    0644
       h713-tv.tmpfiles    -> /etc/tmpfiles.d/h713-tv.conf 0644
       README.md           -> /usr/local/share/doc/h713-tv/
       (no systemctl enable: the unit has no [Install] section, it is started
        by the udev rule through SYSTEMD_WANTS)
    2. kernel modules
       ${MODROOT#"$PROJECT_ROOT"/}/lib/modules/${local_rel:-<release>}
           -> /lib/modules/${local_rel:-<release>}   ($(find "$MODROOT" -name '*.ko*' 2>/dev/null | wc -l) modules,
              $(du -sh "$MODROOT" 2>/dev/null | cut -f1))
       ${AIC8800_MODULES#"$PROJECT_ROOT"/}/{aic8800_bsp,aic8800_fdrv}.ko
           -> /lib/modules/${local_rel:-<release>}/extra/   (WLAN, out-of-tree;
              btlpm stays out: no BT firmware in the dump)
       then depmod -b
       (the symlink build -> /work/mainline/build/... stays OUT)
    3. h713-pq
       ${H713_PQ_SRC#"$PROJECT_ROOT"/}/{h713-pq,h713_pq/}
           -> /usr/local/lib/h713-pq/, symlink /usr/local/bin/h713-pq
       (pure Python, standard library; reads /etc/h713/tvconfig)
    4. h713-focus
       ${H713_FOCUS_SRC#"$PROJECT_ROOT"/}/h713-focus
           -> /usr/local/bin/h713-focus                   0755
       README.md           -> /usr/local/share/doc/h713-focus/
       (one file, pure Python; drives the focus motor by hand.
        NO blacklist for hy310_focus_motor -- since patch 0156 homing is off
        by default, loading it moves nothing.)
    5. h713-cam
       ${H713_CAM_SRC#"$PROJECT_ROOT"/}/h713-cam
           -> /usr/local/bin/h713-cam                     0755
       README.md           -> /usr/local/share/doc/h713-cam/
       (one file, pure Python; probe/controls/get/set/grab on the internal
        UVC camera. uvcvideo comes out of the module tree, step 2.)
    5b. h713-autofocus
       ${H713_AF_SRC#"$PROJECT_ROOT"/}/h713-autofocus
           -> /usr/local/bin/h713-autofocus               0755
    5c. h713-warp
       ${H713_WARP_BIN#"$PROJECT_ROOT"/}
           -> /usr/local/bin/h713-warp                    0755
       h713-warp.service  -> /etc/systemd/system/ + multi-user.target.wants/
       warp.conf.example  -> /etc/h713/warp.conf (warp = on)  0644
    5d. h713-keystone
       ${H713_KS_SRC#"$PROJECT_ROOT"/}/{h713-keystone,model/}
           -> /usr/local/lib/h713-keystone/, /usr/local/bin/h713-keystone -> ../lib/...
       h713-keystone-auto.service -> /etc/systemd/system/ + multi-user.target.wants/
       /etc/h713/keystone.conf with the tool's defaults${H713_BOARD:+ and boards/$H713_BOARD KEYSTONE} (after_move = off)
    5e. h713-panel
       ${H713_PANEL_SRC#"$PROJECT_ROOT"/}/{h713-panel,page.html}
           -> /usr/local/lib/h713-panel/                  0755 / 0644
       h713-panel.service -> /etc/systemd/system/ + multi-user.target.wants/
       (one file, pure Python; the stock autofocus search rebuilt: chessboard
        on /dev/fb0, camera frames, focus motor cmd 1/2. Q6, 22.09.2026.)
       ${H713_AF_BIN#"$PROJECT_ROOT"/}
           -> /usr/local/bin/h713-afmetric               0755, if it exists
       (the metric in C, cross-built; without it the tool falls back to
        Python and says so on every run. Q11, 22.09.2026.)
    5g. h713-features
       h713-features -> /usr/local/bin/, h713-features.service enabled
       /etc/h713/features: $DRY_FEAT
    5h. crust and the standby
       ${H713_CRUST_BIN:-no crust image} -> /lib/firmware/${H713_BOARD:-<board>}-crust.bin
       ARISC: $( [[ -n "$H713_CRUST_BIN" ]] && ! ((H713_STANDBY)) && echo "the vendor firmware by default - /etc/modprobe.d/h713-arisc.conf firmware=vendor, crust experimental" || echo "what the device tree names (no h713-arisc.conf)")
       standby: $( ((H713_STANDBY)) && echo "offered - sleep.conf.d mem/deep, h713-power enabled,
                /usr/local/sbin/h713-mips-restart (the picture after a standby)" || echo "not offered - AllowSuspend=no (overlay)")
    5i. h713-keys, h713-osd
       h713-keys -> /usr/local/sbin/, h713-keys.service enabled, /etc/h713/keys.conf (if none)
       70-h713-remote.rules -> /etc/udev/rules.d/ (the remote's OK and Menu as KEY_ENTER and KEY_COMPOSE)
       ${H713_OSD_BIN#"$PROJECT_ROOT"/}
           -> /usr/local/sbin/h713-osd, h713-osd.service enabled, /etc/h713/osd.conf (if none)
       README.md of both -> /usr/local/share/doc/h713-keys/, /usr/local/share/doc/h713-osd/
       ${H713_SETTINGS_BIN#"$PROJECT_ROOT"/} -> /usr/local/bin/h713-settings (the settings page, started by the launcher's
           entry launcher.d/50-settings.conf of the desktop profile), README.md -> /usr/local/share/doc/h713-settings/
    5j. h713-cpufreq
       h713-cpufreq -> /usr/local/sbin/, h713-cpufreq.service enabled (rate limit 20 ms, GPU
       interrupt threads SCHED_OTHER - the table in the script)
    5k. h713-lamp
       h713-lamp -> /usr/local/sbin/, h713-lamp.service enabled (sets the mode kept in
       /etc/h713/lamp.conf; nothing on a board without lamp modes)
    6. blob guard
       Stop if one of these files is in the tree:
       ${FORBIDDEN_NAMES[*]}
       or one of these directories: ${FORBIDDEN_PATHS[*]}
       or /etc/h713/tvconfig is not empty.
EOF
	exit 0
fi

# ===========================================================================
# Real run
# ===========================================================================
[[ -d "$TREE/etc" && -d "$TREE/usr" ]] || die "this does not look like a rootfs: $TREE"
check_sources || die "sources incomplete (see above)"

# --- 1. h713-tv -----------------------------------------------------------
say "h713-tv"
install -D -m 0755 "$H713_TV_BIN"                     "$TREE/usr/local/sbin/h713-tv"
install -D -m 0644 "$H713_TV_SRC/h713-tv@.service"   "$TREE/etc/systemd/system/h713-tv@.service"
install -D -m 0644 "$H713_TV_SRC/99-h713-tv.rules"   "$TREE/etc/udev/rules.d/99-h713-tv.rules"
install -D -m 0644 "$H713_TV_SRC/gamma-standard.bin"  "$TREE/usr/local/share/h713-tv/gamma-standard.bin"
# the directory "ctl mute" is kept in over a restart of h713-tv (not over a boot)
install -D -m 0644 "$H713_TV_SRC/h713-tv.tmpfiles"    "$TREE/etc/tmpfiles.d/h713-tv.conf"
[[ -r "$H713_TV_SRC/README.md" ]] && \
	install -D -m 0644 "$H713_TV_SRC/README.md" "$TREE/usr/local/share/doc/h713-tv/README.md"
# An old h713-tv.service (non-template) would be a doppelganger -- the same
# move as in the Makefile target install-data.
rm -f "$TREE/etc/systemd/system/h713-tv.service"
info "/usr/local/sbin/h713-tv ($(stat -c %s "$TREE/usr/local/sbin/h713-tv") B), unit, udev rule, gamma-standard.bin, tmpfiles"
# the board's volume curve (board.env VOLUME_CURVE), into the overlay's tv.conf; the last line of tv.conf wins
if [[ -n "$H713_BOARD" ]]; then
	VC=$(board_volume_curve) || die "boards/$H713_BOARD: VOLUME_CURVE not usable (see above)"
	if [[ -n "$VC" ]]; then
		printf '\n# board %s (board.env VOLUME_CURVE): the volume curve\nvolume_curve = %s\n' "$H713_BOARD" "$VC" \
			>> "$TREE/etc/h713/tv.conf"
		info "tv.conf: volume_curve = $VC (board $H713_BOARD)"
	fi
	VO=$(board_volume_offset) || die "boards/$H713_BOARD: VOLUME_OFFSET_DB not usable (see above)"
	if [[ -n "$VO" ]]; then
		printf '\n# board %s (VOLUME_OFFSET_DB): the volume curve raised, ending at 0 dB\nvolume_offset_db = %s\n' "$H713_BOARD" "$VO" \
			>> "$TREE/etc/h713/tv.conf"
		info "tv.conf: volume_offset_db = $VO (board $H713_BOARD)"
	fi
	UP=$(board_under_page) || die "boards/$H713_BOARD: UNDER_PAGE not usable (see above)"
	if [[ -n "$UP" ]]; then
		printf '\n# board %s (board.env UNDER_PAGE): under an opaque page\nunder_page = %s\n' "$H713_BOARD" "$UP" \
			>> "$TREE/etc/h713/tv.conf"
		info "tv.conf: under_page = $UP (board $H713_BOARD)"
	fi
fi
# No enable: h713-tv@.service deliberately has no [Install] section. The hdmirx
# probe runs asynchronously (EDID/HPD over ten seconds), a start "at boot"
# would be a race. The udev rule starts the instance as soon as /dev/videoN
# appears.

# --- 2. kernel modules -----------------------------------------------------
say "kernel modules"
KREL=$(ls -1 "$MODROOT/lib/modules" | head -1)
SRC_MOD="$MODROOT/lib/modules/$KREL"
DST_MOD="$TREE/lib/modules/$KREL"
rm -rf "$DST_MOD"
install -d "$DST_MOD"
# --exclude build/source: those are symlinks into the container's build
# directory tree (/work/mainline/build/linux-...). In the image they would be
# dead links, and they are the path along which half a kernel tree wanders in
# by accident.
tar -C "$SRC_MOD" --exclude=./build --exclude=./source -cf - . | \
	tar -C "$DST_MOD" --no-same-owner -xf -
# Belt and braces: should some version of tar read the exclusions differently,
# they are gone here anyway.
rm -f "$DST_MOD/build" "$DST_MOD/source"
KO_N=$(find "$DST_MOD" -name '*.ko*' | wc -l)
((KO_N > 0)) || die "no modules copied to $DST_MOD"

# aic8800 (WLAN), built out of tree. Into extra/, where depmod expects foreign
# modules. Only bsp + fdrv: btlpm is Bluetooth, and its firmware is not in the
# vendor dump (doku/60-offen, section "WLAN und Bluetooth").
# Check the vermagic: a module built against another tree either does not load
# or -- worse -- loads and does not match. Compared against an in-tree module
# of the same modroot.
vermagic() { modinfo -F vermagic "$1" 2>/dev/null || strings -n 8 "$1" | sed -n 's/^vermagic=//p' | head -1; }
ref_ko=$(find "$DST_MOD" -name '*.ko' -print -quit)
ref_vm=$(vermagic "$ref_ko")
install -d "$DST_MOD/extra"
for ko in aic8800_bsp aic8800_fdrv; do
	src="$AIC8800_MODULES/$ko.ko"
	[[ -f "$src" ]] || die "$src is missing -- build/build.sh aic8800 (against the same kernel tree as $MODROOT)"
	vm=$(vermagic "$src")
	[[ "$vm" == "$ref_vm" ]] || die "$ko.ko: vermagic '$vm' does not fit the module tree ('$ref_vm') -- build it against the same kernel"
	install -m 0644 "$src" "$DST_MOD/extra/$ko.ko"
done
info "aic8800_bsp + aic8800_fdrv into extra/ (vermagic: $ref_vm)"
# Recompute depmod: the modules.dep from the build names paths of the build place.
if command -v depmod >/dev/null 2>&1; then
	depmod -b "$TREE" "$KREL"
	info "depmod -b: $(wc -l < "$DST_MOD/modules.dep") lines in modules.dep"
else
	warn "depmod is missing -- modules.dep stays the one from the build (package kmod)"
fi
info "$KO_N modules, release $KREL, $(du -sh "$DST_MOD" | cut -f1)"

# --- 3. h713-pq -----------------------------------------------------------
say "h713-pq"
PQ_DST="$TREE/usr/local/lib/h713-pq"
rm -rf "$PQ_DST"
install -d -m 0755 "$PQ_DST"
install -m 0755 "$H713_PQ_SRC/h713-pq" "$PQ_DST/h713-pq"
# The host's __pycache__ has no business here (x86 bytecode paths, and it would
# be made again on the first run anyway).
tar -C "$H713_PQ_SRC" --exclude=__pycache__ -cf - h713_pq | tar -C "$PQ_DST" -xf -
# The TSE reader (h713_pq/tse.py) loads the project's one TFD walk, tools/tse_dump.py,
# and looks for it next to the package on a device (Q2). Without it "--source tse"
# fails with a clear message; with it the board's own gamma curve is one command away.
install -m 0644 "$PROJECT_ROOT/tools/tse_dump.py" "$PQ_DST/h713_pq/tse_dump.py"
[[ -r "$H713_PQ_SRC/README.md" ]] && \
	install -D -m 0644 "$H713_PQ_SRC/README.md" "$TREE/usr/local/share/doc/h713-pq/README.md"
# The entry point does sys.path.insert(0, Path(__file__).resolve().parent);
# resolve() follows the symlink, so it finds the package in /usr/local/lib.
install -d "$TREE/usr/local/bin"
ln -sfn ../lib/h713-pq/h713-pq "$TREE/usr/local/bin/h713-pq"
# Compatibility: the old names stay reachable as symlinks (113 B.4). Only the
# programs, not the unit -- a unit symlink would be an alias and would give two
# names for the same service.
ln -sfn h713-tv                "$TREE/usr/local/sbin/hy310-tv"
ln -sfn h713-pq                "$TREE/usr/local/bin/hy310-pq"
info "/usr/local/lib/h713-pq + symlink /usr/local/bin/h713-pq ($(du -sh "$PQ_DST" | cut -f1))"

# --- 4. h713-focus ---------------------------------------------------------
say "h713-focus"
install -d -m 0755 "$TREE/usr/local/bin"
install -m 0755 "$H713_FOCUS_SRC/h713-focus" "$TREE/usr/local/bin/h713-focus"
[[ -r "$H713_FOCUS_SRC/README.md" ]] && \
	install -D -m 0644 "$H713_FOCUS_SRC/README.md" \
		"$TREE/usr/local/share/doc/h713-focus/README.md"
# The earlier name in the old tree was simply "focus" (legacy/tools/focus).
# There is deliberately NO symlink for it: the old script drove with cmd 1/2
# and without any check; whoever calls it from a script should notice the
# difference instead of inheriting it.
info "/usr/local/bin/h713-focus ($(wc -l < "$H713_FOCUS_SRC/h713-focus") lines)"

# --- 5. h713-cam -----------------------------------------------------------
say "h713-cam"
install -m 0755 "$H713_CAM_SRC/h713-cam" "$TREE/usr/local/bin/h713-cam"
[[ -r "$H713_CAM_SRC/README.md" ]] && \
	install -D -m 0644 "$H713_CAM_SRC/README.md" \
		"$TREE/usr/local/share/doc/h713-cam/README.md"
# Without uvcvideo in the module tree h713-cam says so itself -- but the build
# should say it earlier than the device does.
if ! find "$DST_MOD" -name 'uvcvideo.ko*' -print -quit | grep -q .; then
	warn "uvcvideo.ko is missing from the module tree $MODROOT -- h713-cam will then find no camera"
fi
info "/usr/local/bin/h713-cam ($(wc -l < "$H713_CAM_SRC/h713-cam") lines)"

# --- 5b. h713-autofocus ----------------------------------------------------
say "h713-autofocus"
install -m 0755 "$H713_AF_SRC/h713-autofocus" "$TREE/usr/local/bin/h713-autofocus"
info "/usr/local/bin/h713-autofocus ($(wc -l < "$H713_AF_SRC/h713-autofocus") lines)"
if [[ -x "$H713_AF_BIN" ]]; then
	install -m 0755 "$H713_AF_BIN" "$TREE/usr/local/bin/h713-afmetric"
	info "/usr/local/bin/h713-afmetric (the metric in C, $(du -h "$H713_AF_BIN" | cut -f1))"
else
	warn "no h713-afmetric in the image -- the search will measure in Python"
fi

# --- 5c. h713-warp ---------------------------------------------------------
# The keystone warp: the GPU path behind keystone and zoom. Enabled, and
# warp = on: it stays in bypass (no GPU, the ring shows) while the corners
# and the zoom are neutral, so a fresh image costs nothing until a corner is
# pulled. It needs libEGL/libGLESv2 from the mesa stage (build-rootfs.sh
# --mesa); without them "ctl on" is refused by name and the ring stays.
say "h713-warp"
install -m 0755 "$H713_WARP_BIN" "$TREE/usr/local/bin/h713-warp"
install -m 0644 "$H713_WARP_SRC/h713-warp.service" "$TREE/etc/systemd/system/h713-warp.service"
mkdir -p "$TREE/etc/systemd/system/multi-user.target.wants" "$TREE/etc/h713"
ln -sfn ../h713-warp.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-warp.service"
if [[ ! -f "$TREE/etc/h713/warp.conf" ]]; then
	sed 's/^warp *=.*/warp  = on/' "$H713_WARP_SRC/warp.conf.example" > "$TREE/etc/h713/warp.conf"
	chmod 0644 "$TREE/etc/h713/warp.conf"
	info "/etc/h713/warp.conf (warp = on, corners neutral)"
else
	info "/etc/h713/warp.conf kept"
fi
info "/usr/local/bin/h713-warp ($(du -h "$H713_WARP_BIN" | cut -f1)), h713-warp.service enabled"
[[ -f "$TREE/usr/local/lib/libEGL.so.1" || -f "$TREE/usr/lib/aarch64-linux-gnu/libEGL.so.1" ]] || \
	warn "no libEGL.so.1 in the tree -- the warp will refuse until build-rootfs.sh --mesa put the stage in"

# --- 5d. h713-keystone -----------------------------------------------------
# The automatic (accelerometer -> corners) and its watch unit. The unit is
# enabled from the first boot and does nothing while after_move = off, which
# is the default in keystone.conf; the settings page's "after move" buttons
# write that key. The choice is stored like every other setting.
say "h713-keystone"
mkdir -p "$TREE/usr/local/lib/h713-keystone"
install -m 0755 "$H713_KS_SRC/h713-keystone" "$TREE/usr/local/lib/h713-keystone/h713-keystone"
rm -rf "$TREE/usr/local/lib/h713-keystone/model"
cp -r "$H713_KS_SRC/model" "$TREE/usr/local/lib/h713-keystone/model"
find "$TREE/usr/local/lib/h713-keystone/model" -name '__pycache__' -type d -prune -exec rm -rf {} +
ln -sfn ../lib/h713-keystone/h713-keystone "$TREE/usr/local/bin/h713-keystone"
install -m 0644 "$H713_KS_SRC/h713-keystone-auto.service" "$TREE/etc/systemd/system/h713-keystone-auto.service"
ln -sfn ../h713-keystone-auto.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-keystone-auto.service"
install -D -m 0644 "$H713_KS_SRC/99-h713-keystone.rules" "$TREE/etc/udev/rules.d/99-h713-keystone.rules"
if [[ ! -f "$TREE/etc/h713/keystone.conf" ]]; then
	keystone_conf > "$TREE/etc/h713/keystone.conf" || die "/etc/h713/keystone.conf: boards/$H713_BOARD KEYSTONE not usable (see above)"
	chmod 0644 "$TREE/etc/h713/keystone.conf"
	info "/etc/h713/keystone.conf (the tool's defaults${H713_BOARD:+ with boards/$H713_BOARD KEYSTONE}, after_move = off)"
else
	info "/etc/h713/keystone.conf kept"
fi
info "/usr/local/lib/h713-keystone/{h713-keystone,model/}, h713-keystone-auto.service enabled"

# --- 5e. h713-panel --------------------------------------------------------
# The settings page on port 8080 for a phone or a browser; it makes its password at the first start
# (the LAN is the projector's). Enabled.
say "h713-panel"
mkdir -p "$TREE/usr/local/lib/h713-panel"
install -m 0755 "$H713_PANEL_SRC/h713-panel" "$TREE/usr/local/lib/h713-panel/h713-panel"
install -m 0644 "$H713_PANEL_SRC/page.html" "$TREE/usr/local/lib/h713-panel/page.html"
install -m 0644 "$H713_PANEL_SRC/h713-panel.service" "$TREE/etc/systemd/system/h713-panel.service"
ln -sfn ../h713-panel.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-panel.service"
ln -sfn ../lib/h713-panel/h713-panel "$TREE/usr/local/bin/h713-panel"      # for `h713-panel --show-password`
info "/usr/local/lib/h713-panel/{h713-panel,page.html}, symlink /usr/local/bin/h713-panel, h713-panel.service enabled (port 8080)"

# --- 5f. h713-remote-pair: bonds the stock BLE remote through bluez (FB-REMOTE);
# h713-remote-pair.service in the overlay (linked in build-rootfs.sh 4f) runs its watch.
say "h713-remote-pair"
install -m 0755 "$H713_REMOTE_SRC/h713-remote-pair" "$TREE/usr/local/sbin/h713-remote-pair"
info "/usr/local/sbin/h713-remote-pair"

# --- 5g. h713-features: what the board should have, against what it shows -
say "h713-features"
install -m 0755 "$H713_FEATURES_SRC/h713-features" "$TREE/usr/local/bin/h713-features"
install -m 0644 "$H713_FEATURES_SRC/h713-features.service" "$TREE/etc/systemd/system/h713-features.service"
ln -sfn ../h713-features.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-features.service"
if [[ -n "$H713_BOARD" ]]; then
	FEAT=$(board_features) || die "boards/$H713_BOARD: FEATURES not usable (see above)"
	printf '%s\n' "# The optional hardware of boards/$H713_BOARD (board.env FEATURES), written" \
		"# by install-projekt.sh. The device nodes decide what runs; h713-features" \
		"# compares the two at every boot. No features line: not recorded." \
		"board = $H713_BOARD" ${FEAT:+"$FEAT"} > "$TREE/etc/h713/features"
	chmod 0644 "$TREE/etc/h713/features"
	info "/etc/h713/features: board = $H713_BOARD, ${FEAT:-features not recorded}"
else
	rm -f "$TREE/etc/h713/features"
	info "no H713_BOARD: no /etc/h713/features, the nodes alone decide"
fi
if [[ -n "$H713_BOARD" ]]; then
	NAME=$(board_hostname) || die "boards/$H713_BOARD: no usable host name (see above)"
	printf '%s\n' "$NAME" > "$TREE/etc/hostname"
	sed -i "s/^127\.0\.1\.1[[:space:]].*/127.0.1.1\t$NAME/" "$TREE/etc/hosts"
	info "/etc/hostname, /etc/hosts: $NAME"
	PRETTY=$(board_hostname_pretty) || die "boards/$H713_BOARD: HOSTNAME_PRETTY not usable (see above)"
	if [[ -n "$PRETTY" ]]; then
		set_pretty_hostname "$TREE" "$PRETTY"
		info "/etc/machine-info: PRETTY_HOSTNAME=\"$PRETTY\" (what bluez and other devices call it)"
	fi
fi
info "/usr/local/bin/h713-features, h713-features.service enabled"

# --- 5h. crust and the standby ---------------------------------------------
# The overlay's sleep.conf.d/10-h713.conf forbids every suspend. Only an image built with
# --standby gets the version that allows suspend to RAM, deep only (s2idle would power the
# display domains down under the running MIPS), and h713-power on the power key.
if [[ -n "$H713_CRUST_BIN" ]]; then
	say "crust"
	install -D -m 0644 "$H713_CRUST_BIN" "$TREE/lib/firmware/$H713_BOARD-crust.bin"
	info "/lib/firmware/$H713_BOARD-crust.bin ($(stat -c %s "$H713_CRUST_BIN") B, sha256 $(sha256sum "$H713_CRUST_BIN" | cut -c1-16))"
	# The owner's decision of 22.10.2026: an image without the standby runs the vendor ARISC firmware from the
	# dump, and crust stays the experimental choice - with it the power supply hums in standby and when off
	# (TODO 2.42). The device tree still names crust; this option goes over it (kernel 0267), and
	# 'h713-arisc set crust' rewrites the line (docs/tools/h713-arisc.md). With --standby the image runs crust.
	if ! ((H713_STANDBY)); then
		install -d "$TREE/etc/modprobe.d"
		printf '%s\n' "# Written by install-projekt.sh: the ARISC runs the vendor firmware from your dump (no standby, a power-off" \
			"# ends in the power-on gate). crust, built with this image, is experimental: 'h713-arisc set crust'." \
			"options sun50i_h713_arisc firmware=vendor" > "$TREE/etc/modprobe.d/h713-arisc.conf"
		info "/etc/modprobe.d/h713-arisc.conf: firmware=vendor (crust experimental, h713-arisc set crust)"
	fi
fi
if ((H713_STANDBY)); then
	say "standby"
	printf '%s\n' "# Written by install-projekt.sh for an image built with --standby (docs/subsystems/standby.md):" \
		"# suspend to RAM through crust and nothing else. With MemorySleepMode=deep systemd refuses a" \
		"# suspend the kernel offers no [deep] for, instead of falling back to s2idle." \
		"[Sleep]" "AllowSuspend=yes" "SuspendState=mem" "MemorySleepMode=deep" "AllowHibernation=no" \
		"AllowSuspendThenHibernate=no" "AllowHybridSleep=no" > "$TREE/etc/systemd/sleep.conf.d/10-h713.conf"
	info "sleep.conf.d: mem, deep only"
	# Every way into the sleep ends the same way: the mode is remembered and ended before it, the picture path and
	# the mode come back after it. Not on an image that cannot suspend: there is no sleep to wrap.
	install -m 0644 "$H713_POWER_SRC/h713-sleep-pre.service" "$TREE/etc/systemd/system/h713-sleep-pre.service"
	install -m 0644 "$H713_POWER_SRC/h713-sleep-post.service" "$TREE/etc/systemd/system/h713-sleep-post.service"
	mkdir -p "$TREE/etc/systemd/system/sleep.target.wants" "$TREE/etc/systemd/system/suspend.target.wants"
	ln -sfn ../h713-sleep-pre.service "$TREE/etc/systemd/system/sleep.target.wants/h713-sleep-pre.service"
	ln -sfn ../h713-sleep-post.service "$TREE/etc/systemd/system/suspend.target.wants/h713-sleep-post.service"
	info "h713-sleep-pre.service (sleep.target) and h713-sleep-post.service (suspend.target) enabled"
fi
# h713-power on every image (TODO 2.38): the power key's 15 s countdown over the picture. It offers the
# standby only where the image allows suspend (the sleep.conf.d above) and crust is ready; elsewhere the
# countdown ends in a power-off.
install -m 0755 "$H713_POWER_SRC/h713-power" "$TREE/usr/local/sbin/h713-power"
# The standby parks the display MIPS and the kernel does not start it again: h713-mode sleep-post
# (h713-sleep-post.service) runs this after every sleep when sun50i-h713-mips says parked (docs/tools/h713-power.md).
install -m 0755 "$H713_POWER_SRC/h713-mips-restart" "$TREE/usr/local/sbin/h713-mips-restart"
install -m 0755 "$H713_POWER_SRC/h713-mode" "$TREE/usr/local/sbin/h713-mode"
install -m 0644 "$H713_POWER_SRC/h713-power.service" "$TREE/etc/systemd/system/h713-power.service"
# h713-tv@.service names it as OnFailure: one MIPS reload per boot when h713-tv gave up (TODO 2.63)
install -m 0644 "$H713_POWER_SRC/h713-tv-rescue.service" "$TREE/etc/systemd/system/h713-tv-rescue.service"
ln -sfn ../h713-power.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-power.service"
[[ -f "$TREE/etc/h713/power.conf" ]] || install -m 0644 "$H713_POWER_SRC/power.conf" "$TREE/etc/h713/power.conf"
info "/usr/local/sbin/h713-power, h713-power.service enabled, /etc/h713/power.conf"
info "/usr/local/sbin/h713-mips-restart and h713-mode (h713-sleep-post starts the parked MIPS with it after a sleep)"

# --- 5i. h713-keys and h713-osd: the remote's keys, the overlays over the picture ------
# h713-keys gives volume, mute and focus their meaning (Bluetooth and IR, kernel 0252-0254) and tells
# h713-osd, which lays the overlay over the picture through h713-tv (TODO 2.43-2.46, docs/tools/).
say "h713-keys, h713-osd"
install -m 0755 "$H713_KEYS_SRC/h713-keys" "$TREE/usr/local/sbin/h713-keys"
install -m 0644 "$H713_KEYS_SRC/h713-keys.service" "$TREE/etc/systemd/system/h713-keys.service"
if [[ -n "$H713_BOARD" ]]; then
	IRK=$(board_ir_keys) || die "boards/$H713_BOARD: IR_KEYS not usable (see above)"
	if [[ -n "$IRK" ]]; then
		set_ir_keys "$TREE" "$IRK"
		info "udev: 71-h713-ir-keys.rules: $IRK (board $H713_BOARD)"
	fi
fi
install -D -m 0644 "$H713_KEYS_SRC/70-h713-remote.rules" "$TREE/etc/udev/rules.d/70-h713-remote.rules"   # OK and Menu to codes a client gets
ln -sfn ../h713-keys.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-keys.service"
[[ -f "$TREE/etc/h713/keys.conf" ]] || install -m 0644 "$H713_KEYS_SRC/keys.conf" "$TREE/etc/h713/keys.conf"
# the board's focus (board.env FOCUS_STEPS, FOCUS_HOMING): one press's travel, and no reference run at probe
if [[ -n "$H713_BOARD" ]]; then
	BF=$(board_focus) || die "boards/$H713_BOARD: FOCUS_HOMING/FOCUS_STEPS not usable (see above)"
	read -r FH FS <<< "$BF"
	if [[ "$FS" != - ]]; then
		grep -q '^focus_steps *=' "$TREE/etc/h713/keys.conf" || die "/etc/h713/keys.conf has no focus_steps line"
		sed -i "s/^focus_steps *=.*/focus_steps = $FS   # board $H713_BOARD (board.env FOCUS_STEPS)/" "$TREE/etc/h713/keys.conf"
		info "keys.conf: focus_steps = $FS (board $H713_BOARD)"
	fi
	if [[ "$FH" == 0 ]]; then
		install -d "$TREE/etc/modprobe.d"
		printf '%s\n' "# Written by install-projekt.sh: board $H713_BOARD (board.env FOCUS_HOMING=0) - no reference run of the focus" \
			"# motor at probe; its end switch is not proven on this board. Remove the file to home again." \
			"options hy310_focus_motor homing=0" > "$TREE/etc/modprobe.d/h713-focus.conf"
		info "/etc/modprobe.d/h713-focus.conf: homing=0 (board $H713_BOARD)"
	fi
fi
if [[ -n "$H713_BOARD" ]]; then
	LK=$(board_launcher_keys) || die "boards/$H713_BOARD: LAUNCHER_KEYS not usable (see above)"
	if [[ -n "$LK" ]]; then
		set_launcher_keys "$TREE" "$LK" || die "/etc/h713/keys.conf has no launcher_keys line"
		info "keys.conf: launcher_keys = $LK (board $H713_BOARD)"
	fi
fi
install -D -m 0644 "$H713_KEYS_SRC/README.md" "$TREE/usr/local/share/doc/h713-keys/README.md"
install -m 0755 "$H713_OSD_BIN" "$TREE/usr/local/sbin/h713-osd"
install -m 0644 "$H713_OSD_SRC/h713-osd.service" "$TREE/etc/systemd/system/h713-osd.service"
ln -sfn ../h713-osd.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-osd.service"
[[ -f "$TREE/etc/h713/osd.conf" ]] || install -m 0644 "$H713_OSD_SRC/osd.conf" "$TREE/etc/h713/osd.conf"
if [[ -n "$H713_BOARD" ]]; then
	_dim=$(board_osd_dim) || die "boards/$H713_BOARD: OSD_DIM not usable (see above)"
	if [[ -n "$_dim" ]]; then
		if grep -q '^dim *=' "$TREE/etc/h713/osd.conf"; then
			sed -i "s/^dim *=.*/dim = $_dim/" "$TREE/etc/h713/osd.conf"
		else
			printf 'dim = %s\n' "$_dim" >> "$TREE/etc/h713/osd.conf"
		fi
		info "osd.conf: dim = $_dim (board $H713_BOARD)"
	fi
fi
install -D -m 0644 "$H713_OSD_SRC/README.md" "$TREE/usr/local/share/doc/h713-osd/README.md"
info "/usr/local/sbin/h713-keys and h713-osd, both units enabled, /etc/h713/keys.conf and osd.conf"
install -m 0755 "$H713_SETTINGS_BIN" "$TREE/usr/local/bin/h713-settings"
install -D -m 0644 "$H713_SETTINGS_SRC/README.md" "$TREE/usr/local/share/doc/h713-settings/README.md"
info "/usr/local/bin/h713-settings (the settings page; the launcher entry is the desktop profile's)"

# --- 5j. h713-cpufreq: the CPU clock under the warp's load ---------------------
say "h713-cpufreq"
install -m 0755 "$H713_CPUFREQ_SRC/h713-cpufreq" "$TREE/usr/local/sbin/h713-cpufreq"
install -m 0644 "$H713_CPUFREQ_SRC/h713-cpufreq.service" "$TREE/etc/systemd/system/h713-cpufreq.service"
ln -sfn ../h713-cpufreq.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-cpufreq.service"
info "/usr/local/sbin/h713-cpufreq, h713-cpufreq.service enabled"

# --- 5k. h713-lamp: the lamp mode kept across boots (lamp and fan together, the L018) ---
say "h713-lamp"
install -m 0755 "$H713_LAMP_SRC/h713-lamp" "$TREE/usr/local/sbin/h713-lamp"
install -m 0644 "$H713_LAMP_SRC/h713-lamp.service" "$TREE/etc/systemd/system/h713-lamp.service"
ln -sfn ../h713-lamp.service "$TREE/etc/systemd/system/multi-user.target.wants/h713-lamp.service"
info "/usr/local/sbin/h713-lamp, h713-lamp.service enabled"

# --- 6. blob guard ---------------------------------------------------------
blob_guard "$TREE"

# In addition: /lib/firmware should be empty or not exist at all. What is
# needed is put in by the installer (108 §2).
if [[ -d "$TREE/lib/firmware" ]]; then
	# regulatory.db* is wireless-regdb (ISC licence, free) -- no blob, no suspicion.
	FW_N=$(find "$TREE/lib/firmware" -type f -not -name 'regulatory.db*' -not -name "${H713_BOARD:-?}-crust.bin" | wc -l)
	if ((FW_N > 0)); then
		warn "/lib/firmware carries $FW_N files -- check whether that is intended:"
		find "$TREE/lib/firmware" -type f -not -name 'regulatory.db*' -not -name "${H713_BOARD:-?}-crust.bin" -printf '       /lib/firmware/%P\n' >&2
	else
		say "/lib/firmware is empty${H713_CRUST_BIN:+ but for our own $H713_BOARD-crust.bin} (the vendor's firmware comes from the installer)"
	fi
else
	say "/lib/firmware does not exist (the firmware comes from the installer)"
fi
