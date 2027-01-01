"""LCD_2C_713_5755A -- board profile. Data only, no vendor bytes: numbers, hashes and strings.

Sold as "HY300 PRO+" (Einyoumily), project type X1BQ; silkscreen LCD_2C_713_5755A-V1.0.0, 2025-05-16. One unit, its owner's
(GitHub calumchisholm, issue #16), who wrote these values down as a variant of hy200_qz713df_a1 (pull request #17); a board of
its own here because the silkscreen, the panel lines and the accelerometer's mounting are its own.

Shape: installer/h713/profiles/SCHEMA.md. Source tags used in the comments below:
  D  = the owner's eMMC dump (read over ADB on 06.11.2026) and his h713-install identify row over it
  A0 = docs/subsystems/mips.md ("vendor boot path")
  F  = installer/tests/fixtures/firmware-revisions.json (display.bin revisions + HDCP wait site)
"""

_STOCK = {
    "android": "11",                         # D: fingerprint ":11/"; system build.prop ro.build.version.release
    "sunxi_version": None,                   # a device does not carry it
    "build_fingerprint": "Allwinner/h713_tuna_p3/h713-tuna_p3:11/RP1A.201005.006/projector07251705:user/release-keys",
    "uboot_version": "U-Boot 2018.05-00026-gdfcfa80-dirty (Jul 25 2025 - 17:03:31 +0800)",
    "arisc_version": "TV-303  ARISC  00.00.00.09 Date:Jul 25 2025",
    "package_items": {                       # D: sunxi-package at LBA 24576 (32800 identical); monitor and optee are the
        "u-boot":  ( 638976, "89e019e5c4ed50ce13300da0ccdfa09dbeccf87afccde0545f1b73ac3172d697"),   # HY300PRO-G-EU's
        "monitor": (  66060, "95596d11aa6d10c0f3c8ef2c0d6fa01446be320c412decc201a5b547d6475ed7"),
        "scp":     ( 176132, "c1adeb9303459ea6bc6de99074e8b4396110e979ddd6a23f3498bead7ef97e7d"),
        "optee":   ( 275328, "9b3addd56be7b1fe8d5fbcaafed191239ed77bde5190f91e6725b7ffa8916b61"),
        "dtb":     (  73728, "64c1fc953f4d42dc7122930fd868e54ae6cb041e0f8c8f93e1d494079e922c9c"),
    },
    "vendor_size": 114421760,                # D: vendor_a in the super LP metadata
    # The MIPS database is the HY300 Pro+'s of 2025-09 (27e2abad...), so it does not pin this firmware down.
    "strong_features": ("scp_sha256", "uboot_sha256", "dtb_sha256", "uboot_version", "arisc_version", "build_fingerprint"),
}

