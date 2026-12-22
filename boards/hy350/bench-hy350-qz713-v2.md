# Magcubic HY320 LCD Projector with HY350_QZ713_V2

The retail name on this unit is Magcubic HY320 LCD Projector. The board photographs identify it as `HY350_QZ713_V2`. Full Debian diagnostics ran from RAM on this specimen, with working Wi-Fi and SSH.

## Specimen

| Item | Observation |
|---|---|
| PCB marking | `HY350_QZ713_V2` |
| SoC | Allwinner H713, visible on the package. FEL reported `soc=00001860`. |
| RAM | 1 GiB class DDR3. The RAM image reported about 924 MiB to Linux. The photos show four packages. The visible markings are consistent with Samsung `K4B2G0846C-HYH9`. |
| Storage | Package marking consistent with Samsung `KLM8G1GEND-B031`, 8 GB class eMMC. Linux did not complete enumeration, so the part number and CID were not confirmed by software. |
| LCD flex | `FPC-FJ035FHD01-V3_A`, marked HXY. A 1920 × 1080 panel is plausible. Native resolution, panel selector and stable image output still need device confirmation. |
| Wireless module | Cdtech, reported marking `20800D4-00(htc)`. Runtime logs identify the AIC8800D80 U02 over SDIO, with functions `c8a1:0082` and `c8a1:0182`. |
| Serial | The UART connection was unavailable on the tested unit due to damaged pads. The working access paths were USB and Wi-Fi. |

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

The conservative RAM trial changed the active `mmc2-pins` group and `mmc@4022000` node as shown below. The same initialization failure returned. The 400 kHz value is the configured maximum for the trial. A U-Boot trial also failed to reach readiness. The complete CMD1 request/response trace and physical VCC, VCCQ and reset measurements are still missing. The evidence leaves both power or configuration faults and media faults open.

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

Keep the eMMC unchanged until a reliable identification and read path is available. If enumeration succeeds, first collect the CID and make a verified user-area backup. Capture the full pre-write layout before designing a persistent bootloader installation for this board. A layout from a different H713 projector is unsuitable as a substitute.

## Pendrive, video and wireless follow-up

- The FAT32 pendrive was staged with Linux FIT and initramfs files. The trial first uploaded a U-Boot build through FEL and then handed the projector USB port over to the pendrive. The script waited for the cable swap, set `PL3` as a candidate VBUS switch, ran `usb reset` and tried to load both files from partition 2. No SSH or other successful boot was observed after the swap. Direct standalone USB boot remains unverified. The host-loaded RAM method above reached full Debian.
- With the matching modules included in RAM, a trial exposed Cedrus as `/dev/video0` and Panfrost as `/dev/dri/renderD128`. AFBD reported that the display was not running. The tests did not establish a working acceleration pipeline to the physical panel, with or without the module blacklist.
- The Wi-Fi driver advertised P2P client, group owner and device modes. A Smart View session and concurrent LAN/P2P operation still need testing on this specimen.

This report extends the record for retail-labeled HY320 variants and links the relevant board profile. It is not a request to mark the upstream HY350 configuration as fully verified. [HY320 board investigation #5](https://github.com/well0nez/allwinner-h713-linux/issues/5) · [HY320 board investigation #25](https://github.com/well0nez/allwinner-h713-linux/issues/25)
