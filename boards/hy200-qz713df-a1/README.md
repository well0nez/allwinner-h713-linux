# HY200 QZ713DF A1

One printed circuit board, silkscreen **`HY200 QZ713DF A1`**, sold in at least two projectors and
used bare as cstenger's bench board, the board the mainline port was brought up on. The same PCB
left the factory with different firmware, and that - not the hardware - is what differs between
units. So this is one board directory with one device tree and one U-Boot base, and each stock
firmware is a **variant** under `variants/<stock build>/`.

| | `projector05061226` | `projector09220931` |
|---|---|---|
| Sold as | HY300 Pro, box label **HY300PRO-G-EU** (the maintainer's own unit, October 2026) | "HY300 Pro+" (2025, DDR3); the owner's PCB label reads `CGDD011190-HY200F 25.08.06A` and `DW1G+8G+20800D4` (issue #4) |
| Stock | Android 11 of 2025-05-06 | Android 11 of 2025-09-22 |
| State | **verified** (11.10.2026, the maintainer's own unit; `VERIFIED_BY` in `variants/projector05061226/variant.env`): a release image since `v0.97-beta`, installed on 22.10.2026 (doku/219); before that the TEST images of doku/136 and `geucrust2` (crust, standby; doku/184) | **verified** (30.10.2026, its owner, issue #4; `VERIFIED_BY` in `variants/projector09220931/variant.env`): his own build of `main` `591d0d3` (the crust clock of TODO 5.29 patched by hand), installed with `--test-image`; the report of his dump (01.11.2026) matches the profile in every feature |
| Image | `h713-hy200-qz713df-a1-projector05061226-<version>-media-desktop-*` (`release/build-all.sh --board hy200-qz713df-a1 --variant projector05061226 --profile media,desktop --version vX.Y`) | `h713-hy200-qz713df-a1-projector09220931-<version>-media-desktop-*` (`release/build-all.sh --board hy200-qz713df-a1 --variant projector09220931 --profile media,desktop --version vX.Y`); no release of it built yet |
| DRAM clock | 792 MHz (its own boot0) | 624 MHz (its boot0; cstenger's bench clock) |
| eMMC | 15 273 600 sectors (its own GPT) | 15 269 888 sectors (the image's GPT; the owner's dump of issue #4 has the same size, 7 818 182 656 B) |
| display.bin | 1 256 216 B `16c74a28...` = the HY310's revision | 1 255 696 B `4380f1b3...` = the `HY200 QZ713DF_A1` row of `h713_mips_fw_revs[]` |
| Measured | SC7A20 accelerometer at 0x18; no camera; fan tacho PH13 at 5520-5610 rpm (doku/136); crust (board id 3), display MIPS restart with the panel's supply cycled (PF6, PH16), standby woken by RTC, key and IR, HDCP 1.4 pair, HDCP 2.2, sound after a standby (doku/182, doku/184); off draws 2.4 W against 0.3 W with stock (TODO 2.32); lamp and fan off in standby since kernel 0249 (PB5 to the board manager, doku/185); `v0.97-beta` with the vendor ARISC firmware: the acceptance 25 of 25, the power-off into the gate silent, the key and both remotes starting the board from the gate (U-Boot 0102), the IR pin under the vendor firmware (kernel 0328), 22.10.2026 (doku/219) | by its owner, 30.10.2026 (issue #4): picture, sound, Wi-Fi, Bluetooth, the remote, the fan, the power key, off and on again; a pop from the speaker at power-off (TODO 9.11). Not measured: standby (crust is not offered for this variant), the HDMI input, HDCP. His kernel carries `HIDRAW` and `HID_SONY` on top of ours (PS3 gamepads) |
| Installer profile | `hy200_qz713df_a1/projector05061226` | `hy200_qz713df_a1/projector09220931` |

Board level, the same for both: kernel DTB `sun50i-h713-hy200-qz713df-a1` (patch 0181), U-Boot base
`hy200_qz713df_a1_defconfig` (layout v4, the board's DRAM words, 624 MHz unless a variant says
otherwise), DDR3 type 3, panel project id `0x34` (1280x720 single port, 1360x760, 62 MHz), LVDS
8 bit (U-Boot `2de0cc8` for project 0x34), the lamp's PWM words `5 1 40000 1 1 100`, fan tacho PH13,
the 26-entry partition table (only UDISK follows the eMMC) and the places of the device-unique
regions. Old names: `BOARD=ddr3` (still an alias of `build/build.sh`) and `boards/hy300pro-g-eu`.

## Where the numbers come from

- **projector05061226** - the full eMMC dump of the maintainer's unit of 2026-10-02 (kept private),
  what `h713-install identify` and `h713-extract` read out of it, and its running stock system over
  ADB (package GEU1, working journal `GEU1`). Its stock device tree came out of `vendor_boot_a`.
- **projector09220931** - the 2025-09-22 `update.img` in the local firmware archive
  (`firmware/hy200-qz713df-a1/2025-09-22_projector09220931/`, sha256 `ced372b4...`) and its facts
  (`installer/tests/fixtures/images/hy300-pro-plus-ddr3-0922.json`): boot0, boot package, both
  `panel_config.ini` copies, the display firmware and the stock device tree of `vendor_boot.fex`.
  Since 01.11.2026 also the `h713-extract` report of its owner's full dump (issue #4): boot package,
  `display.bin`, `database.TSE`, vendor size and fingerprint are the image's, byte for byte.
- **The bench** - cstenger's `configs/hy200_qz713df_a1_defconfig` (624 MHz, his flash layout) and his
  runs: his README at `8860991` "All FEL/bring-up runs on this one", `versions.env` Linux 6.18.38
  "boot-good". His run, not ours: it makes no variant `verified`.

What is the same: the 23 boot0 words besides the clock (tpr0..tpr2 included; para2/tpr13 only differ
as the image's unpatched pair against a running device's patched one), the partition table, the
panel and the `[PWMSetting]` of both `panel_config.ini` copies (channel 5, low active, 40 kHz, vsync
lock 1, duty 1..100, `ColorDepth 8`), and the two stock device trees, which differ in one node only:
`motor_ctr`. What differs is firmware: build, boot package, ARISC, display.bin, MIPS database,
vendor partition size, the DRAM clock - and, as an assembly option, the focus motor (below).

## The DRAM clock

The vendor ran this board at 792 MHz (2025-05) and at 624 MHz (2025-09) with the same words. In
`dram_sun50iw12.c` both clocks fall into the same DDR3 speed bin of `iw12_set_timing()` (one cycle
table, split at 800 MHz; only trasmax and the init timers scale), but `iw12_phy_train()` sets the
byte lanes' pads differently above 672 MHz. Each clock has run only on its own firmware's units: 792
on the HY300PRO-G-EU (its boot0, and our TEST image), 624 on the 2025-09 units and on cstenger's
bench. So every variant keeps the clock its own boot0 trains with (`DRAM_CLK` in its `variant.env`),
and the base runs 624, so that a build that names no variant gets the lower clock, never the higher.

## Optional hardware (`FEATURES`)

| | projector05061226 | projector09220931 | source |
|---|---|---|---|
| accelerometer | SC7A20 at 0x18, an IIO device | unknown | doku/136 section 1; the stock trees list lsm6dsr, stk83xx and kxtj3 and say nothing |
| camera | none | none | doku/136: no capture device; the owner of issue #4 |
| focus motor | none | none on the owner's unit (issue #4), although its stock tree drives one | stock trees: `motor_ctr` disabled with a 4-step table / okay with the HY310's 8-step tables on PH4..PH7, limiter PH14 |

The board's tree leaves `motor_ctr` off: on a unit without a motor the driver would home at probe
and drive PH4..PH7 into nothing. The one 2025-09 unit reported (issue #4) has no motor, so the
tree is right for it; a unit with one would need per-variant nodes. The accelerometer node stays
on; whether the 2025-09 unit has the chip is not measured (it has no headphone jack either).

## The project id

`h713-extract` may print "used 0x30" for the 2025-05 firmware, from its display.bin digest (the
HY310's revision), next to the declared `0x34`. That line is a report only: U-Boot takes the project
from the environment's `h713_project`, else from `panel_config.ini`, never from the digest, and
`h713-install` writes `h713_project` and `/etc/h713/board` (`project_id = 0x34`) from the device's own
`panel_config.ini`.

## A third firmware: `projector07251705` (the "X1BQ"), `partial`

The "HY300 PRO+" of project type X1BQ (variant `variants/projector07251705`, installer profile `hy200_qz713df_a1/projector07251705`) is
a firmware of this board family dated 2025-07-25. Whether its PCB is the same as the other two units' has not been looked at: the unit has not
been opened. What is known is that the stock device tree in its boot package (`dtb` item, read from the dump of 6 Nov 2026) names the same
panel supply (PF6), panel reset (PH16), lamp and fan enable (PB5), USB1 VBUS (PL3), panel PWM channel (2, 25 kHz, 75 %) and panel timing
(dual port, 148.5 MHz dot clock, the same power-on delays) as the HY300PRO-G-EU's stock tree does (kernel patches 0167 and 0247 record its
PF6 and PL3). It differs in
its own U-Boot, ARISC, `dtb` and `display.bin`, in a `motor_ctr` node that is enabled although the unit has a hand focus wheel, and in the
accelerometer's mounting (below). `h713-install identify` on its eMMC dump matches on the `u-boot`, `scp` and `dtb` hashes, the U-Boot
and ARISC versions and the build fingerprint, and says `partial`, so nothing is written for it by default. The release kernel and rootfs
first ran on it from a USB stick (RAM only, no eMMC write). On 15 Nov 2026, after a full backup of its eMMC, they were installed to the eMMC
from a TEST table (`h713-install install <TABLE> --test-image --small --vendor <extract>`; written, read back equal, secure storage
untouched) and have run from there since. The status stays `partial` until the maintainer marks the variant verified (`VERIFIED_BY`).

| | |
|---|---|
| Stock | Android 11, `ro.build.display.id` `projector.20250725.170704`; `persist.sys.prj.type=X1BQ`, `ro.product.model=ADT-3`. Two fingerprints, both of this one running build (`getprop` over ADB, all dated 25 Jul 2025 17:05:53 CST): `ro.build.fingerprint` is the ADT-3 family's form, `ADT-3/adt3/adt3:11/RP1A.201005.006/projector.20250725.170704:user/release-keys`, which the other ADT-3 boards share and which does not tell them apart; the vendor, odm, product, system, system_ext and boot image properties (`ro.vendor.build.fingerprint` and the others) all say `Allwinner/h713_tuna_p3/h713-tuna_p3:11/RP1A.201005.006/projector07251705:user/release-keys`, which is the one the installer reads from the vendor partition and the profile records |
| eMMC | 15 269 888 sectors (7 818 182 656 B), 26 GPT entries with `Reserve0_a`/`Reserve0_b` and `UDISK` last |
| DRAM | boot0 at LBA 16: 792 MHz. The other 22 of its 24 words are in this board's `uboot.config`, so the board's U-Boot base with `DRAM_CLK=792` fits it |
| display.bin | 1 255 664 B, sha256 `4628cbaf8c93ea12ec59e871e4250facf0773daae722b251c73f1fad81e80c2c`; the `monitor` and `optee` boot-package items, `hy310-edid.bin`, `msp-patch.bin` and `libmspsound` are the 2025-05 firmware's, byte for byte; the `u-boot`, `scp` (ARISC), `dtb` and `display.bin` are its own |
| Fan | tacho PH13 (5670 rpm at boot), as the tree says |
| Accelerometer | SC7A20 (`iio:device2`), **mounted the other way up from the HY310's** (turned 180 degrees about y): flat reads raw z -1 g, the nose up raises raw y as there, the left side up raises raw x where the HY310's falls. The variant's `KEYSTONE="axis_roll=+x axis_vertical=-z"` sets that; with the defaults the tool called a level projector 17-27 degrees pitched and `h713-keystone reference` was refused as "more than 45 degrees off flat" |
| Camera | none: the only video nodes are `/dev/video0` (cedrus) and `/dev/video1` (hdmirx) |
| Focus | a hand wheel. The stock `default.prop` says `persist.sys.is.motor=0`; the limiter PH14 did not change while the wheel was turned end to end, and the stock half-step table on PH4..PH7 moved nothing. The tree's `motor_ctr` off is right for it |
| IR remote | NEC address `0x00` like the HY300's, other commands ([remote](../../docs/subsystems/remote.md)) |
| Display firmware log | `cpu_comm`'s dump works with `allwinner,elog = <0x4b48be14 0x4b272db0>`; the tree's HY310 addresses print nothing for this display.bin. A per-firmware value cannot be put in the one board tree today |
| HDMI input, audio | A laptop mirrored over HDMI (1920×1080p60, BT.709 limited range) shows fully and sharply; `h713-tv` finds the signal on its own and Kodi comes back clean after leaving HDMI. Sound from the laptop plays on the projector speaker. Local sound (Kodi, `h713-keys` beeps) goes through the DSP bridge card `hy310hdmi`; the codec's own PCM is silent while `DAC Source` is I2S. Not tried: HDCP-protected content, standby and wake |
| Not supported | HDMI CEC (nothing reads it) |

The keystone reference of this unit's stand is not usable as a reference pose (its flattest notch is about 6 degrees nose-down, not level), so
the variant stores none and the automatic keystone corrects against the ideal level ([h713-keystone](../../docs/tools/h713-keystone.md)).

Still open for this firmware: the elog addresses per firmware, and a second unit.

## What we do not know

- whether anything of ours runs on a 2025-09 unit, and that unit's real eMMC size and DRAM size
  (the image's GPT is a vendor template; the bench has 1 GiB, K4B2G0846D);
- the display firmware's event-log addresses of the 2025-09 display.bin (`cpu_comm` uses the HY310's,
  right for the 2025-05 firmware; a wrong pair only empties the elog dump);
- which pad hardware PWM channel 5 leaves the SoC on, and what PB4 and PH17 are on this board;
- whether a 2025-09 unit has the accelerometer (the one of issue #4 has no camera and no focus motor).

## Moving it forward

For `projector05061226` that happened on 11.10.2026, for `projector09220931` on 30.10.2026 (issue #4: its owner
built the TEST image himself, kept his full dump, installed with `--test-image` and reported green; his dump's report
of 01.11.2026 tied the unit to this firmware). Both variants are `verified` (`variant.env`: `STATUS=verified`,
`VERIFIED_BY` with name, unit and date). Open for the 2025-09 unit: standby, the HDMI input, HDCP, the accelerometer.