PROFILE = {
    "id": "lcd_2c_713_5755a",
    "name": "LCD_2C_713_5755A (HY300 PRO+ X1BQ)",
    "description": "HY300 PRO+ (Einyoumily, project type X1BQ) -- LCD_2C_713_5755A, DDR3 792 MHz, stock build 2025-07-25",
    # Since 15.11.2026 the owner's own build of this repository runs from its eMMC, built as a variant of the HY200 QZ713DF A1.
    # No image of this board's own tree and U-Boot base has run yet.
    "status": "partial",
    "verified_by": None,
    "soc": "H713 (sun50iw12)",
    "stock": _STOCK,
    "dram": {                                # D: the 24 words of his boot0 at LBA 16 and 256; 22 of them the A1's
        "clk": 792, "type": 3, "zq": 0x7b7bfb, "odt_en": 1, "para1": 0x10f4, "para2": 0x04000000,
        "mr0": 0x1c70, "mr1": 0x40, "mr2": 0x18, "mr3": 0,
        "tpr0": 0x4a2195, "tpr1": 0x2423190, "tpr2": 0x8b061, "tpr3": 0xb4787896,
        "tpr4": 0, "tpr5": 0x48484848, "tpr6": 0x48, "tpr7": 0x1620121e,
        "tpr8": 0, "tpr9": 0, "tpr10": 0, "tpr11": 0x44340000, "tpr12": 0x6666, "tpr13": 0xb4016103,
        "source": "the owner's dump of 06.11.2026, vendor boot0 at LBA 16 and 256 (h713-install identify row)",
    },
    "layout": {
        "disk_sectors": 15269888,            # D: the unit's own eMMC
        "first_usable": 73728,
        "entries": 26,
        "partitions": [                      # D: his GPT; the HY200 QZ713DF A1's table
            ("bootloader_a",       73728,    65536, None),
            ("bootloader_b",      139264,    65536, None),
            ("env_a",             204800,      512, None),
            ("env_b",             205312,      512, None),
            ("boot_a",            205824,   131072, None),
            ("boot_b",            336896,   131072, None),
            ("vendor_boot_a",     467968,    65536, None),
            ("vendor_boot_b",     533504,    65536, None),
            ("super",             599040,  4194304, None),
            ("misc",             4793344,    32768, None),
            ("vbmeta_a",         4826112,      256, None),
            ("vbmeta_b",         4826368,      256, None),
            ("vbmeta_system_a",  4826624,      128, None),
            ("vbmeta_system_b",  4826752,      128, None),
            ("vbmeta_vendor_a",  4826880,      128, None),
            ("vbmeta_vendor_b",  4827008,      128, None),
            ("frp",              4827136,     1024, None),
            ("empty",            4828160,    30720, None),
            ("metadata",         4858880,    32768, None),
            ("private",          4891648,    32768, None),
            ("dtbo_a",           4924416,     4096, None),
            ("dtbo_b",           4928512,     4096, None),
            ("media_data",       4932608,   557056, None),
            ("Reserve0_a",       5489664,    32768, None),
            ("Reserve0_b",       5522432,    32768, None),
            ("UDISK",            5555200,  9714655, None),
        ],
        "raw": [("boot0_sdcard.fex", 16), ("boot0_sdcard.fex", 256),
                ("boot_package.fex", 24576), ("boot_package.fex", 32800)],
        "sunxi_gpt_disagrees": None,         # unknown: no sys_partition.fex of this firmware
    },
    "unique_regions": [
        ("secure-storage", 12288, 2048, "HDCP keys, WLAN/BT MAC addresses, serial number"),
        ("private", "by-name", 32768, "Android secure storage partition"),
        ("Reserve0_a", "by-name", 32768, "panel_config.ini and calibration"),
        ("Reserve0_b", "by-name", 32768, "panel_config.ini and calibration"),
    ],
    "preserve_on_restore": ("private", "Reserve0*", "bootloader_a", "bootloader_b", "media_data"),
    "mips": {
        "sources": ("bootloader_b", "bootloader_a", "vendor:/etc/display/mips"),   # A0 section 4; D: the same 19 files in all three
        "revisions": [                       # F, row "HY200 QZ713_V2": the LPDDR3 HY300 Pro+ of 2025 carries the same file
            {"size": 1255664, "sha256": "4628cbaf8c93ea12ec59e871e4250facf0773daae722b251c73f1fad81e80c2c",
             "name": "HY200 QZ713_V2", "hdcp_wait_va": 0x4b13d538},
        ],
    },
    "panel": {                               # D: identify row; the other lines of his panel_config.ini are not posted
        "declared_project_id": 0x34,
        "width": 1280, "height": 720, "dual_port": None,
        "htotal": None, "vtotal": None, "dclk_hz": None,
        "hsync": None, "vsync": None, "hbp": None, "vbp": None,
        "hsync_pol": None, "vsync_pol": None,
        "pwm_channel": None, "pwm_freq": None,
        "source": "the owner's identify row (06.11.2026)",
    },
    "reference": None,                       # extracted by its owner, not here
    "expected": {
        "package_items": dict((n, size) for n, (size, _h) in _STOCK["package_items"].items()),
        "package_item_sha256": dict((n, h) for n, (_s, h) in _STOCK["package_items"].items()),
        "uboot_version": _STOCK["uboot_version"], "dtb_compatible": "allwinner,tv303",
        "arisc_version": _STOCK["arisc_version"], "vendor_size": _STOCK["vendor_size"],
        "libmspsound_sha256": "61f349440c08dd28ef1289f463a7934b3213b15518113ff1044f881bf237e8c4",
        "build_fingerprint": _STOCK["build_fingerprint"], "sunxi_version": None,
        "mips_database_sha256": "27e2abad947f319b7b5da229f1b078a6a986592718f98dcd745215338fcd4f81",
    },
    "board_dt": "sun50i-h713-lcd-2c-713-5755a",   # boards/lcd-2c-713-5755a/board.env KERNEL_DTB (0361)
    "uboot_board": "lcd_2c_713_5755a",       # boards/lcd-2c-713-5755a/board.env UBOOT_BOARD
}
