#!/usr/bin/env python3
"""board_repeat and set_key_repeat of rootfs/install-projekt.sh: the REPEAT_DELAY_MS and REPEAT_RATE board keys and what they do to keys.conf."""

import os
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "install-projekt.sh")


def function(name):
    with open(SCRIPT) as f:
        text = f.read()
    return re.search(r"^%s\(\) \{.*?^\}" % name, text, re.S | re.M).group(0)


class Reading(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.root, True)

    def board(self, board_env, variant_env=None):
        d = os.path.join(self.root, "boards", "t")
        os.makedirs(os.path.join(d, "variants", "v"), exist_ok=True)
        with open(os.path.join(d, "board.env"), "w") as f:
            f.write("BOARD_ID=t\n" + board_env)
        if variant_env is not None:
            with open(os.path.join(d, "variants", "v", "variant.env"), "w") as f:
                f.write(variant_env)

    def run_fn(self, variant=""):
        script = 'set -u\nwarn() { echo "WARN $*" >&2; }\nPROJECT_ROOT=%s H713_BOARD=t H713_VARIANT=%s\n%s\nboard_repeat\n' % (
            self.root, variant, function("board_repeat"))
        p = subprocess.run(["bash", "-c", script], capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def test_unset_is_two_dashes(self):
        self.board("")
        self.assertEqual(self.run_fn()[:2], (0, "- -"))

    def test_the_values_are_read_and_the_variant_wins(self):
        self.board("REPEAT_DELAY_MS=700\nREPEAT_RATE=20\n", "REPEAT_RATE=15\n")
        self.assertEqual(self.run_fn()[:2], (0, "700 20"))
        self.assertEqual(self.run_fn("v")[:2], (0, "700 15"))

    def test_the_ends_of_the_ranges_are_fine(self):
        for d, r in (("100", "0"), ("2000", "100")):
            self.board("REPEAT_DELAY_MS=%s\nREPEAT_RATE=%s\n" % (d, r))
            self.assertEqual(self.run_fn()[:2], (0, "%s %s" % (d, r)))

    def test_a_leading_zero_is_decimal_and_comes_out_without_it(self):
        self.board("REPEAT_DELAY_MS=0100\nREPEAT_RATE=010\n")
        self.assertEqual(self.run_fn()[:2], (0, "100 10"))              # not 64 and 8 (octal)
        self.board("REPEAT_DELAY_MS=0700\nREPEAT_RATE=08\n")
        rc, out, err = self.run_fn()
        self.assertEqual((rc, out), (0, "700 8"))
        self.assertNotIn("value too great", err)

    def test_the_sources_check_runs_it_before_the_build_starts(self):
        # `board_repeat` stops a bad value up front, with the other board keys, not at step 5 after the whole bootstrap
        text = open(SCRIPT).read()
        self.assertRegex(text, r'! board_repeat >/dev/null; then errors=1')

    def test_out_of_range_and_nonsense_stop_the_build(self):
        for bad in ("REPEAT_DELAY_MS=99", "REPEAT_DELAY_MS=2001", "REPEAT_DELAY_MS=fast", "REPEAT_DELAY_MS=-5", "REPEAT_RATE=101",
                    "REPEAT_RATE=1.5", "REPEAT_RATE=x", "REPEAT_RATE=-1"):
            self.board(bad + "\n")
            rc, out, err = self.run_fn()
            self.assertEqual(rc, 1, bad)
            self.assertIn("REPEAT_", err)


class Writing(unittest.TestCase):
    def setUp(self):
        self.tree = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tree, True)
        os.makedirs(os.path.join(self.tree, "etc/h713"))
        self.conf = os.path.join(self.tree, "etc/h713/keys.conf")
        with open(self.conf, "w") as f:
            f.write("volume_step = 5\nrepeat_delay = 600\nrepeat_rate = 25\non_start = launcher\n")

    def run_fn(self, delay, rate):
        script = "set -u\n%s\nset_key_repeat %s %s %s\n" % (function("set_key_repeat"), self.tree, delay, rate)
        return subprocess.run(["bash", "-c", script], capture_output=True, text=True).returncode

    def read(self):
        with open(self.conf) as f:
            return f.read()

    def test_both_lines_are_replaced_and_the_others_stay(self):
        self.assertEqual(self.run_fn("500", "15"), 0)
        self.assertEqual(self.read(), "volume_step = 5\nrepeat_delay = 500\nrepeat_rate = 15\non_start = launcher\n")

    def test_a_dash_leaves_a_line_alone(self):
        self.assertEqual(self.run_fn("-", "15"), 0)
        self.assertEqual(self.read(), "volume_step = 5\nrepeat_delay = 600\nrepeat_rate = 15\non_start = launcher\n")
        self.assertEqual(self.run_fn("450", "-"), 0)
        self.assertIn("repeat_delay = 450\nrepeat_rate = 15\n", self.read())

    def test_a_rate_of_zero_is_written(self):
        self.assertEqual(self.run_fn("-", "0"), 0)
        self.assertIn("repeat_rate = 0\n", self.read())

    def test_a_keys_conf_without_the_lines_is_an_error(self):
        with open(self.conf, "w") as f:
            f.write("volume_step = 5\n")
        self.assertEqual(self.run_fn("500", "-"), 1)
        self.assertEqual(self.run_fn("-", "15"), 1)


if __name__ == "__main__":
    unittest.main()
