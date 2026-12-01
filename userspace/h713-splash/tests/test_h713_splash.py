"""h713-splash against a fake framebuffer: a regular file as /dev/fb0, a sysfs directory beside it, a BMP, a cache directory, and files
for the console's log level, the terminals and the uptime. Stdlib only.

python3 -m unittest discover -s userspace/h713-splash/tests
"""

import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "h713-splash")
W, H = 4, 2


def bmp(pixels, w=W, h=H, bpp=24, top_down=False, comp=0):
    """A BMP of rows of (r, g, b), the top row first; stored bottom row first unless top_down."""
    rowb = (w * 3 + 3) & ~3
    rows = list(pixels)
    if not top_down:
        rows.reverse()
    body = b"".join(b"".join(bytes((b, g, r)) for r, g, b in row).ljust(rowb, b"\0") for row in rows)
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54)
    head += struct.pack("<IiiHHIIiiII", 40, w, -h if top_down else h, 1, bpp, comp, len(body), 2835, 2835, 0, 0)
    return head + body


PIX = [[(255, 0, 0), (0, 255, 0), (0, 0, 255), (1, 2, 3)],
       [(10, 20, 30), (40, 50, 60), (70, 80, 90), (255, 255, 255)]]


def xrgb(pixels, stride=W * 4):
    out = b""
    for row in pixels:
        out += b"".join(bytes((b, g, r, 0)) for r, g, b in row).ljust(stride, b"\0")
    return out


