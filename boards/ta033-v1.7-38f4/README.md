# TA033_V1.7_38F4

A fact sheet about one unit, written by its owner (Fiooodooor, pull request #29) and shortened here. **The DRAM values are not
certain:** the unit had been flashed with other firmware before anybody read it, so the values in `uboot.config` are those of that
firmware, not proven to be the board's. There is no installer profile and no image, and none is planned from these values alone.

| Item | Observation | Source |
|---|---|---|
| Status | **profile-only** | One owner specimen. The owner's adapted Debian build ran on it. |
| Sold as | Heelly HY320 Mini, assembly `18-00-0016`, 720P 12V | Product label and PCB sticker |
| PCB | `TA033_V1.7_38F4` | PCB silkscreen |
| SoC | Allwinner H713, `soc=00001860` | Live `sunxi-fel version` on 2026-12-27 |
| DRAM | 1 GiB DDR3. The captured UART log reported 636 MHz. The BOOT0 in the pre-Debian recovery dump declares 640 MHz. | Vendor UART log and offline `h713-install identify` below |
| LCD | Flex `FPC-CXHD006-V1`. The PCB connector is marked LVDS. Observed mode 1280 × 720, selector `0x34`. | Flex and PCB markings, projected test patterns, and the recovered firmware metadata |
| Storage | 8 GB class eMMC, MMC 5.1. The recovered user area is 7,818,182,656 bytes. | Vendor BOOT0 UART log and size of the verified user-area dump |
| Wi-Fi | SeekWave `EA6521QF` over SDIO | Package marking and working SeekWave driver in the owner build |
| UART | `UART0-TX` and `GND` pads, boot output captured at 115200 baud | PCB silkscreen and owner UART capture |
| Cooling and lamp | On the tested unit, the fan was enabled on PH17 first, the lamp on PB5 only after the display initialization had succeeded. (On the other boards here PH17 is the fan's tacho input; whether it differs on this one is open.) | Owner's staged display and cooling tests |

The owner's recovery also confirmed a cold Debian boot from eMMC. That test used a board adaptation outside this project. The entry records the hardware and observed sequence. The board remains outside the installer profile list and release builds.

## Identification of the pre-Debian recovery dump

`h713-install 0.2 identify` ran offline on the full eMMC user-area copy. SHA-256 verification against the saved checksum passed before identification. The copy was made after an earlier firmware flash and before installing Debian. The tool classified the layout as stock and reported that no profile matched. "Stock" here describes the layout recognized in this dump. It does not establish that the image was on the unit when it left the factory.

```text
input                 dump, stock
partitions            25
sunxi_version         -
build_fingerprint     ADT-3/adt3/adt3:10/QTT1.200116.002.B6/6245789:user/release-keys
uboot_version         U-Boot 2018.05-00022-g793eaa0 (Jul 15 2024 - 02:27:36 +0000) Allwinner Technology
arisc_version         TV-303  ARISC  00.00.00.09 Date:Jul 18 2024 Time: 15:24:29
scp_sha256            4a57dafd9bb95942bdc88cd17c5131b0720afb03c9dc02bdbd62932d3c6852da
uboot_sha256          0c7450d309792e39a0d65bd9983a8f785706e130a4e5c78eb48ae685e15f5b61
dtb_sha256            fb6f39ee4b0ba91a5bd47f06cf57110cd2d195a558a090213405282fe0c2d596
dtb_compatible        allwinner,tv303 arm,sun50iw12p1
mips_database_sha256  6d43b85a5880d34df0428f234c0c713ac1ca7ec28e551554137d967f60c380e4
vendor_size           113324032
display_bin_size      1252112
display_bin_sha256    49f698af43ce714a70e04390a9a81015faa5b228dbffc2d73cc384722f0b307b
project_id            0x34
panel                 1280x720
dram_clk    0x00000280   MHz: 640
dram_type   0x00000003
```

What the row says here: the display firmware (`49f698af...`) is "ADT-3 2024-09", the one of the LOSEI X9 and of the HY300 2023's second
unit; the device tree (`fb6f39ee...`) is the HY300 T08's of 2024-04; a U-Boot with the same version string lies as a second boot package on
the T08 of issue #7. So this is firmware of the T08 family, which fits an update image made for other units.

The remaining BOOT0 timing words from the same identification are recorded in [`uboot.config`](uboot.config) for probe development. The archived BOOT0 with 640 MHz matches the July 2024 trial image readback. The UART-reported 636 MHz is a separate observation.

## What we do not know

- The original factory firmware, the DRAM parameters it shipped with, and whether it is still available for this assembly.
- A panel datasheet, independent timing and pinout measurements, and the UART signal voltage.
- A tested upstream kernel Device Tree or installer profile specific to this PCB.
- Whether another TA033 revision uses the same display and cooling connections.
