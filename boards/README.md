# `boards/` - one directory per board

This repository builds firmware for more than one H713 device. Everything that differs between
devices lives here, in one directory per board; everything else in the tree is shared.

A board directory is **description, not permission**. Having a directory here means we have written
down what we know about that board. It does not mean anyone has ever booted it.

## Which directory is my projector?

**Looking for your own projector?** Find it in the *Sold as* column, not in the board id - the
ids follow the **circuit board**, and one board is sold in several projectors. The HY300PRO-G-EU,
for instance, lives under `hy200-qz713df-a1`.

| Board id | Sold as | DRAM | Panel | State |
|---|---|---|---|---|
| [`hy310`](hy310/) | MagCubic HY310 | DDR3 792 MHz | 1920×1080 dual (0x30) | **verified** |
| [`hy300-pro`](hy300-pro/) | MagCubic HY300 Pro (2024) | DDR3 636 MHz | 1280×720 (0x34) | in test (`test11`, 22.10.2026; the owner's report outstanding) |
| [`hy200-qz713df-a1`](hy200-qz713df-a1/) | HY300PRO-G-EU · "HY300 Pro+" (2025) · cstenger's bench board | DDR3 792 / 624 MHz | 1280×720 (0x34) | **verified** for both firmwares: `projector05061226` (HY300PRO-G-EU, 11.10.2026; a release image since `v0.97-beta`) and `projector09220931` ("HY300 Pro+" 2025, its owner's own build, issue #4, 30.10.2026) |
| [`hy200-qz713-v2`](hy200-qz713-v2/) | "HY300 Pro+" (2025, LPDDR3) | LPDDR3 720 MHz | 1280×720 (0x34) | profile only |
| [`hy300-2023`](hy300-2023/) | MagCubic HY300 with a 2023 firmware; two units, `fw202306` (issue #8) and `fw202312` (issue #11, the LOSEI X9's display firmware) | DDR3 792 MHz | 1280×720 (0x34) | profile only; tree (0350) and U-Boot base since 05.11.2026; a TEST image for the issue #8 unit (05.11.2026), one for the issue #11 unit built 13.11.2026 |
| [`hy300-t08`](hy300-t08/) | HY300 T08 (2024), also "HY300Pro"; five firmwares: `ota20240419`, `unit202311` (issue #7), `fw20250221` (issue #10) and `fw20241211` (#28), both on an eMMC of 14 942 208 sectors, `fw20241225` (issue #23, the HY300 Pro's display firmware) | DDR3 640 MHz | 1280×720 (0x34) | profile only; tree (0349) and U-Boot base since 03.11.2026; the issue #7 unit runs its TEST image (launcher 04.11.2026, Wi-Fi with the correction of 25.12.2026) |
| [`hy320`](hy320/) | MagCubic HY320 (2024) | DDR3 792 MHz | 1920×1080 dual (0x30) | partial - TEST image boots on its owner's unit (31.10.2026): U-Boot logo, Linux, Wi-Fi, the RGB plane, and since 01.11.2026 the video plane with overlays over it (U-Boot writes three words of the L018's DE tail) |
| [`hy350`](hy350/) | HY350 (2024) | DDR3 792 MHz | 1920×1080 (0x30) | profile only; one retail "HY320" with this silkscreen described by its owner (#30) |
| [`lcd-2c-713-5755a`](lcd-2c-713-5755a/) | "HY300 PRO+" (2025, Einyoumily, X1BQ) | DDR3 792 MHz | 1280×720 (0x34) | partial - its owner runs his own build from the eMMC since 15.11.2026 (issue #16); an image of this board has not run yet |
| [`ta033-v1.7-38f4`](ta033-v1.7-38f4/) | Heelly HY320 Mini | DDR3, 636 or 640 MHz, not certain | 1280×720 (0x34) | fact sheet only (#29): no profile, no image |
| [`l018`](l018/) | L018 (2025) | DDR3 792 MHz | 1920×1080 dual (0x30) | **verified** (26.10.2026, `doku/222`; a release image since `v0.97.1-beta`); headphones and HDCP 2.2 not tested |
| [`losei-x9`](losei-x9/) | LOSEI X9 (2024) | DDR3 744 MHz | 1280×720 (**0x33**) | partial - reported in [issue #3](https://github.com/well0nez/allwinner-h713-linux/issues/3) (25.10.2026), nothing of ours has run on it |

The same table stands in the top-level [README](../README.md#boards); a change goes into both.

## What a board directory contains

```
boards/<id>/
  README.md        what this board is, who verified it, where every number came from
  board.env        machine-readable facts, sourced by build/build.sh and release/build-all.sh
  uboot.config     the board fragment for U-Boot: DRAM settings, device tree, board name
  kernel.config    optional kernel config fragment (empty for every board today)
  variants/<name>/variant.env   only for a board with VARIANTS: one stock firmware of the board
```

The `<id>` is the directory name and is also `BOARD_ID` inside `board.env`; it is what you pass as
`BOARD=<id>` to `mainline/build/build.sh` and as `--board <id>` to `release/build-all.sh`.

### `board.env`

Sourced as shell, so `KEY=value`, no spaces around `=`. Keys:

| Key | Meaning |
|---|---|
| `BOARD_ID` | the directory name, repeated so a stray copy is caught |
| `STATUS` | `verified`, `profile-only` or `partial` - see the honesty rule below |
| `PROFILE` | the installer profile module in `installer/h713/profiles/<name>.py`, empty if there is none |
| `IMAGE_NAME` | base name of a release image: `<IMAGE_NAME>-<version>-a-bootkette.img` and so on |
| `KERNEL_DTB` | the DTB that goes into the FIT, without `.dtb`; **empty** when we have no DTS for the board |
| `UBOOT_BOARD` | the U-Boot base defconfig for this board, without the `_defconfig` suffix |
| `VERIFIED_BY` | who ran it on which device, with the date - empty unless `STATUS=verified` |
| `KERNEL_DEFCONFIG` | optional: overrides the kernel defconfig from `mainline/config/versions.env` |
| `UBOOT_DEFCONFIG` | optional: overrides the `<UBOOT_BOARD>_defconfig` derived from `UBOOT_BOARD` |
| `VARIANTS` | optional: the stock firmwares of a board whose units left the factory with different ones, space-separated, each a directory `variants/<name>/` (see below) |
| `CRUST_DEFCONFIG` | optional: the board can run crust, our ARISC firmware ([crust-h713/](../crust-h713/README.md)), built with this crust defconfig. `release/build-all.sh` builds it into the rootfs as `/lib/firmware/<id>-crust.bin`, the name the board's device tree must give the arisc node (`boards/check.sh` 9). There it is **experimental**: the image still runs the vendor ARISC firmware from the owner's dump (`/etc/modprobe.d/h713-arisc.conf` with `firmware=vendor`, the owner's decision of 22.10.2026: with crust the power supply hums or whines in standby, 2.0 W, and when off, 0.3 W - TODO 2.42), and `h713-arisc set crust` on the device switches ([h713-arisc](../docs/tools/h713-arisc.md)). On a `verified` board it also makes `--standby` possible (`STANDBY=sr`): that image carries crust in the release FIT too and runs it from the start. Set it only together with the crust source, a device tree that names `<id>-crust.bin` and the U-Boot that stages `scp.bin` (crust-h713/README.md). Unset: the vendor ARISC firmware alone. *Superseded (22.10.2026):* "the board runs crust [...] built once for the release FIT and for the rootfs" |
| `FEATURES` | optional: which optional hardware - the HY310's `camera`, `accelerometer`, `focus-motor`, and `lamp-modes` (a lamp the board manager dims in modes, with the fan: the L018) - the board is known to have and its `KERNEL_DTB` drives, space-separated. A name left out is either absent or unknown; an unknown one may keep its node in the `KERNEL_DTB` so that the first boot's probe answers it. Empty: none confirmed; unset: not recorded. `build-rootfs.sh --board` (so `release/build-all.sh --board`) writes it into the image as `/etc/h713/features`. On the device the nodes decide: a unit or tool whose hardware is missing says "not present on this board" (exit 7), the settings page hides its controls, and `h713-features` warns once per boot about a listed name the board does not show. The board's README says which names are absent, which unknown, and where each answer comes from |
| `LAUNCHER_KEYS` | optional: kernel key names, separated by spaces, that open and close the launcher (`keys.conf` `launcher_keys`, [h713-keys](../docs/tools/h713-keys.md); default `KEY_HOMEPAGE`), written into the image's `keys.conf` by `rootfs/install-projekt.sh`. A board whose remote has both a Home key and a source key can name the source key (`KEY_RECORD`), which leaves Home to Kodi (its Home screen): Kodi's keymap that sends Home to nothing, `h713-home.xml`, is then left out of the image. A word that is not one of `KEY_HOMEPAGE`, `KEY_RECORD`, `KEY_MENU`, `KEY_F3`, `KEY_F6`, `KEY_SEARCH`, `KEY_VOICECOMMAND`, `KEY_MICMUTE` (the keys that can open the launcher without losing a meaning of their own) stops the build. Unset: Home opens the launcher |
| `KEYSTONE` | optional: `key=value` words over h713-keystone's defaults in the image's `/etc/h713/keystone.conf` (`rootfs/install-projekt.sh` 5d) - the IIO name and axes of an accelerometer that is not the HY310's SC7A20, the `throw_ratio` of other optics ([h713-keystone](../docs/tools/h713-keystone.md)). A key the tool does not have, or a value it cannot read, stops the build. Unset: the tool's defaults (the HY310's) |
| `VOLUME_CURVE` | optional: `vendor` - h713-tv takes the volume curve of the device's own `audio_config.ini` (`[Volume] volume_curve`, which the installer puts into `/etc/h713/tvconfig`; without it the built-in one), `builtin` - the HY310's stock curve. Written into the image's `tv.conf` as `volume_curve` (`rootfs/install-projekt.sh` 1); another word stops the build. Unset: the built-in curve |
| `VOLUME_OFFSET_DB` | optional: a number from 0 to 9.5 - h713-tv raises its volume curve (the built-in or `vendor` one) by that many dB, never above 0 dB (the stock curve's top is -9.5 dB, so 7.5 puts it at -2 dB; a curve with less headroom gets a flat top); written into the image's `tv.conf` as `volume_offset_db` (`rootfs/install-projekt.sh`), a value outside 0..9.5 or not a number stops the build. The stock curve stops at -9.5 dB, which a speaker next to a fan can leave too quiet; the speaker's limits are not known, so a board sets it only after listening. Unset: no raise |
| `UNDER_PAGE` | optional: `off` - h713-tv puts no black frame on the video plane under an opaque page (launcher, settings, no-signal), so the AFBD driver sends the RGB channel alone (`under_page = off` in tv.conf). The HY320 sets it: its panel block mixes the RGB channel at an arbitrary vertical phase. Unset: `black` |
| `FOCUS_HOMING` | optional: `0` - no reference run of the focus motor at probe (the image writes `/etc/modprobe.d/h713-focus.conf`, `options hy310_focus_motor homing=0`), for a board whose end switch is not proven; `1` or unset: the driver's default, it homes. Another value stops the build |
| `IR_KEYS` | optional: `SCANCODE=KEY_NAME` words, separated by spaces, for keys of this board's IR remote that the shared kernel keymap gives another key (`0x98=KEY_RECORD`: a source key that is the HY300's focus key there). The image gets `/etc/udev/rules.d/71-h713-ir-keys.rules`, which udev's keyboard builtin applies to the IR receiver when it appears; the key then reaches `h713-keys` and `launcher_keys` as that name. Not set: no file |
| `FOCUS_STEPS` | optional: 1..100 - the travel of one press of a focus key in msteps (h713-keys' `focus_steps` in the image's `/etc/h713/keys.conf`); unset: 20. For a board whose whole travel is short |
| `HOSTNAME_PRETTY` | optional: the device's name for people, written into `/etc/machine-info` as `PRETTY_HOSTNAME` (letters, digits, spaces and `. _ ( ) -`, up to 63 characters; anything else stops the build). Other devices see it: bluez names the Bluetooth controller after it, so a phone or a gamepad's list shows "HY300 Pro X1BQ" and not the network hostname. Unset: nothing is written and the hostname stays the name |
| `HOSTNAME_BOARD` | optional: the device's name in the network, written by `build-rootfs.sh --board` into `/etc/hostname` and `/etc/hosts`; unset: `BOARD_ID`. Before 11.10.2026 every image was `hy310`, and two boxes in one network collided (TODO 5.18) |
| `OSD_DIM` | optional: a number from 0.3 to 0.94 - the opacity h713-osd draws what is not selected with, on the launcher page and the settings page (`osd.conf` `dim`; the default 0.42 is the mock-up's, calm on a monitor in a dark room); `rootfs/install-projekt.sh` writes it into the image's `osd.conf`, a value outside the range or not a number stops the build. Unset: the default |

`STATUS` follows the vocabulary of the installer profiles
(`installer/h713/profiles/__init__.py`, `STATUS_VALUES`):

- **verified** - an owner has run this firmware on this board and reported it green. `VERIFIED_BY`
  names the person, the board and the date.
- **profile-only** - we have a complete description (a stock image, or somebody else's defconfig),
  but nobody has run our firmware on the hardware.
- **partial** - the description itself is incomplete: some values are unknown or borrowed.

### Variants: one board, several stock firmwares

The same PCB can leave the factory with different firmware - another DRAM clock in its boot0, another
eMMC, another display firmware - and stay the same board: one device tree, one U-Boot base, one
`PROFILE` (whose `"variants"` carry the firmware facts, `installer/h713/profiles/SCHEMA.md`). Such a
board lists its variants in `VARIANTS`, named after the stock build (`projector05061226`), and each
has `variants/<name>/variant.env`, sourced after `board.env`; what it sets wins:

| Key | Meaning |
|---|---|
| `VARIANT` | the directory name, repeated |
| `STATUS`, `VERIFIED_BY` | as above, for this firmware: a green run on one variant verifies that one |
| `IMAGE_NAME` | its own, so that images of two variants never share a name |
| `DRAM_CLK` | the clock of this firmware's boot0 in MHz; the U-Boot builds merge it over the base (`build/uboot-build.sh`), and `release/build-all.sh` writes it into the board's crust `.config` as well, because crust's DRAM values must be U-Boot's (`release/check-crust.py`). It may not be below the base's, so a build without a variant never runs faster than a firmware does |
| `FEATURES` | optional, what was measured on a unit with this firmware; `build-rootfs.sh --variant` (from `release/build-all.sh --variant`) writes it into `/etc/h713/features` |
| `KERNEL_DTB` | optional, a tree of this firmware's own where the display firmware needs other words than the board's tree carries (`hy300-2023/fw202312`, kernel 0358) |
| `HOSTNAME_BOARD` | optional, wins over the board's (`hy300pro` for the HY300PRO-G-EU, `hy300proplus` for the Pro+) |

`release/build-all.sh --board <id> --variant <name>` (required for such a board) and
`BOARD=<id> VARIANT=<name> build/build.sh` read both files; the installer identifies a device as
`<profile>/<variant>`, which is also what a test image's `test_for` names. `boards/hy200-qz713df-a1`
is the one board with variants today.

### `uboot.config`

The board's U-Boot facts as a Kconfig fragment: the DRAM settings (`CONFIG_DRAM_*` plus the DRAM type
selector), `CONFIG_DEFAULT_DEVICE_TREE`, and the board name in `CONFIG_IDENT_STRING`. **No build reads
it.** The U-Boot fork carries a base defconfig per board that has one (`configs/<UBOOT_BOARD>_defconfig`,
e.g. `hy310_defconfig`), and `mainline/build/uboot-build.sh <O> <base> [role]` merges a *role* fragment
from the fork (`configs/fragments/h713_<role>.config`) over that base - see `docs/uboot/README.md`. This
file is the record of what the base defconfig says about the board, in one place next to the profile:
`boards/check.sh` compares its `CONFIG_DRAM_CLK` and DRAM type with the installer profile, and a new
board's DRAM words are written here first, from the probe log, before anyone builds a defconfig from them.

Two conventions keep the DRAM block honest:

1. **A value that is not this board's own is marked `# not this board's`** in the line above it,
   together with where it came from. A board fragment full of unmarked values reads as measurement.
2. **`PARA2` and `TPR13` are never taken from an image.** The vendor flashing tool patches those two
   words on the way onto the eMMC, so a `boot0` out of an `update.img` carries the *unpatched* pair
   and a dump from a running device carries the real one (`docs/tools/h713-probe.md`). Where we only
   have an image, the patched pair of the HY310 is used and marked.

Useful when reading a DDR3 fragment: the sun50iw12 DRAM driver computes the DDR3 timing registers
from `CONFIG_DRAM_CLK` and ignores `TPR0` - `TPR2`, `MR0` and `MR2` on that path
(`arch/arm/mach-sunxi/dram_sun50iw12.c`, `iw12_set_timing()`). They are kept in the fragment because
they are what the board's own boot0 contains, but they do not reach the hardware. On the LPDDR3 path
they do. A device's boot0 carries them as its own computation at its clock, a firmware image's boot0 as a
template, so a fragment that differs from an image in those three words is expected
([hy200-qz713-v2](hy200-qz713-v2/README.md)).

## The honesty rule

> **No image for a board nobody has tested** (`doku/121` §5).

`release/build-all.sh` refuses to build an image unless `STATUS=verified`. That is not a safety
interlock, it is a truthfulness one: an image is a promise that the thing boots, and we can only make
that promise for a board whose owner has booted it and said so.

What follows from the rule:

- A board may have a `uboot.config` without ever getting an image. The probe (`h713_probe_defconfig`,
  its own 624 MHz base, no role) is read-only and is exactly what an untested board is for.
- `STATUS=verified` needs `VERIFIED_BY` filled in with a person, a board and a date. "It compiles" is
  not verification, and neither is "it booted in somebody else's tree" unless that somebody is named.
- We hand strangers a finished file, not an instruction list, and we never claim their device is
  supported before they have reported a green run. Until then their board's line reads
  `profile-only`.
- Nothing here restricts what an owner does with their own device. The rule limits *our* claims.

## From `partial` to `verified`: the test image

A board cannot become `verified` without somebody running a build of ours on it, and until now there
was nothing for that somebody to run. `release/build-all.sh --test-image` closes that circle:

1. **`partial` / `profile-only`** - the board has a directory, a `PROFILE`, and (for a test image)
   a `KERNEL_DTB` and a U-Boot base of its own. No release image is built for it.
2. **Test image** - `release/build-all.sh --board <id> [--variant <name>] --test-image --version vX.Y` builds
   `<IMAGE_NAME>-vX.Y-TEST` and has `h713-mkimage` write `test_for: "<profile>"` into its table
   (`"<profile>/<variant>"` for a board with variants).
   The name, the banner, the `.BUILD.txt` stamp and the image README all say TEST. `h713-install`
   accepts it only on that board and only with `--test-image`; on any other board it refuses and
   names the board it was built for. It goes to the board's owner, who takes a full dump first -
   that dump is the way back - and it is not a release for anybody else.
3. **`verified`** - the owner reports a green run: `STATUS=verified`, `VERIFIED_BY` gets their name,
   their board and the date, and from then on the board gets ordinary images.

Between 2 and 3 nothing about our claims changes. A board that has only been handed a test image is
still `partial` or `profile-only` in `board.env`, in STATUS.md and in every sentence we write.

## Getting a profile out of your own `update.img`

If you have your projector's stock firmware image, three commands produce the panel part of a
board directory. Nothing is written to the device and the image is only read.

```
git clone https://github.com/well0nez/allwinner-h713-linux && cd allwinner-h713-linux
installer/h713-extract /path/to/update.img -o out --profile <your-board-id>
cat out/boards/<your-board-id>/panel.env
```

`panel.env` holds the panel row of your board with the source line for every value. Put it in the
issue, or into `boards/<your-board-id>/` next to `board.env`. Five values read `unknown` because
they exist only as registers of a running stock bootloader, and `PANEL_CHECKS` at the end counts
what passed - a `FAIL` there means the file contradicts itself and the row must not be built from.

`out/` also holds the display firmware, the EDID, the Wi-Fi firmware and the picture tables of
your device (`docs/tools/h713-extract.md`). None of it goes into this repository.

## Adding a board from a probe log

A board that nobody here has held can still get a directory. The whole input is one
[`h713_probe`](../docs/tools/h713-probe.md) log, which the owner produces over FEL without writing a
single byte to their device:

```
sunxi-fel uboot u-boot-h713-probe.bin      # from the release; the probe never writes
```

1. **Pick an id** - lower case, hyphens, the name on the silkscreen if there is one
   (`hy300-t08`, `hy200-qz713df-a1`). Create `boards/<id>/` with the four files.
2. **DRAM** - the probe prints the 24 words of the vendor boot0 header. Copy them into
   `uboot.config` as `CONFIG_DRAM_CLK` (decimal MHz, from `dram_clk`) and `CONFIG_DRAM_SUNXI_*`
   (hex, one line each), and select the type: `CONFIG_SUNXI_DRAM_H713_DDR3_STOCK=y` for
   `dram_type 3`, `CONFIG_SUNXI_DRAM_H713_LPDDR3_STOCK=y` for type 7. A log read off the device
   already has the patched `para2`/`tpr13`, so nothing has to be borrowed.
3. **Device tree** - a new board has no DTS of ours. Point `CONFIG_DEFAULT_DEVICE_TREE` at
   `allwinner/sun50i-h713-hy200-qz713df-a1`, mark the line `# not this board's`, and leave
   `KERNEL_DTB=` empty in `board.env`. A probe build does not drive the panel, so a foreign DT is
   harmless there; a release is not built from it, because `STATUS` is not `verified`.
4. **Profile** - if the owner also posted a dump or a stock image, add
   `installer/h713/profiles/<id>.py` and name it in `PROFILE=`. Without one, leave `PROFILE=` empty.
5. **`board.env`** - `STATUS=profile-only` if the description is complete, `partial` if values are
   still missing or borrowed; `VERIFIED_BY=` stays empty either way.
6. **README.md** - one table of facts, each row with its source (issue number, image name, log line).
   Anything you could not measure goes under "What we do not know" rather than being left implied.
7. **`bash boards/check.sh`** - it must stay green.

When the owner reports a green run on a build of ours, and only then, `STATUS` becomes `verified`,
`VERIFIED_BY` gets their name, their board and the date, and the board can have an image. What they
run to get there is a test image (above), not a release.

## Checking the directory

```
bash boards/check.sh
```

It syntax-checks the scripts, verifies that every `board.env` carries the required keys with sane
values, that `STATUS=verified` is backed by a `VERIFIED_BY` and a `KERNEL_DTB`, and that every
`CONFIG_DRAM_CLK` matches the DRAM clock of the board's installer profile - the fragment and the
profile cannot drift apart without the check going red. For a board with variants it does the same
per variant (`DRAM_CLK` against the profile variant's clock, the variants against `VARIANTS` and the
profile's, one `IMAGE_NAME` each). A board's `CRUST_DEFCONFIG` and the firmware its built device tree
names for the arisc node have to agree: both crust or neither. The device tree names crust even where the image
runs the vendor firmware by default - the module option in `/etc/modprobe.d/h713-arisc.conf` goes over it.
