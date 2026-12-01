# tools/x1bq-stick - a stick (or card) root for an X1BQ-class unit

For a unit that runs the release rootfs from a USB stick instead of the eMMC (FEL-loaded kernel, `root=/dev/sda1`).
The unit and what was measured on it: [boards/hy200-qz713df-a1](../../boards/hy200-qz713df-a1/README.md), section "A third firmware".

| File | What it does |
|---|---|
| `populate-stick-root.sh ROOT EXTRACT_OUT [--wifi-env F] [--ssh-key K] [--no-chown]` | writes into the extracted rootfs `ROOT`: the firmware, the picture tables and the display artefacts (`/boot/mips`, which `h713-tv`'s gamma control needs) from an `installer/h713-extract` run, `fstab` (`commit=30`), journald volatile, the systemd hardware watchdog off, a shorter wait for the `hy310-keys` partition, no `h713-remote-pair` (this unit's remote is infrared); optional Wi-Fi settings and an SSH key. Plain file writes into `ROOT`; as root unless `--no-chown` |

What a stick root needs that the eMMC install provides:

- **EHCI0/OHCI0 enabled** (the device tree has them): the only USB socket is PHY 0, which is dual-routed; MUSB in host mode waits forever for
  VBUS, and the CDC console is gone with EHCI0 on.
- **`hy310-edid.bin` at boot.** The ARISC driver reads it at probe; without it there is no `/dev/video1`, no `h713-tv` and nothing reaches the
  panel. The release rootfs ships none of the proprietary files, so the script places them from an `h713-extract` run.
- **A short wait for the `hy310-keys` partition.** `h713-hdcp-key.service` waits 90 s for it and a stick has none; the script writes a drop-in
  that shortens the device job to 5 s.
- **No hardware watchdog, a volatile journal, `commit=30`.** Small synced writes to a stick can stall for seconds (3 to 9 s were seen on one
  stick that read at 28 MB/s), and the project's 16 s hardware watchdog would reset the SoC on a long enough stall. With the journal in RAM
  and `commit=30` the stalls became rarer. Remove `/etc/systemd/system.conf.d/90-x1bq-no-watchdog.conf` on any root that is not a stick.
- **No `h713-remote-pair`.** It scans for the stock BLE remote for ever while none is bonded, which takes radio time from Wi-Fi (one chip, one
  antenna); this unit's remote is infrared.

The root needs the ext4 label `h713root`. Nothing here touches the projector or its eMMC.
