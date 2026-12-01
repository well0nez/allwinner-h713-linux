#!/usr/bin/env python3
"""board_launcher_keys and set_launcher_keys of rootfs/install-projekt.sh: the LAUNCHER_KEYS board key and what it does to a tree."""

import os
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "install-projekt.sh")
KEYS_SRC = os.path.join(HERE, "..", "..", "userspace", "h713-keys")
HOME_XML = "var/lib/h713-kodi/.kodi/userdata/keymaps/h713-home.xml"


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
        script = 'set -u\nwarn() { echo "WARN $*" >&2; }\nPROJECT_ROOT=%s H713_BOARD=t H713_VARIANT=%s H713_KEYS_SRC=%s\n%s\nboard_launcher_keys\n' % (
            self.root, variant, KEYS_SRC, function("board_launcher_keys"))
        p = subprocess.run(["bash", "-c", script], capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def test_unset_is_nothing(self):
        self.board("")
        self.assertEqual(self.run_fn()[:2], (0, ""))

    def test_names_are_read_and_the_variant_wins(self):
        self.board('LAUNCHER_KEYS="KEY_HOMEPAGE"\n', 'LAUNCHER_KEYS="KEY_RECORD KEY_MENU"\n')
        self.assertEqual(self.run_fn()[:2], (0, "KEY_HOMEPAGE"))
        self.assertEqual(self.run_fn("v")[:2], (0, "KEY_RECORD KEY_MENU"))

    def test_a_word_that_is_no_key_name_stops_the_build(self):
        for bad in ("record", "KEY_record", "KEY_X; rm", "KEY-RECORD", "$(id)"):
            self.board("LAUNCHER_KEYS='%s'\n" % bad)
            rc, out, err = self.run_fn()
            self.assertEqual(rc, 1, bad)
            self.assertIn("LAUNCHER_KEYS", err)

    def test_only_keys_that_can_open_the_launcher_are_accepted(self):
        for no in ("KEY_SOURCE", "KEY_HOMEPAGE KEY_BOGUS", "KEY_POWER", "KEY_VOLUMEUP", "KEY_UP", "KEY_OK", "KEY_BACK", "KEY_F4"):
            self.board("LAUNCHER_KEYS='%s'\n" % no)         # unknown to h713-keys, or known but with a meaning of its own
            rc, out, err = self.run_fn()
            self.assertEqual(rc, 1, no)
            self.assertIn("can open the launcher", err)
        self.board("LAUNCHER_KEYS='KEY_SEARCH KEY_VOICECOMMAND KEY_HOMEPAGE'\n")
        self.assertEqual(self.run_fn()[:2], (0, "KEY_SEARCH KEY_VOICECOMMAND KEY_HOMEPAGE"))

    def test_the_accepted_names_are_all_in_the_keys_table_of_h713_keys(self):
        # the list is the page's own (h713-settings launcher_keys_load): h713-keys must know every one, or it rejects the whole line
        allowed = re.search(r'local allowed="([^"]*)"', open(SCRIPT).read()).group(1).split()
        with open(os.path.join(KEYS_SRC, "h713-keys")) as f:
            table = re.search(r"^CODES = \{.*?^NAMES = ", f.read(), re.S | re.M).group(0)
        for name in allowed:
            self.assertIn('"%s"' % name, table, name)

class Writing(unittest.TestCase):
    def setUp(self):
        self.tree = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tree, True)
        os.makedirs(os.path.join(self.tree, "etc/h713"))
        os.makedirs(os.path.dirname(os.path.join(self.tree, HOME_XML)))
        self.conf = os.path.join(self.tree, "etc/h713/keys.conf")
        with open(self.conf, "w") as f:
            f.write("volume_step = 5\nlauncher_keys = KEY_HOMEPAGE\non_start = launcher\n")
        with open(os.path.join(self.tree, HOME_XML), "w") as f:
            f.write("<keymap/>\n")

    def run_fn(self, keys):
        script = "set -u\n%s\nset_launcher_keys %s '%s'\n" % (function("set_launcher_keys"), self.tree, keys)
        return subprocess.run(["bash", "-c", script], capture_output=True, text=True).returncode

    def read(self):
        with open(self.conf) as f:
            return f.read()

    def test_a_launcher_key_that_is_not_home_leaves_home_to_kodi(self):
        self.assertEqual(self.run_fn("KEY_RECORD"), 0)
        self.assertEqual(self.read(), "volume_step = 5\nlauncher_keys = KEY_RECORD\non_start = launcher\n")     # the other lines stay
        self.assertFalse(os.path.exists(os.path.join(self.tree, HOME_XML)))                                      # Home is Kodi's own

    def test_home_among_the_keys_keeps_the_keymap_that_sends_home_to_the_launcher(self):
        self.assertEqual(self.run_fn("KEY_HOMEPAGE KEY_RECORD"), 0)
        self.assertEqual(self.read().splitlines()[1], "launcher_keys = KEY_HOMEPAGE KEY_RECORD")
        self.assertTrue(os.path.exists(os.path.join(self.tree, HOME_XML)))

    def test_a_tree_without_the_keymap_is_no_error(self):
        os.unlink(os.path.join(self.tree, HOME_XML))
        self.assertEqual(self.run_fn("KEY_RECORD"), 0)

    def test_a_keys_conf_without_the_line_is_an_error(self):
        with open(self.conf, "w") as f:
            f.write("volume_step = 5\n")
        self.assertEqual(self.run_fn("KEY_RECORD"), 1)


if __name__ == "__main__":
    unittest.main()
