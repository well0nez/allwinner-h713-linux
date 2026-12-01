# h713-splash - the boot logo kept on the wall

U-Boot draws the boot logo (`/boot/bootlogo.bmp`, [h713_disp init ... logo](../uboot/commands.md)) before Linux starts. When the kernel's display
driver registers its framebuffer, the console takes the screen over and clears it: the wall shows a black picture with a blinking cursor
until the first program draws, the input page, a few seconds later. `h713-splash` closes that gap. As soon as the framebuffer exists
it draws the logo into it again, hides the console's cursor and lowers the console log level so that no kernel message is printed over the
logo. h713-tv replaces it when its page opens.

It is installed and enabled in every image (`h713-splash.service`, `rootfs/install-projekt.sh` 5j2) and does nothing where it does not
apply: it needs a 32-bit framebuffer and an uncompressed 24-bit BMP of the framebuffer's size (1280x720 on the boards that show a logo).
Anything else is left alone, with one line in the journal.

| `/etc/h713/splash.conf` | |
|---|---|
| `hold = yes` | the default; `no` makes the service do nothing |
| `quiet_console = yes` | the default; once a logo has been drawn, the console log level is set to 1 so that kernel messages do not appear over it. `no` keeps the level, the messages show |

The messages are not lost: they stay in `dmesg` and the journal. The level stays at 1 until the next boot (`sysctl kernel.printk` or
`quiet_console = no` change that); the service does not put it back when the page opens. `#` starts a comment in the file, which an image
ships with both lines commented out.

## The timeline

| Time after the kernel starts | What the wall shows |
|---|---|
| before about 3.3 s | U-Boot's logo |
| about 3.3 s | the console takes the framebuffer: black, with a cursor |
| about 3.4 s | `h713-splash` draws the logo again, the cursor is hidden |
| about 10 s | h713-tv opens the input page over it |

The service starts at about 2 s and waits for `/dev/fb0`, so the blank between the second and the third row is the time one write
takes, a few frames.

## The cache

`/boot` is mounted at about the time the framebuffer appears, and converting the BMP to the framebuffer's format takes about 0.4 s. So the
first draw comes from a cache, `/var/lib/h713-splash/logo.xrgb` with `logo.json` (the framebuffer's geometry and the BMP's size and
modification time it was made from), and the BMP is looked at afterwards:

- no cache yet (the first boot of an image): the BMP is converted, drawn and cached. This boot shows the cursor for those 0.4 s;
- a BMP that has changed: converted and cached, and drawn at once when the boot is younger than 8 s. After that a page may be up, so
  the new logo only waits in the cache for the next boot;
- a cache of another geometry is not used;
- a BMP that this cannot draw (another size, 8 bit, compressed, a header that does not add up), or no BMP on a `/boot` that is mounted: the
  cache is dropped, so the old logo is not drawn on the boots after. U-Boot shows the BMP, or nothing, and the wall should show the same;
- `/boot` not mounted at all after the eight seconds of waiting (a slow or failed mount): the cache is kept, the logo may only be late;
- a root file system that is still read-only when the cache is to be written: the write is tried again for five seconds.

To replace the logo, put the new BMP on `/boot/bootlogo.bmp`; the next boot caches it, the one after shows it from the start.

## Journal lines

`journalctl -u h713-splash`: `logo drawn at uptime 3.58 s (framebuffer seen at 3.53 s)` (the gap between the two is the time the script itself took); `hold = no, nothing to do`; `no 32 bpp framebuffer ... nothing to do`;
`no logo (...) and no cache, nothing to draw`; `... is 640x360, 24 bpp ...: left alone` (the size or format is not the framebuffer's);
`the logo has changed; cached for the next boot`; `... is not mounted after 8 s, the cache is kept`; `only N of M bytes written`.

## The unit's ordering

The unit has no dependency but the journal's socket and nothing is ordered after it. It is `Type=simple`, not a oneshot: where there is no
framebuffer the script waits for one for up to 15 s, and a oneshot would keep the boot's job queue open (`systemctl is-system-running`
says `starting`) for that long. It must not get `PrivateTmp=`, `ProtectSystem=` or
`StateDirectory=`: each orders it after `systemd-tmpfiles-setup` or a mount, which moved its start from 2 s to 3.7 s, behind the console's
takeover, and the cursor was on the wall for most of a second. It writes its one cache file itself, as root. `Nice=-15` is there
because the boot is busy at that moment; it adds no dependency. On the X1BQ it shortened the time from seeing the framebuffer to the
logo to about 50 ms.

The console's cursor can also be switched off for the whole boot with `vt.global_cursor_default=0` on the kernel command line; with that
the blank between the takeover and the logo has no cursor in it. That is a choice for the board's boot arguments, not for this script.

## Tests

`python3 -m unittest discover -s userspace/h713-splash/tests` (stdlib only, ~3 s): a regular file as the framebuffer, a fake sysfs
beside it, a BMP and a cache directory; pixel format and stride, bottom-up and top-down BMPs, the cursor and the log level, `hold = no`,
a logo of the wrong size or depth, the cache across boots without the BMP, a changed logo early and late in the boot.
