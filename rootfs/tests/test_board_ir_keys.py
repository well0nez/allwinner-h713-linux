#!/usr/bin/env python3
"""board_ir_keys and set_ir_keys of rootfs/install-projekt.sh: the IR_KEYS board key and the udev rule it makes."""

import os
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "install-projekt.sh")
RULES = "etc/udev/rules.d/71-h713-ir-keys.rules"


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
        script = 'set -u\nwarn() { echo "WARN $*" >&2; }\nPROJECT_ROOT=%s H713_BOARD=t H713_VARIANT=%s\n%s\nboard_ir_keys\n' % (
            self.root, variant, function("board_ir_keys"))
        p = subprocess.run(["bash", "-c", script], capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def test_unset_is_nothing(self):
        self.board("")
        self.assertEqual(self.run_fn()[:2], (0, ""))

    def test_words_are_read_and_the_variant_wins(self):
        self.board('IR_KEYS="0x10=KEY_MENU"\n', 'IR_KEYS="0x98=KEY_RECORD 0xA1=KEY_F3"\n')
        self.assertEqual(self.run_fn()[:2], (0, "0x10=KEY_MENU"))
        self.assertEqual(self.run_fn("v")[:2], (0, "0x98=KEY_RECORD 0xA1=KEY_F3"))

    def test_a_word_that_is_not_scancode_equals_key_stops_the_build(self):
        for bad in ("98=KEY_RECORD", "0x98", "0x98=record", "0x98=KEY_record", "0xZZ=KEY_MENU", "0x98=KEY_X;rm", "$(id)", "0x1234567=KEY_MENU"):
            self.board("IR_KEYS='%s'\n" % bad)
            rc, out, err = self.run_fn()
            self.assertEqual(rc, 1, bad)
            self.assertIn("IR_KEYS", err)


class Writing(unittest.TestCase):
    def setUp(self):
        self.tree = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tree, True)

    def run_fn(self, words):
        script = "set -u\n%s\nset_ir_keys %s '%s'\n" % (function("set_ir_keys"), self.tree, words)
        return subprocess.run(["bash", "-c", script], capture_output=True, text=True)

    def rules(self):
        with open(os.path.join(self.tree, RULES)) as f:
            return f.read()

    def test_one_key_becomes_one_property_on_the_ir_receiver(self):
        self.assertEqual(self.run_fn("0x98=KEY_RECORD").returncode, 0)
        text = self.rules()
        self.assertIn('ATTRS{name}=="sunxi-ir", ENV{KEYBOARD_KEY_98}="record", ENV{.H713_IR_KEYS}="1"', text)
        self.assertIn('ENV{.H713_IR_KEYS}=="1", IMPORT{builtin}="keyboard"', text)   # the builtin on a line of its own, after the properties
        self.assertLess(text.index("KEYBOARD_KEY_98"), text.index("IMPORT{builtin}"))

    def test_several_keys_and_the_case_udev_wants(self):
        self.run_fn("0x98=KEY_RECORD 0xA1=KEY_F3")
        text = self.rules()
        self.assertIn('ENV{KEYBOARD_KEY_98}="record", ENV{KEYBOARD_KEY_a1}="f3"', text)      # hex digits lower case, key names lower case without KEY_

    def test_a_removed_device_and_other_nodes_are_skipped(self):
        self.run_fn("0x98=KEY_RECORD")
        text = self.rules()
        for line in ('ACTION=="remove", GOTO="h713_ir_keys_end"', 'SUBSYSTEM!="input", GOTO="h713_ir_keys_end"',
                     'KERNEL!="event[0-9]*", GOTO="h713_ir_keys_end"', 'LABEL="h713_ir_keys_end"'):
            self.assertIn(line, text)

    @unittest.skipUnless(shutil.which("udevadm"), "no udevadm")
    def test_udev_accepts_the_file(self):
        p = subprocess.run(["udevadm", "verify", "--help"], capture_output=True, text=True)
        if p.returncode != 0:
            self.skipTest("this udevadm has no verify")
        self.run_fn("0x98=KEY_RECORD")
        p = subprocess.run(["udevadm", "verify", os.path.join(self.tree, RULES)], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)


if __name__ == "__main__":
    unittest.main()
