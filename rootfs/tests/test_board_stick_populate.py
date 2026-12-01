#!/usr/bin/env python3
"""tools/x1bq-stick/populate-stick-root.sh run twice on a test tree: the backup of the root's own fstab and the SSH key stay as the first
run left them (no root, no device: --no-chown on a temporary tree)."""

import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "..", "tools", "x1bq-stick", "populate-stick-root.sh")


class Populate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.root, self.out = os.path.join(self.tmp, "root"), os.path.join(self.tmp, "out")
        os.makedirs(os.path.join(self.root, "etc"))
        os.makedirs(os.path.join(self.root, "usr"))
        os.makedirs(os.path.join(self.out, "lib", "firmware"))
        with open(os.path.join(self.out, "lib", "firmware", "hy310-edid.bin"), "wb") as f:
            f.write(b"\0" * 4)
        with open(os.path.join(self.root, "etc", "fstab"), "w") as f:
            f.write("PARTLABEL=hy310-rootfs / ext4 defaults 0 1\n")
        self.key = os.path.join(self.tmp, "key.pub")
        with open(self.key, "w") as f:
            f.write("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAItest comment\n")

    def run_script(self):
        p = subprocess.run(["bash", SCRIPT, self.root, self.out, "--no-chown", "--ssh-key", self.key], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)

    def read(self, rel):
        with open(os.path.join(self.root, rel)) as f:
            return f.read()

    def test_a_second_run_keeps_the_first_backup_and_the_key_once(self):
        self.run_script()
        self.assertIn("PARTLABEL=hy310-rootfs", self.read("etc/fstab.before-stick"))
        self.assertIn("LABEL=h713root", self.read("etc/fstab"))
        self.assertEqual(self.read("root/.ssh/authorized_keys").count("AAAAC3NzaC1lZDI1NTE5AAAAItest"), 1)
        self.run_script()
        self.assertIn("PARTLABEL=hy310-rootfs", self.read("etc/fstab.before-stick"))      # not the stick's own fstab
        self.assertEqual(self.read("root/.ssh/authorized_keys").count("AAAAC3NzaC1lZDI1NTE5AAAAItest"), 1)

    def test_another_key_is_added(self):
        self.run_script()
        with open(self.key, "w") as f:
            f.write("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIother other\n")
        self.run_script()
        keys = self.read("root/.ssh/authorized_keys")
        self.assertIn("AAAAItest", keys)
        self.assertIn("AAAAIother", keys)


if __name__ == "__main__":
    unittest.main()
