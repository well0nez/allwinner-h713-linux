#!/usr/bin/env python3
"""h713-repeat: a stand-in for cage calls wlr_keyboard_set_repeat_info(25, 600) into a stand-in for libwlroots, with the library
preloaded in between, and keys.conf says what arrives (stdlib only, needs cc)."""

import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "h713-repeat.c")


@unittest.skipUnless(shutil.which("cc"), "needs a C compiler (the build container has one); nothing is built on the host otherwise")
class Repeat(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.mkdtemp()
        cls.addClassCleanup(shutil.rmtree, cls.dir, True)
        d = cls.dir
        for cmd in (["cc", "-shared", "-fPIC", "-o", os.path.join(d, "libwlr.so"), os.path.join(HERE, "fakewlr.c")],
                    ["cc", "-o", os.path.join(d, "fakecage"), os.path.join(HERE, "fakecage.c"), "-L" + d, "-lwlr", "-Wl,-rpath," + d],
                    ["cc", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-o", os.path.join(d, "libh713-repeat.so"), SRC, "-ldl"]):
            subprocess.run(cmd, check=True)

    def arrives(self, conf, preload=True):
        """What the stand-in for wlroots was given, with keys.conf = conf (None: no file) and the library loaded or not."""
        env = dict(os.environ, H713_KEYS_CONF=os.path.join(self.dir, "keys.conf"))
        if conf is None:
            env["H713_KEYS_CONF"] = os.path.join(self.dir, "none")
        else:
            with open(os.path.join(self.dir, "keys.conf"), "w") as f:
                f.write(conf)
        if preload:
            env["LD_PRELOAD"] = os.path.join(self.dir, "libh713-repeat.so")
        p = subprocess.run([os.path.join(self.dir, "fakecage")], capture_output=True, text=True, env=env)
        self.assertEqual(p.returncode, 0, p.stderr)
        return tuple(int(x) for x in p.stdout.split())

    def test_without_the_library_cage_gets_its_own_numbers(self):
        self.assertEqual(self.arrives("repeat_rate = 15\nrepeat_delay = 500\n", preload=False), (25, 600))

    def test_no_file_leaves_cages_numbers(self):
        self.assertEqual(self.arrives(None), (25, 600))

    def test_a_file_without_the_lines_leaves_cages_numbers(self):
        self.assertEqual(self.arrives("volume_step = 5\nlauncher_keys = KEY_HOMEPAGE\n"), (25, 600))

    def test_the_two_lines_replace_them(self):
        self.assertEqual(self.arrives("# keys\nrepeat_delay = 500\nrepeat_rate = 15\n"), (15, 500))

    def test_one_line_replaces_one(self):
        self.assertEqual(self.arrives("repeat_rate = 10\n"), (10, 600))
        self.assertEqual(self.arrives("repeat_delay = 800   # slow\n"), (25, 800))

    def test_a_rate_of_zero_is_no_repeat(self):
        self.assertEqual(self.arrives("repeat_rate = 0\n"), (0, 600))

    def test_a_value_out_of_range_or_not_a_number_is_ignored(self):
        for bad in ("repeat_rate = 101", "repeat_rate = -3", "repeat_rate = fast", "repeat_delay = 50", "repeat_delay = 5000",
                    "repeat_delay =", "repeat_rate = 12abc", "#repeat_rate = 5", "xrepeat_rate = 5", "repeat_rates = 5"):
            self.assertEqual(self.arrives(bad + "\n"), (25, 600), bad)

    def test_the_last_good_line_counts(self):
        self.assertEqual(self.arrives("repeat_rate = 10\nrepeat_rate = bad\nrepeat_rate = 12\n"), (12, 600))

    def test_spaces_and_tabs_do_not_matter(self):
        self.assertEqual(self.arrives("  repeat_rate\t=\t20  \n\trepeat_delay=450\n"), (20, 450))


if __name__ == "__main__":
    unittest.main()