class Splash(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.mkdtemp(prefix="h713-splash-test-")
        self.addCleanup(shutil.rmtree, self.t, True)
        t = self.t
        os.makedirs(os.path.join(t, "sysfb"))
        self.sysfb("virtual_size", "%d,%d" % (W, H))
        self.sysfb("bits_per_pixel", "32")
        self.sysfb("stride", str(W * 4))
        open(os.path.join(t, "fb0"), "wb").write(b"\xaa" * (W * 4 * H))
        self.write_bmp(bmp(PIX))
        open(os.path.join(t, "printk"), "w").write("4 4 1 7")
        open(os.path.join(t, "tty0"), "w").close()
        open(os.path.join(t, "uptime"), "w").write("3.50 10.00\n")

    def sysfb(self, name, value):
        open(os.path.join(self.t, "sysfb", name), "w").write(value + "\n")

    def write_bmp(self, data):
        open(os.path.join(self.t, "logo.bmp"), "wb").write(data)

    def run_splash(self, **extra):
        t = self.t
        env = dict(os.environ, H713_SPLASH_FB=os.path.join(t, "fb0"), H713_SPLASH_SYSFB=os.path.join(t, "sysfb"),
                   H713_SPLASH_BMP=os.path.join(t, "logo.bmp"), H713_SPLASH_CACHE=os.path.join(t, "cache"),
                   H713_SPLASH_CONF=os.path.join(t, "splash.conf"), H713_SPLASH_PRINTK=os.path.join(t, "printk"),
                   H713_SPLASH_TTYS=os.path.join(t, "tty0"), H713_SPLASH_UPTIME=os.path.join(t, "uptime"),
                   H713_SPLASH_WAIT_FB="0.3", H713_SPLASH_WAIT_BMP="0.3")
        env.update(extra)
        p = subprocess.run([SCRIPT], capture_output=True, text=True, env=env, timeout=20)
        self.assertEqual(p.returncode, 0, p.stderr)        # it never fails the boot
        return p.stdout

    def fb(self):
        return open(os.path.join(self.t, "fb0"), "rb").read()

    def test_draws_the_logo_bottom_up_bmp_into_xrgb(self):
        out = self.run_splash()
        self.assertEqual(self.fb(), xrgb(PIX))
        self.assertIn("logo drawn", out)

    def test_top_down_bmp_and_a_padded_stride(self):
        self.sysfb("stride", str(W * 4 + 16))
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xaa" * ((W * 4 + 16) * H))
        self.write_bmp(bmp(PIX, top_down=True))
        self.run_splash()
        self.assertEqual(self.fb(), xrgb(PIX, stride=W * 4 + 16))

    def test_hides_the_cursor_and_lowers_the_console_log_level(self):
        self.run_splash()
        self.assertEqual(open(os.path.join(self.t, "tty0")).read(), "\033[?25l")
        self.assertEqual(open(os.path.join(self.t, "printk")).read(), "1 4 1 7")

    def test_quiet_console_can_be_turned_off(self):
        open(os.path.join(self.t, "splash.conf"), "w").write("quiet_console = no   # keep the kernel's messages\n")
        self.run_splash()
        self.assertEqual(open(os.path.join(self.t, "printk")).read(), "4 4 1 7")
        self.assertEqual(self.fb(), xrgb(PIX))

    def test_hold_no_does_nothing(self):
        open(os.path.join(self.t, "splash.conf"), "w").write("hold = no\n")
        out = self.run_splash()
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))
        self.assertEqual(open(os.path.join(self.t, "printk")).read(), "4 4 1 7")
        self.assertIn("hold = no", out)

    def test_a_logo_of_the_wrong_size_is_left_alone_and_said(self):
        self.write_bmp(bmp([[(1, 1, 1)] * 5] * 2, w=5, h=2))
        out = self.run_splash()
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))
        self.assertIn("left alone", out)

    def test_a_compressed_or_8_bit_logo_is_left_alone(self):
        data = bytearray(bmp(PIX))
        data[28:30] = struct.pack("<H", 8)
        self.write_bmp(bytes(data))
        self.assertIn("left alone", self.run_splash())
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))

    def test_a_framebuffer_that_is_not_32_bit_is_left_alone(self):
        self.sysfb("bits_per_pixel", "16")
        out = self.run_splash()
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))
        self.assertIn("nothing to do", out)

    def test_no_logo_and_no_cache_says_so(self):
        os.unlink(os.path.join(self.t, "logo.bmp"))
        self.assertIn("nothing to draw", self.run_splash())
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))

    def test_the_first_run_caches_the_picture_and_the_next_one_draws_from_it_without_the_bmp(self):
        self.run_splash()
        cache = os.path.join(self.t, "cache")
        self.assertEqual(open(os.path.join(cache, "logo.xrgb"), "rb").read(), xrgb(PIX))
        self.assertEqual(json.load(open(os.path.join(cache, "logo.json")))["geometry"], [W, H, W * 4])
        os.unlink(os.path.join(self.t, "logo.bmp"))                         # /boot is not mounted yet
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xaa" * (W * 4 * H))
        out = self.run_splash()
        self.assertEqual(self.fb(), xrgb(PIX))                              # drawn at once from the cache
        self.assertIn("is not mounted", out)                                 # /boot has not come up: that may be a delay, the cache stays
        self.assertTrue(os.path.exists(os.path.join(cache, "logo.xrgb")))

    def test_a_mounted_boot_without_a_logo_drops_the_cache(self):
        self.run_splash()
        os.unlink(os.path.join(self.t, "logo.bmp"))
        out = self.run_splash(H713_SPLASH_MOUNTPOINT="/")                  # a mount point that is one: the logo is gone, not late
        self.assertIn("dropped", out)
        self.assertFalse(os.path.exists(os.path.join(self.t, "cache/logo.xrgb")))

    def test_a_cache_that_is_not_an_object_is_ignored_and_replaced(self):
        self.run_splash()
        open(os.path.join(self.t, "cache/logo.json"), "w").write("[]")
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xaa" * (W * 4 * H))
        self.run_splash()
        self.assertEqual(self.fb(), xrgb(PIX))                              # drawn from the BMP
        self.assertIsInstance(json.load(open(os.path.join(self.t, "cache/logo.json"))), dict)

    def test_a_bmp_with_a_header_that_does_not_add_up_is_left_alone(self):
        data = bytearray(bmp(PIX))
        data[10:14] = struct.pack("<I", 20)                                  # pixel data "inside" the header
        self.write_bmp(bytes(data))
        self.assertIn("does not add up", self.run_splash())
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))
        self.assertFalse(os.path.exists(os.path.join(self.t, "cache/logo.xrgb")))

    def test_the_console_log_level_is_left_alone_where_no_logo_is_drawn(self):
        self.write_bmp(bmp([[(1, 1, 1)] * 5] * 2, w=5, h=2))
        self.run_splash()
        self.assertEqual(open(os.path.join(self.t, "printk")).read(), "4 4 1 7")

    def test_a_changed_logo_is_drawn_when_the_boot_is_early_and_cached(self):
        self.run_splash()
        new = [[(9, 9, 9)] * W] * H
        self.write_bmp(bmp(new))
        self.run_splash()
        self.assertEqual(self.fb(), xrgb(new))
        self.assertEqual(open(os.path.join(self.t, "cache/logo.xrgb"), "rb").read(), xrgb(new))

    def test_a_changed_logo_is_only_cached_when_the_boot_is_late(self):
        self.run_splash()
        new = [[(9, 9, 9)] * W] * H
        self.write_bmp(bmp(new))
        open(os.path.join(self.t, "uptime"), "w").write("20.00 50.00\n")      # the input page may be up: no drawing over it
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xbb" * (W * 4 * H))
        out = self.run_splash()
        self.assertIn("cached for the next boot", out)
        self.assertEqual(open(os.path.join(self.t, "cache/logo.xrgb"), "rb").read(), xrgb(new))
        self.assertEqual(self.fb(), xrgb(PIX))       # the old cache was drawn at once, the new logo only cached

    def test_a_cache_for_another_geometry_is_not_used(self):
        self.run_splash()
        meta = os.path.join(self.t, "cache/logo.json")
        data = json.load(open(meta))
        data["geometry"] = [W + 1, H, (W + 1) * 4]
        json.dump(data, open(meta, "w"))
        os.unlink(os.path.join(self.t, "logo.bmp"))
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xaa" * (W * 4 * H))
        self.run_splash()
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))

    def test_a_logo_that_cannot_be_drawn_drops_the_cache_instead_of_drawing_the_old_one(self):
        self.run_splash()
        self.write_bmp(bmp([[(1, 1, 1)] * 5] * 2, w=5, h=2))                # a replacement of the wrong size
        self.run_splash()
        self.assertFalse(os.path.exists(os.path.join(self.t, "cache/logo.xrgb")))
        open(os.path.join(self.t, "fb0"), "wb").write(b"\xaa" * (W * 4 * H))
        self.run_splash()
        self.assertEqual(self.fb(), b"\xaa" * (W * 4 * H))                 # nothing is drawn: the old logo is not the one U-Boot shows

    def test_a_cache_that_cannot_be_written_is_said_after_a_try_again(self):
        cache = os.path.join(self.t, "cache")
        os.makedirs(cache)
        os.chmod(cache, 0o500)
        self.addCleanup(os.chmod, cache, 0o700)
        if os.access(cache, os.W_OK):
            self.skipTest("running as a user that ignores directory permissions")
        out = self.run_splash(H713_SPLASH_WAIT_CACHE="0.6")
        self.assertIn("cache not written", out)
        self.assertEqual(self.fb(), xrgb(PIX))                              # the logo was drawn all the same

    def test_no_framebuffer_at_all_is_not_an_error(self):
        os.unlink(os.path.join(self.t, "fb0"))
        self.assertIn("nothing to do", self.run_splash())


if __name__ == "__main__":
    unittest.main()
