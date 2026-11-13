#!/usr/bin/env python3
"""board_hostname_pretty and set_pretty_hostname of rootfs/install-projekt.sh: the HOSTNAME_PRETTY board key, read like the others (variant over board)."""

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


class Pretty(unittest.TestCase):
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
        script = 'set -u\nwarn() { echo "WARN $*" >&2; }\nPROJECT_ROOT=%s H713_BOARD=t H713_VARIANT=%s\n%s\nboard_hostname_pretty\n' % (
            self.root, variant, function("board_hostname_pretty"))
        p = subprocess.run(["bash", "-c", script], capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def test_unset_is_nothing(self):
        self.board("")
        self.assertEqual(self.run_fn()[:2], (0, ""))

    def test_a_name_is_read(self):
        self.board('HOSTNAME_PRETTY="HY300 Pro X1BQ"\n')
        self.assertEqual(self.run_fn()[:2], (0, "HY300 Pro X1BQ"))

    def test_the_variant_wins(self):
        self.board('HOSTNAME_PRETTY="Board name"\n', 'HOSTNAME_PRETTY="Variant (X1BQ)"\n')
        self.assertEqual(self.run_fn("v")[:2], (0, "Variant (X1BQ)"))

    def test_a_name_that_could_break_machine_info_stops_the_build(self):
        for bad in ('has "quotes"', "has $dollar", "back`tick", "back\\\\slash", " leading space", "x" * 64):
            self.board("HOSTNAME_PRETTY='%s'\n" % bad)
            rc, out, err = self.run_fn()
            self.assertEqual(rc, 1, bad)
            self.assertIn("HOSTNAME_PRETTY", err)


class Writing(unittest.TestCase):
    def setUp(self):
        self.tree = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tree, True)
        self.info = os.path.join(self.tree, "etc", "machine-info")

    def run_fn(self, name):
        script = "set -u\n%s\nset_pretty_hostname %s '%s'\n" % (function("set_pretty_hostname"), self.tree, name)
        self.assertEqual(subprocess.run(["bash", "-c", script], capture_output=True, text=True).returncode, 0)

    def read(self):
        with open(self.info) as f:
            return f.read()

    def test_a_new_file(self):
        self.run_fn("HY300 Pro X1BQ")
        self.assertEqual(self.read(), 'PRETTY_HOSTNAME="HY300 Pro X1BQ"\n')

    def test_other_lines_stay(self):
        os.makedirs(os.path.dirname(self.info))
        with open(self.info, "w") as f:
            f.write('ICON_NAME=video-display\nCHASSIS=embedded\n')
        self.run_fn("HY300 Pro X1BQ")
        self.assertEqual(self.read(), 'ICON_NAME=video-display\nCHASSIS=embedded\nPRETTY_HOSTNAME="HY300 Pro X1BQ"\n')

    def test_its_own_line_is_replaced_not_doubled(self):
        os.makedirs(os.path.dirname(self.info))
        with open(self.info, "w") as f:
            f.write('PRETTY_HOSTNAME="Old name"\nCHASSIS=embedded\n')
        self.run_fn("New (name)")
        self.assertEqual(self.read(), 'PRETTY_HOSTNAME="New (name)"\nCHASSIS=embedded\n')


if __name__ == "__main__":
    unittest.main()
