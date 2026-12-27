# Magcubic HY320 LCD Projector with HY350_QZ713_V2

The retail name on this unit is Magcubic HY320 LCD Projector. The board photographs identify it as `HY350_QZ713_V2`. Full Debian diagnostics ran from RAM on this specimen, with working Wi-Fi and SSH.

## Specimen

| Item | Observation | Source |
|---|---|---|
| PCB marking | `HY350_QZ713_V2` | PCB silkscreen in the owner photographs |
| SoC | Allwinner H713, visible on the package. FEL reported `soc=00001860`. | Package marking and ROM FEL version output |
| RAM | 1 GiB class DDR3. The RAM image reported about 924 MiB to Linux. The photos show four packages. The visible markings are consistent with Samsung `K4B2G0846C-HYH9`. | Package photographs and Linux RAM-boot diagnostics |
| Storage | Package marking consistent with Samsung `KLM8G1GEND-B031`, 8 GB class eMMC. Linux did not complete enumeration, so the part number and CID were not confirmed by software. | Package photograph and the Linux eMMC initialization result |
| LCD flex | `FPC-FJ035FHD01-V3_A`, marked HXY. A 1920 × 1080 panel is plausible. Native resolution, panel selector and stable image output still need device confirmation. | Flex marking and owner photographs |
| Wireless module | Cdtech, reported marking `20800D4-00(htc)`. Runtime logs identify the AIC8800D80 U02 over SDIO, with functions `c8a1:0082` and `c8a1:0182`. | Module label, SDIO enumeration and Linux driver log |
| Serial | The UART connection was unavailable on the tested unit due to damaged pads. The working access paths were USB and Wi-Fi. | Owner inspection and the working RAM diagnostic connections |

