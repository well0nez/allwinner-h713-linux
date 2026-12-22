# Heelly HY320 Mini with TA033_V1.7_38F4

This report describes one Heelly HY320 Mini that booted Debian from eMMC after recovery. The display, cooling sequence and working Wi-Fi driver were checked on the actual projector.

## Specimen

| Item | Observation |
|---|---|
| Product label | Heelly HY320 Mini |
| PCB marking | `TA033_V1.7_38F4` |
| Assembly sticker | `18-00-0016`, 720P 12V |
| SoC | Allwinner H713. FEL tool reported `soc=00001860`. |
| RAM | 1 GiB DDR3. The captured vendor BOOT0 reported 636 MHz. |
| Storage | 8 GB class eMMC. The captured BOOT0 identified MMC 5.1 and reported 7456 MB. |
| LCD flex marking | `FPC-CXHD006-V1`. The board connector is marked LVDS. |
| Display on this unit | 1280 × 720 using U-Boot display selector `0x34`. Patterns and the Debian console were observed on the wall. |
| Wireless device | Package marking `EA6521QF`. The working Debian driver was the SeekWave SDIO stack, with the matching OEM radio firmware. |
| Serial | PCB pads marked `UART0-TX` and `GND`. Logs were captured with a USB UART adapter at 115200 baud. Verify signal voltage on the actual PCB before connecting a receiver. |

The adapted Linux device tree inherited the HY200 QZ713DF-A1 model string. The physical board ID comes from the silkscreen. The flex marking and tested mode identify this specimen. A panel datasheet, electrical pinout and independent verification of the full LCD timings are still missing.

## Failure before recovery

After a full flash with a different Magcubic image, vendor BOOT0 still initialized DDR3 and eMMC and loaded a boot package. The serial log stopped at `BL3-1` with `hardware error 3`. The exact cause of that message was not independently isolated. ROM FEL remained available over the service USB connection.

## Start Debian from RAM

1. Connect the identified projector in its existing FEL mode. Check for USB `1f3a:efe8` and confirm the SoC with `sunxi-fel version`. Attach only the target projector to the recovery tool.
2. Use an H713-aware FEL tool and a board-matched SPL/U-Boot build. The local baseline included the port's `probe-v0.97.1-beta` tooling, a U-Boot source snapshot at `c97e5c6bb78d0747fc02c213375eadda3734380e` and a TF-A source snapshot at `287dca2fe892e9a911dbcdffc071e5995fac1a99`. The builds included local adaptations. A compatible build needs the board's DRAM parameters and the matched display artifacts obtained by the owner.
3. Use a temporary U-Boot command that waits for the Linux FIT and the wrapped Debian initramfs. The following example matches the tested project's file layout. The file names stand for verified local build outputs. The RAM build is configured to run `bootm 0x52000000 0x53000000` after the transfers.

   ```sh
   sunxi-fel -v uboot heelly-ram.bin \
     write 0x52000000 heelly-simplefb.fit \
     write 0x53000000 heelly-console.uimg
   ```

4. Verify the fan before the first projected test. On this assembly, U-Boot set `PH17`, waited two seconds and completed display initialization with `h713_disp init 0x34 logo` before setting `PB5` for the lamp. The boot configuration clears the lamp output if this start fails. The observed fan or lamp behaviour takes priority over an assumed GPIO mapping. Use the enclosed projector with the fan fitted.
5. Confirm that patterns and the Debian console remain visible. Check the kernel command line and boot source. Confirm the Wi-Fi association and an SSH login before using the installation as the only way to reach the device.

The early experiments established that U-Boot could show a stable logo for at least one minute. Some early Linux handoffs produced intermittent patterns or a blank illuminated panel. A later simple framebuffer handoff held the console. The board-specific cooling path was retained during the later AFBD tests. Keep the lamp off when testing a change to fan control. Verify that the operating system preserves cooling before using the lamp for extended tests. [Upstream H713 project](https://github.com/well0nez/allwinner-h713-linux) · [Allwinner boot and FEL documentation](https://docs.u-boot.org/en/latest/board/allwinner/sunxi.html)

## Verified persistent installation

This table records the **eMMC user-area** layout and sizes from the initial installation receipt. LBAs use 512-byte sectors. Treat these numbers as specimen-specific data.

| Installed component | Start LBA | Length | Purpose |
|---|---:|---:|---|
| SPL/BOOT0 artifact | 16 | 32,768 bytes | First-stage loader written to the eMMC user area |
| U-Boot FIT | 2048 | 916,992 bytes | Main boot image |
| Boot ext4 image | 139264 | 33,554,432 bytes | Existing `bootloader_b` partition containing the Linux boot files |
| Debian ext4 image | 4998144 | 2,147,483,648 bytes | Root filesystem in the existing partition map |

The receipt records a matching SHA-256 readback for each range. The BOOT0 label in the first row refers to its role in the boot chain. The recorded LBA is in the user area and does not identify a hardware eMMC boot partition. The root filesystem mounted as `mmcblk0p25` and the boot filesystem as `mmcblk0p2` on this installation.

1. From RAM, confirm the board ID, storage device, partition boundaries and sector size. Save a verified copy of the pre-write user area and the original boot spans to separate storage. Record any readable hardware boot areas separately.
2. Check that the selected SPL, U-Boot FIT, board DT and Debian artifacts match the working RAM test. Compare their sizes and hashes against the installation plan. Stage all files and test the rollback route before writing.
3. Write only the planned, validated ranges from the recovery environment. Flush each write and compare the same byte range with the expected SHA-256. A changed partition table or differing baseline requires a new plan.
4. Disconnect service USB and perform a normal cold boot. Check the fan, logo, persistent root mount, display and SSH. Keep the known working fallback boot arguments together with the original boot sectors.

The later updater checked the exact existing U-Boot image in a 917,504-byte window at byte offset 1,048,576. The window is a separate verification span from the initial FIT write length above. It backed up the prior bytes, wrote at most three aligned sectors for the changed boot command and verified the full window. In the later configuration, U-Boot can load `h.scr` from the boot partition, with a known fallback path. The board-specific DT and boot script can be tested once before changing the default. Writing a replacement FIT or using a different partition layout requires fresh validation.

## Runtime results and limits

- The owner observed the Debian console and the projected IP address after normal power-on with the fan running. Debian, DHCP and SSH were used after recovery.
- A later boot was recorded without kernel command-line module blacklists. The board-specific configuration kept fan control with the working U-Boot path. Cedrus, AFBD, Panfrost and the available display-related modules were observed in that configuration. Driver binding gives a narrower result than a functional test of every feature.
- A hardware-decoded film was observed with smooth movement and correct colours after adjusting the display pipeline. Earlier versions showed an intermittent image or luma-only output. Miracast and the camera application were exercised separately. No end-to-end certification of HDMI input, CEC, thermal telemetry or every video format was performed.

The proposed documentation update records this hardware variant and its recovery procedure. A reusable upstream Heelly board profile still needs review of the original board data, boot configuration and ownership of the cooling controls.
