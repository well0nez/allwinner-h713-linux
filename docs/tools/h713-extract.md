# h713-extract

`h713-extract` pulls the proprietary blobs our Linux needs - display firmware, EDID, audio patch, picture
tables, Wi-Fi firmware - out of a device's own stock Android firmware, with structure checks and a
manifest. Nothing proprietary lives in this repository; the tool produces it on the user's own machine
from the user's own device, which is also why installing needs no licence beyond the one that came with
the projector.

## Inputs and outputs

| Input | Recognised as |
|---|---|
| `update.img` | Allwinner IMAGEWTY firmware container |
| a raw eMMC dump | GPT + `boot0` + the `sunxi-package`/TOC1 boot package at their fixed LBAs |
| `--part NAME=FILE` | one partition or `.fex` file at a time: `boot_package`, `super`, `vendor`, `bootloader_a`/`bootloader_b`/`boot-resource`, `emmc` |
| `--fex-dir DIR` | a directory of already-unpacked `.fex` files |

```
installer/h713-extract update.img -o out                              # full IMAGEWTY container
installer/h713-extract emmc-dump.bin -o out                           # raw eMMC dump
installer/h713-extract --part bootloader_b=bootloader_b.img -o out    # only the FAT16 vendor partition -> boot/mips/*
installer/h713-extract --part super=super.img -o out                  # only super -> EDID, audio patch, picture tables
```

`h713-install extract` is the same tool under a second name: everything behind the word `extract` is
handed to it unchanged, so the installer needs no second copy. `--no-pq`, `--no-mips` and `--no-wlan`
each leave one group out; `-q` prints result lines only.

Output under `--out` (default `./h713-extract-out`): `lib/firmware/h713-arisc.bin` (ARISC coprocessor
firmware), `lib/firmware/hy310-edid.bin`, `lib/firmware/h713/msp-patch.bin` (audio DSP patch), `pq/*`
(the picture-quality tables `h713-pq` reads, plus the two board description files below),
`boot/mips/*` (the 19 display artifacts U-Boot loads by
name), `boot/bootlogo.bmp` (the vendor boot logo, added 15.09.2026),
`lib/firmware/aic8800_fw/SDIO/aic8800D80/*` (Wi-Fi firmware, added 12.09.2026, `--no-wlan` to skip
it; the AIC8800D80's set from `vendor:/etc/firmware/aic8800d80/`, or, since 03.11.2026, the AIC8801's eleven files (`fmacfw_patch.bin` among them since 01.12.2026) from
the root of `vendor:/etc/firmware/` - the HY300 T08 - into the same directory, the one the driver reads), plus `MANIFEST.json` and `REPORT.txt`. The report is also written as `BERICHT.txt`, byte-identical;
the German name goes out together with the German switches, after `v0.9`.

### `--profile <board>`: a panel row out of the board's own `panel_config.ini`

```
installer/h713-extract update.img -o out --profile hy300-pro     # -> out/boards/hy300-pro/panel.env
```

Writes one further file, `boards/<board>/panel.env`, in the `boards/` profile format (shell
`KEY=value`, see `boards/README.md`). Where every value comes from:

| Part | Count | Source |
|---|---|---|
| straight out of the ini | 23 | one `PANEL_*` per member of the panel row, each with its ini section, spelling and line number in the comment above it |
| derived | 2 | `PANEL_PLL_N_PLUS_1 = floor(PanelDCLK * 7 * 2 / links / 24 MHz)` - reproduces the three values anybody has measured (36, 41, 43); `PANEL_LAYER_X = max(PanelHsync + PanelHBP - 77, 0)` - the HY310 read 0x37 = 55 back from `0x0528008c` at the U-Boot prompt on 22.09.2026 |
| register reads | 4 | `unknown`, with the register to read named: `0x05800000[4:3]`, `0x058c0018` (twice) and `0x05280084[31:16]` |

Nine checks (`C1`..`C9`) run over the result and land in the file as comments plus a
`PANEL_CHECKS` line: front porches, the total-minus-one convention, the sync polarities, the
refresh and the PLL error, the LVDS bit rate per lane, the register field widths the vendor's own
`setLvdsConfig` enforces, the project id against the table we already have, the backlight channel,
and the spread-spectrum word. **A `FAIL` means the file is not self-consistent** and makes the run
exit 1; a `WARN` is a thing to look at. A row with an `unknown` or a `MISSING KEY` in it describes
the panel, but it is not a measurement and must not be committed as one.

When the board named already has an installer profile, every field that profile carries is compared
with what the ini says and each difference is reported. On the HY310's own image the answer is
"every field the 'hy310' profile already carries comes out the same".

`PANEL_PIPELINE_COM` is the one per-board fact the writer cannot answer: the compression tag in
column 12 of the board's `projecttable.TSE` row (COM2 on the HY310, COM1 on the HY300 Pro). It is
written as `unknown` so the format is complete; the file that holds it is extracted, the reader is
not written yet.

### The two board description files in `pq/`

Two of the files under `pq/` are not picture tables at all. They describe the **board**, they are
plain text, and nothing on the device reads them - they are read here, on the host, by the tools
that have to answer what a foreign projector's hardware is.

| File | Vendor path | What it is for |
|---|---|---|
| `pq/panel_config.ini` | `vendor:/etc/tvconfig/panel_config/panel_config.ini` | the panel: raster, LVDS ports, currents, spread spectrum, the backlight PWM. `h713-extract --profile` turns it into the panel row of a board profile |
| `pq/camprjspe.ini` | `system:/system/camprjspe.ini` | the optics constants of autofocus and auto-keystone (`F`, `Whalf`, `Hhalf`, `U1`, `U2`, `Vdec`, `LCD_O`, `DLP_AXIS`, `fdd` ...), the camera's PID/VID, and a CRC the vendor checks over five of them |

