# h713-repeat - how fast a held key repeats in Kodi

Wayland leaves the repeat of a held key to the client: the compositor tells it a rate and a delay, and Kodi repeats on that basis (and
then scrolls a held list faster and faster). Kodi runs under `cage` on this image, and `cage` hard-codes the two numbers (its `seat.c`:
25 a second after 600 ms) and has no setting for them. Kodi has none either: its settings and `advancedsettings.xml` have no keyboard
repeat, and the one remote-repeat setting there, `remotedelay`, changed nothing for these keys (tried at its maximum, 20, with the
remote). The numbers are therefore replaced where `cage` sets them.

`libh713-repeat.so` is loaded into `cage` (`LD_PRELOAD` in `h713-kodi.service`). It stands in front of the one call that sets the
numbers, `wlr_keyboard_set_repeat_info()`, and puts the two values of `/etc/h713/keys.conf` in place of `cage`'s:

```
repeat_delay = 600     # milliseconds before a held key repeats, 100..2000
repeat_rate  = 25      # repeats a second, 0..100 (0 = none)
```

The values above are `cage`'s own, so an image without the lines, or with a line that is not a number in range, behaves as it
always did. They are one setting for every key that reaches Kodi: the remote's, a USB or Bluetooth keyboard's and, through
`h713-pad` (docs/tools/h713-pad.md), a gamepad's. Fewer repeats a second slows a held key and so the scrolling of a held list; a longer delay
makes a single press less likely to repeat.

**When it counts.** The library reads `keys.conf` when `cage` finds a keyboard, so a change takes effect when Kodi is started
again (`systemctl restart h713-kodi`, or leave Kodi and open it from the launcher); `h713-pad` reads it when it starts
(`systemctl restart h713-pad`). `h713-keys` checks the two lines like its own and logs one that is out of range.

**On a board.** `REPEAT_DELAY_MS` and `REPEAT_RATE` in `board.env` or `variant.env` write the two lines into the image's `keys.conf`
(`boards/README.md`).

**Not covered.** The Browser and Desktop modes run under `labwc`, which has its own repeat in its `rc.xml`; they are not
touched. The kernel's repeat of the IR remote (500 ms, then 125 ms, `h713-keys`) is separate and is used by the volume and focus keys,
not by Kodi.

The library is C (`userspace/h713-repeat/h713-repeat.c`, `make cross`, built by `release/build-all.sh` with the other userspace
tools). Its tests (`userspace/h713-repeat/tests`, needs `cc`) run a stand-in for `cage` against a stand-in for `libwlroots` with
the library preloaded in between.