Early RAM diagnostics used a HY200-derived device tree. A later RAM boot used the project's HY320 base with local changes. Upstream's HY350 profile gives a candidate starting point for the display and DRAM, pending confirmation on this retail specimen. [HY350 profile](https://github.com/well0nez/allwinner-h713-linux/tree/main/boards/hy350) · [HY320 profile](https://github.com/well0nez/allwinner-h713-linux/tree/main/boards/hy320)

## Start a full diagnostic system from RAM

1. Bring the unit into ROM FEL, confirm USB `1f3a:efe8` and inspect `sunxi-fel version`. Use a matching H713 SPL/U-Boot chain. The later trial used a HY320-derived U-Boot build with the project's vendor-derived DDR3 setup as its baseline. Treat this as a record of the tested build, with a fresh hardware check required for other revisions.
2. Build the FIT and wrapped initramfs together. The tested Linux release was 6.18.38. The full Debian 13 RAM environment includes its matching kernel modules, Bash, package tools, diagnostic tools and an SSH service. The working Wi-Fi setup used `aic8800_bsp` and `aic8800_fdrv`, with owner-supplied U02 firmware including `fw_patch_8800d80_u02.bin` and `fmacfw_8800d80_u02.bin`. USB networking is also useful for diagnostics. Configure local credentials and generate the SSH host keys at the deployment site.
3. Load the RAM-specific U-Boot image and Linux files with the H713-aware tool. This example uses the project's tested staging addresses. The matching U-Boot build waits for the Linux files and uses `bootm 0x52000000 0x53000000`.

   ```sh
   sunxi-fel -v uboot hy350-ram.bin \
     write 0x52000000 hy350-kernel.fit \
     write 0x53000000 hy350-init.uimg
   ```

4. Wait for the USB or Wi-Fi management connection. A test USB Ethernet gadget used `0525:a4a1`. Over SSH, check `/proc/cmdline`, `uname -r`, `findmnt /` and the controller paths under `/sys/class/mmc_host`. The diagnostic run intentionally left the projector lamp off.
5. Treat this as a volatile boot. Keep a working FEL setup available for the next power cycle. Verify a new kernel with the matching module tree before comparing multimedia results.

## eMMC initialization results

| Controller | Observed result |
|---|---|
| `4022000.mmc`, enumerated as `mmc0` | Host bound. Linux timed out waiting for the non-removable card and created no eMMC block device. |
| `4021000.mmc`, enumerated as `mmc1` | SDIO enumerated the AIC8800 module. The Debian RAM environment connected to Wi-Fi. |

```text
sunxi-mmc 4022000.mmc: initialized, max. request size: 2048 KB, uses new timings mode
mmc0: Card stuck being busy! __mmc_poll_for_busy
mmc0: Failed to initialize a non-removable card
```

The saved Linux 6.18.38 logs come from separate runs. Use the controller address to identify the device. The `400000` rate in the baseline `4021000.mmc` messages is for the SDIO radio.

| Run | Evidence | eMMC result |
|---|---|---|
| Baseline Debian RAM boot with a HY200-derived Device Tree | Kernel log beginning at the first `sunxi-mmc` entry (`0.901484` s) | `4022000.mmc` initialized at `0.920123` s. `mmc0` reported busy at `1.962786` s and failed at `1.983548` s. The separate SDIO card enumerated. |
| Legacy RAM boot with the Device Tree changes below | Saved configuration diff and kernel excerpt | `4022000.mmc` initialized at `0.947181` s. `mmc0` reported busy at `2.096314` s and failed at `2.103261` s. The one-bit width and 400 kHz limit come from the Device Tree. The actual eMMC bus rate was not measured. |
| Cold-start RAM diagnostic and reprobe | Saved USB diagnostic excerpt | The initial `mmc0` timeout occurred at `2.069386` s. A later reprobe hit a PC0 pin claim conflict. The PC0 message therefore belongs to the reprobe, after the initial timeout. |

```diff
 mmc2-pins {
-    pins = "PC0", "PC1", "PC5", "PC6", "PC8", "PC9", "PC10",
+    pins = "PC1", "PC5", "PC6", "PC8", "PC9", "PC10",
            "PC11", "PC13", "PC14", "PC15", "PC16";
 };

 mmc@4022000 {
+    no-sd;
+    no-sdio;
-    bus-width = <8>;
-    cap-mmc-highspeed;
-    mmc-ddr-1_8v;
-    mmc-hs200-1_8v;
-    mmc-hs400-1_8v;
-    max-frequency = <200000000>;
+    bus-width = <1>;
+    max-frequency = <400000>;
 };
```

The U-Boot attempts did not produce an eMMC read path. The unit's UART pads are damaged, and the saved USB diagnostics contain no command responses. There is no captured `mmc dev 1; mmc info` output from the upstream fork. The archived HY320 service package is a downloaded image and provides no evidence that the unit's original firmware boots. The confirmed working boot used FEL to load Debian into RAM.

## Pendrive, video and wireless follow-up

- The FAT32 pendrive was staged with Linux FIT and initramfs files. The trial first uploaded a U-Boot build through FEL and then handed the projector USB port over to the pendrive. The script waited for the cable swap, set `PL3` as a candidate VBUS switch, ran `usb reset` and tried to load both files from partition 2. No SSH or other successful boot was observed after the swap. Direct standalone USB boot remains unverified. The host-loaded RAM method above reached full Debian.
- With the matching modules included in RAM, a trial exposed Cedrus as `/dev/video0` and Panfrost as `/dev/dri/renderD128`. AFBD reported that the display was not running. The tests did not establish a working acceleration pipeline to the physical panel, with or without the module blacklist.
- The Wi-Fi driver advertised P2P client, group owner and device modes. A Smart View session and concurrent LAN/P2P operation still need testing on this specimen.

## What we do not know

- Whether this retail specimen matches the stock firmware used to define the upstream HY350 profile. The eMMC CID, a readable user-area dump and an offline `h713-install identify` result are still missing.
- Whether the original firmware on this unit still boots from eMMC. The Linux logs establish an initialization failure. They leave the cause open.
- Where eMMC initialization first fails in U-Boot. A diagnostic RAM build that records `version`, `mmc list`, `mmc dev 1` and `mmc info` over a working capture path would distinguish a reproduced U-Boot failure from the missing transcript.
- Whether the installed panel runs at 1920 × 1080 with the upstream HY350 timings. No working image on the physical panel was verified here.

If eMMC enumeration succeeds, record the CID and take a verified user-area backup before attempting any persistent installation. The dedicated HY350 profile remains profile-only. [HY320 board investigation #5](https://github.com/well0nez/allwinner-h713-linux/issues/5) · [HY320 board investigation #25](https://github.com/well0nez/allwinner-h713-linux/issues/25)