Both are checked for their mandatory keys and hashed into the manifest like every other artifact.

One more text file sits next to them but **is** installed: `pq/audio_config.ini` (`vendor:/etc/tvconfig/audio_config.ini`,
since 26.10.2026), the vendor's audio settings with the volume curve `[Volume] volume_curve[00..100]`. The extractor checks
that curve the way `h713-tv` reads it (101 values in quarter dB, rising from 1 to 100, within -512..120) and the installer
puts the file into `/etc/h713/tvconfig/` as the optional group `audio`; `h713-tv` takes the curve only with
`tv.conf` `volume_curve = vendor` (the L018's board sets it, [h713-tv](h713-tv.md)). Without it the built-in curve applies.
The vendor reads each of them from more than one place - `PanelControl` tries `/oem`, `/Reserve0`
and the vendor path, and `read_ini_flle` tries `/oem/camprjspe.ini` before `/system/camprjspe.ini`.
`/oem` is the `media_data` partition, which is in none of the inputs this tool opens, so the copies
above are the ones it takes; the report names the partition each came from.

**The two TSE databases need no extra step.** `database.TSE` (gamma states, the attribute names) and
`pq_custom.TSE` (the PQ module curves) are part of the display artifact set and have been extracted
since the beginning - they land as `boot/mips/database.TSE` and `boot/mips/pq_custom.TSE`, out of the
bootloader FAT's `mips/` directory (with `vendor:/etc/display/mips/` as the cross-check). Anything
reading gamma or PQ curves reads them from there. `boot/mips/database.TSE` is also the one display
artifact that tells the two H713 projectors apart, so it is an identification feature as well.

The boot logo is the one file that does not come from `mips/` but from the ROOT of the same FAT,
because that is where U-Boot looks for it: `h713_disp init <id> logo` reads `bootlogo.bmp` at the root
of whichever partition the display artifacts come from, which on our layout is `/boot/bootlogo.bmp`.
It is checked like the rest - BMP signature, one plane, 24 bpp, uncompressed, and the geometry against
the board profile's panel - but a finding there is reported, never fatal: U-Boot takes width and height
from the file's own header, and a missing logo costs a picture during boot, not the boot.

**Deliberately not extracted**, although they lie in the same partition: `fastbootlogo.bmp` (the
fastboot-mode logo - our U-Boot has no such mode), `font24.sft`/`font32.sft` (the vendor bootloader's
text fonts), `magic.bin` (512 bytes of ASCII, purpose unknown), `bat/` (battery icons of a tablet
template - a projector has no battery) and `wavefile/` (that same template's e-paper waveforms). None of
them is read by our chain and none stands for a stock behaviour we lack; the report names them, and the
full device dump keeps them anyway.

## Structure checks and the manifest

Every artifact is checked, not just copied: the boot package's own checksum and item table, the EDID
header and its per-block checksums, the ELF symbol table and patch-block chain for the audio patch, an
INI/XML/SQLite parse for the picture tables, and - for the display artifacts - long-filename FAT
directory entries plus each file's 16-byte `TSE` header. The display firmware itself is checked against a
table of known revisions (size and sha256); an unrecognised revision is reported plainly rather than
accepted silently, and every `ProjectID_0x*.TSE` file is still extracted so the right one can be chosen at
runtime. `MANIFEST.json` and `REPORT.txt` record path, size, sha256, where each file came from, and
whether it matched its reference.

The manifest keys are English since stage 3 of doku/121: the artifact list is `files` (entries carry
`path`, `size`, `sha256`, `origin`, `checks`, `error`, `reference_ok`, `reference_device`), the input is
`input`, and the summary lists are `not_extracted`, `deviations`, `warnings` and `observations`. The
structure is otherwise unchanged; the complete old → new table is in `installer/tests/TEXTS-extract.md`.

## Device profiles

Two H713 projectors share the same Allwinner reference design (`h713_tuna_p3`) but ship their own
firmware:

| Profile | Device | Stock build |
|---|---|---|
| `hy310` | HY310 | 2025-07-24 (`Projector07241019`) |
| `l018` | L018 | 2025-05-14 (`Projector05141211`) |

The device is recognised two ways: a sha256 of the whole input file against known images, or - for
`--part`/`--fex-dir` runs and unseen images - a bundle of content signatures (boot-package hash, U-Boot
and ARISC version strings, vendor build fingerprint, and the one MIPS artifact that differs between the
two devices, `mips/database.TSE`). A profile is accepted when at least one strong signature matches and
none contradicts; contradicting signatures leave the device **unknown**, and the tool then falls back to
best-effort extraction against the closest profile, with every deviation listed in the report rather than
silently accepted.

## Exit codes and limits

Exit 0: known device, everything checked and reference-identical. Exit 1: unknown image (best-effort,
with a deviation list) or a known device with missing/mismatched parts - the output is still written.
Exit 2: a hard error, including an `--out` directory that already belongs to a different device.

Pure Python standard library, including its own read-only ext4 and FAT reader - no `debugfs`, no
`e2fsprogs`, so it runs the same on Windows (`--use-debugfs` is the counter-check and needs `e2fsprogs`).
It only reads its input: HDCP/DRM keys are never touched even when present, and the fonts, the
fastboot logo and the battery-animation files from the same vendor partition are deliberately left out
(the list is above). It compares against the
two profiles above and no others - the project carries board profiles for more H713 projectors, and
`h713-install identify` uses all of them, but the extractor's reference table is the pair.

Details: doku/108-plan-vendordaten.md, doku/nachtlog/S42-r2-extract.md.
