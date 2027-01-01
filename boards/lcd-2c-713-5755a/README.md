# LCD_2C_713_5755A

Sold as "HY300 PRO+" (Einyoumily), project type X1BQ, stock Android 11 of 2025-07-25. One unit, its owner's (GitHub
`calumchisholm`, [issue #16](https://github.com/well0nez/allwinner-h713-linux/issues/16)), who brought our system up on it by himself and
wrote down what stands here. He did it as a variant of [`hy200-qz713df-a1`](../hy200-qz713df-a1/); it is a board of its own because the
silkscreen, the panel lines and the accelerometer's mounting are its own. Nobody working on this repository has one in hand.

| | |
|---|---|
| Status | **partial**: the owner's own build of this repository, as that variant, runs from its eMMC since 15.11.2026. An image of this directory, with its own tree and U-Boot base, has not run |
| Verified by | nobody |
| Profile | `installer/h713/profiles/lcd_2c_713_5755a.py` |
| Image | TEST only: `release/build-all.sh --board lcd-2c-713-5755a --test-image --version vX.Y` |
| Kernel DTB | `sun50i-h713-lcd-2c-713-5755a` (kernel `0361`): the HY200 QZ713DF A1's tree, which ran on the unit, with the elog addresses of its own display firmware |
| U-Boot base | `lcd_2c_713_5755a_defconfig`: the A1's at 792 MHz, with the panel lines below (`CONFIG_H713_PANEL_PH15_PH8_PH9`) |
| PCB | silkscreen `LCD_2C_713_5755A-V1.0.0`, 2025-05-16; four Samsung K4B2G0846Q (DDR3, 1 GiB), Samsung KLM8G1GEME eMMC; buttons `UBOOT` and `POWERON`; three pads `T` `R` `G`, not probed |
| DRAM | DDR3, 792 MHz; the 24 words of his boot0 at LBA 16 and 256 are the A1's |
| Panel | 1280x720, declared project id `0x34` |
| Panel lines | PF6 (supply) and PH16 (reset) as on the A1, and PH15, PH8, PH9 held high with a pull-down: read from the pin configuration of the running stock Android. PH19 is untouched there |
| Display firmware | `display.bin` 1 255 664 B, `4628cbaf...`: the file the LPDDR3 "HY300 Pro+" of 2025 carries (`hy200-qz713-v2`), HDCP wait site `0x4b13d538` |
| eMMC | 15 269 888 sectors, 26 GPT entries with `Reserve0_a`/`Reserve0_b`, `UDISK` last; the A1's table |
| Wi-Fi, Bluetooth | AIC8800; both work (the owner) |
| Fan, lamp | tacho PH13 (5670 rpm at boot), lamp and fan enable PB5, as the A1 |
| Focus | a hand wheel; the stock step table on PH4..PH7 moves nothing |
| Accelerometer | SC7A20, mounted the other way up from the HY310's (180 degrees about y); `KEYSTONE` in `board.env` |
| Remote | infrared, NEC address `0x00` with commands of its own (kernel `0359`); the input-switch key opens the launcher and Home stays Kodi's (`IR_KEYS`, `LAUNCHER_KEYS`); the power key starts the unit from the gate |

## What works, what does not

By the owner, on his unit with his build: picture, sound, Wi-Fi, Bluetooth, the remote, the fan, the power key off and on, Kodi, the
settings page, the keystone, the HDMI input with sound from a laptop (1080p60). Not tried: HDCP, standby, CEC.

**The white panel** ([issue #22](https://github.com/well0nez/allwinner-h713-linux/issues/22)): on some power-ons after the unit has been off for a while the
panel stays white with the lamp off, while Linux runs. A pulse of 10 to 100 ms on PH15 brings the picture back (four of four cases); a
pulse in U-Boot's boot command did not prevent it. The cause is open.

## What is set here, and what is left to its owner

`VOLUME_OFFSET_DB=7.5` and `OSD_DIM=0.8` are the owner's values for his unit. The automatic keystone stays off as on every board; it is a
switch on the settings page, and `at_start = on` in `/etc/h713/keystone.conf` adds one run at the start of the box.

## Moving from the variant to this board

A unit that was installed as `hy200-qz713df-a1` / `projector07251705` says so in `/etc/h713/board`, and the installer goes by that file.
Before installing an image of this board over it, as root on the unit:

```bash
printf 'board = lcd-2c-713-5755a\nproject_id = 0x34\n' > /etc/h713/board
```

## What we do not know

- whether the image built from this directory shows its picture: the tree and the U-Boot base were put together here
- the white panel's cause, and what the stock kernel's device tree calls PH15 (on the HY310 it is `lcd_standby`)
- the panel's timings in its own `panel_config.ini`, beyond size and project id
- whether a second unit with this label is the same board
