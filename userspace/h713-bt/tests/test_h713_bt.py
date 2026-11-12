#!/usr/bin/env python3
"""Tests of h713-bt against a fake bluetoothctl that keeps its state in a directory (stdlib only)."""

import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "h713-bt")

FAKE = r'''#!/usr/bin/env python3
import os, sys
d = os.environ["FAKE_DIR"]
args = sys.argv[1:]
open(os.path.join(d, "calls"), "a").write(" ".join(args) + "\n")
def rd(n):
    try: return open(os.path.join(d, n)).read().split("\n")
    except OSError: return []
def wr(n, lines): open(os.path.join(d, n), "w").write("\n".join(lines))
while args and args[0] in ("--agent", "--timeout"):
    args = args[2:]
if os.path.exists(os.path.join(d, "nocontroller")):
    print("No default controller available"); sys.exit(1)
if not args:                       # an interactive session on stdin, as pair uses: one command per line
    flag = lambda n: os.path.exists(os.path.join(d, n))
    for raw in sys.stdin:
        line = raw.strip()
        if not line: continue
        open(os.path.join(d, "calls"), "a").write(line + "\n")
        w = line.split()
        c = w[0]
        if c == "quit": break
        if c == "agent": print("Agent registered")
        elif c == "default-agent": print("Default agent request successful")
        elif c == "pair":
            print("Attempting to pair with " + w[1])
            if flag("stranger"):                      # another device asks while this one is being paired: nobody answers for it
                print("[NEW] Device AA:BB:CC:DD:EE:FF Stranger")
                sys.stdout.write("[agent] Confirm passkey 654321 (yes/no): "); sys.stdout.flush()
                import select
                if select.select([sys.stdin], [], [], 1.5)[0]:
                    sys.stdin.readline(); open(os.path.join(d, "answered"), "w").close()
            if flag("needpin"):                       # the real prompt has no newline
                sys.stdout.write("[agent] Enter PIN code: "); sys.stdout.flush()
                if sys.stdin.readline().strip() != "0000":
                    print("Failed to pair: org.bluez.Error.AuthenticationFailed"); sys.stdout.flush(); continue
            if flag("needconfirm"):
                sys.stdout.write("[agent] Confirm passkey 123456 (yes/no): "); sys.stdout.flush()
                if sys.stdin.readline().strip() != "yes":
                    print("Failed to pair: org.bluez.Error.AuthenticationFailed"); sys.stdout.flush(); continue
            if flag("pairfail"): print("Failed to pair: org.bluez.Error.AuthenticationFailed")
            elif flag("alreadyexists"): print("Failed to pair: org.bluez.Error.AlreadyExists")
            else:
                for l in rd("seen"):
                    if l.startswith(w[1]): wr("paired", rd("paired") + [l]); break
                print("[CHG] Device %s Bonded: yes" % w[1]); print("Pairing successful")
        elif c == "trust": print("Changing %s trust succeeded" % w[1])
        elif c == "connect":
            if flag("authorize"):                     # a question while connecting (a service wants authorizing): nobody answers it for us
                sys.stdout.write("[agent] Authorize service 0000110d-0000-1000-8000-00805f9b34fb (yes/no): "); sys.stdout.flush()
                import select
                if select.select([sys.stdin], [], [], 1.5)[0]:
                    sys.stdin.readline(); open(os.path.join(d, "answered"), "w").close()
            if flag("noprofile"): print("Failed to connect: org.bluez.Error.Failed br-connection-profile-unavailable")
            else: wr("connected", rd("connected") + [w[1]]); print("Attempting to connect to " + w[1]); print("Connection successful")
        sys.stdout.flush()
    sys.exit(0)
cmd = args[0]
if cmd == "show":
    print("Controller 00:11:22:33:44:55 (public)\n\tName: bt-x1bq\n\tAlias: x1bq\n\tPowered: %s" % ("yes" if os.path.exists(os.path.join(d, "powered")) else "no"))
elif cmd == "power":
    p = os.path.join(d, "powered")
    if args[1] == "on": open(p, "w").close()
    elif os.path.exists(p): os.remove(p)
    print("Changing power %s succeeded" % args[1])
elif cmd == "devices":
    paired = [l for l in rd("paired") if l]
    seen = [l for l in rd("seen") if l]
    if args[1:] == ["Connected"]:
        if os.path.exists(os.path.join(d, "noconnectedlist")): print("Invalid argument"); sys.exit(1)
        conn = [l.strip() for l in rd("connected") if l.strip()]
        paired = [l for l in paired if l.split()[0] in conn]
    for l in (paired if args[1:] in (["Paired"], ["Connected"]) else seen + paired):
        print("Device " + l)
elif cmd == "scan":
    pass
elif cmd == "info":
    print("Device %s\n\tConnected: %s" % (args[1], "yes" if args[1] in [l.strip() for l in rd("connected")] else "no"))
elif cmd == "pair":
    if os.path.exists(os.path.join(d, "pairfail")): print("Failed to pair: org.bluez.Error.AuthenticationFailed"); sys.exit(1)
    if os.path.exists(os.path.join(d, "alreadyexists")): print("Failed to pair: org.bluez.Error.AlreadyExists"); sys.exit(1)
    for l in rd("seen"):
        if l.startswith(args[1]): wr("paired", rd("paired") + [l]); break
    print("Pairing successful")
elif cmd == "trust":
    print("Changing %s trust succeeded" % args[1])
elif cmd == "connect":
    if os.path.exists(os.path.join(d, "noprofile")): print("Failed to connect: org.bluez.Error.Failed br-connection-profile-unavailable"); sys.exit(1)
    wr("connected", rd("connected") + [args[1]]); print("Connection successful")
elif cmd == "disconnect":
    wr("connected", [l for l in rd("connected") if l != args[1]]); print("Successful disconnected")
elif cmd == "remove":
    wr("paired", [l for l in rd("paired") if not l.startswith(args[1])]); print("Device has been removed")
'''


class Bt(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.fake = os.path.join(self.dir, "bluetoothctl")
        with open(self.fake, "w") as f:
            f.write(FAKE)
        os.chmod(self.fake, os.stat(self.fake).st_mode | stat.S_IXUSR)
        self.env = dict(os.environ, H713_BLUETOOTHCTL=self.fake, FAKE_DIR=self.dir)
        self.addCleanup(shutil.rmtree, self.dir, True)

    def put(self, name, text):
        with open(os.path.join(self.dir, name), "w") as f:
            f.write(text)

    def run_bt(self, *args):
        p = subprocess.run([sys.executable, TOOL] + list(args), capture_output=True, text=True, env=self.env)
        return p.returncode, p.stdout, p.stderr

    def calls(self):
        try:
            with open(os.path.join(self.dir, "calls")) as f:
                return f.read().split("\n")[:-1]
        except OSError:
            return []

    def test_status_with_and_without_a_controller(self):
        self.assertEqual(self.run_bt("status")[:2], (0, "controller yes\npowered no\n"))
        self.put("powered", "")
        self.assertEqual(self.run_bt("status")[1], "controller yes\npowered yes\n")
        self.put("nocontroller", "")
        self.assertEqual(self.run_bt("status")[:2], (0, "controller no\npowered no\n"))

    def test_no_controller_is_exit_7(self):
        self.put("nocontroller", "")
        for cmd in (["found"], ["scan"], ["pair", "AA:BB:CC:DD:EE:01"], ["power", "on"]):
            self.assertEqual(self.run_bt(*cmd)[0], 7, cmd)

    def test_missing_bluetoothctl_is_exit_7(self):
        self.env["H713_BLUETOOTHCTL"] = os.path.join(self.dir, "nowhere")
        self.assertEqual(self.run_bt("found")[0], 7)

    def test_power(self):
        self.assertEqual(self.run_bt("power", "on")[0], 0)
        self.assertEqual(self.run_bt("status")[1], "controller yes\npowered yes\n")
        self.assertEqual(self.run_bt("power", "off")[0], 0)
        self.assertEqual(self.run_bt("status")[1], "controller yes\npowered no\n")
        self.assertEqual(self.run_bt("power", "maybe")[0], 2)

    def test_scan_powers_on_scans_and_lists_what_is_not_paired(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\nAA:BB:CC:DD:EE:02 Gamepad\nAA:BB:CC:DD:EE:FF AA-BB-CC-DD-EE-FF\n")
        self.put("paired", "AA:BB:CC:DD:EE:02 Gamepad\n")
        rc, out, _ = self.run_bt("scan", "5")
        self.assertEqual(rc, 0)
        self.assertEqual(out, "AA:BB:CC:DD:EE:01\t0\tSoundbar\n")         # the paired one and the nameless one are not found devices
        self.assertIn("--timeout 5 scan on", self.calls())
        self.assertIn("power on", self.calls())

    def test_scan_seconds_are_clamped_and_checked(self):
        self.run_bt("scan", "1")
        self.run_bt("scan", "900")
        self.assertIn("--timeout 3 scan on", self.calls())
        self.assertIn("--timeout 60 scan on", self.calls())
        self.assertEqual(self.run_bt("scan", "soon")[0], 2)

    def test_pair_pairs_trusts_and_connects(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.put("powered", "")
        self.assertEqual(self.run_bt("pair", "aa:bb:cc:dd:ee:01")[0], 0)
        calls = self.calls()
        # one session: the agent is set up, then pair, trust and connect follow in order
        order = [calls.index(x) for x in ("agent KeyboardDisplay", "default-agent", "pair AA:BB:CC:DD:EE:01",
                                          "trust AA:BB:CC:DD:EE:01", "connect AA:BB:CC:DD:EE:01")]
        self.assertEqual(order, sorted(order))
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:01\t1\tSoundbar\n")

    def test_a_device_bluez_already_knows_is_trusted_and_connected(self):
        self.put("powered", "")
        self.put("alreadyexists", "")
        self.put("paired", "AA:BB:CC:DD:EE:01 Speaker")
        rc, out, err = self.run_bt("pair", "AA:BB:CC:DD:EE:01")
        self.assertEqual(rc, 0, err)
        calls = self.calls()
        self.assertIn("trust AA:BB:CC:DD:EE:01", calls)
        self.assertIn("connect AA:BB:CC:DD:EE:01", calls)

    def test_found_devices_are_not_asked_whether_they_are_connected(self):
        self.put("powered", "")
        self.put("seen", "AA:BB:CC:DD:EE:02 Phone")
        self.run_bt("found")
        self.assertFalse([c for c in self.calls() if c.startswith("info")])

    def test_the_paired_are_asked_once_which_are_connected(self):
        self.put("powered", "")
        self.put("paired", "AA:BB:CC:DD:EE:01 Gamepad\nAA:BB:CC:DD:EE:02 Keyboard")
        self.put("connected", "AA:BB:CC:DD:EE:02")
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:01\t0\tGamepad\nAA:BB:CC:DD:EE:02\t1\tKeyboard\n")
        self.assertFalse([c for c in self.calls() if c.startswith("info")])
        self.assertEqual(self.calls().count("devices Connected"), 1)

    def test_a_bluetoothctl_without_devices_connected_is_asked_per_device(self):
        self.put("powered", "")
        self.put("noconnectedlist", "")
        self.put("paired", "AA:BB:CC:DD:EE:01 Gamepad\nAA:BB:CC:DD:EE:02 Keyboard")
        self.put("connected", "AA:BB:CC:DD:EE:02")
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:01\t0\tGamepad\nAA:BB:CC:DD:EE:02\t1\tKeyboard\n")

    def test_snapshot_is_status_and_both_lists_in_one_start(self):
        self.put("powered", "")
        self.put("seen", "AA:BB:CC:DD:EE:FF Phone")
        self.put("paired", "AA:BB:CC:DD:EE:02 Keyboard")
        self.put("connected", "AA:BB:CC:DD:EE:02")
        self.assertEqual(self.run_bt("snapshot")[:2], (0, "controller yes\npowered yes\nname x1bq\nfound\nAA:BB:CC:DD:EE:FF\t0\tPhone\n"
                                                         "paired\nAA:BB:CC:DD:EE:02\t1\tKeyboard\n"))

    def test_snapshot_without_power_or_controller_is_the_status_alone(self):
        self.assertEqual(self.run_bt("snapshot")[:2], (0, "controller yes\npowered no\nname x1bq\n"))
        self.put("nocontroller", "")
        self.assertEqual(self.run_bt("snapshot")[:2], (0, "controller no\npowered no\n"))

    def test_a_pin_request_is_answered_with_0000(self):
        self.put("seen", "AA:BB:CC:DD:EE:FF Gamepad\n")
        self.put("needpin", "")
        self.assertEqual(self.run_bt("pair", "AA:BB:CC:DD:EE:FF")[0], 0)
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:FF\t1\tGamepad\n")

    def test_a_passkey_confirmation_is_answered_yes(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.put("needconfirm", "")
        self.assertEqual(self.run_bt("pair", "AA:BB:CC:DD:EE:01")[0], 0)

    def test_a_question_after_the_pairing_is_not_answered_for_the_user(self):
        # PIN and yes/no questions are answered while the chosen device is being paired, not later for whatever asks (another device
        # starting to pair or a service wanting authorization while the session is open)
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.put("authorize", "")
        self.assertEqual(self.run_bt("pair", "AA:BB:CC:DD:EE:01")[0], 0)
        self.assertFalse(os.path.exists(os.path.join(self.dir, "answered")))

    def test_a_question_of_another_device_during_the_pairing_is_not_answered(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.put("stranger", "")
        self.assertEqual(self.run_bt("pair", "AA:BB:CC:DD:EE:01")[0], 0)
        self.assertFalse(os.path.exists(os.path.join(self.dir, "answered")))

    def test_pair_runs_in_one_bluetoothctl_session(self):
        # three short processes leave a legacy-PIN gamepad Paired but not Bonded: pair, trust and connect share one process
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.run_bt("pair", "AA:BB:CC:DD:EE:01")
        calls = self.calls()
        self.assertEqual([c for c in calls if c.startswith(("--agent", "pair", "trust", "connect"))].count("pair AA:BB:CC:DD:EE:01"), 1)
        self.assertFalse([c for c in calls if c.startswith("--agent")])     # no one-shot "--agent ... pair" any more

    def test_a_failed_pairing_is_exit_1_and_connects_nothing(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Soundbar\n")
        self.put("pairfail", "")
        self.assertEqual(self.run_bt("pair", "AA:BB:CC:DD:EE:01")[0], 1)
        self.assertFalse([c for c in self.calls() if c.startswith(("trust", "connect"))])

    def test_paired_but_no_profile_to_connect_is_exit_3(self):
        self.put("seen", "AA:BB:CC:DD:EE:01 Phone\n")
        self.put("noprofile", "")
        rc, out, err = self.run_bt("pair", "AA:BB:CC:DD:EE:01")
        self.assertEqual(rc, 3)
        self.assertIn("paired, but no profile could connect", err)
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:01\t0\tPhone\n")     # it is paired, and trusted, just not connected
        self.assertIn("trust AA:BB:CC:DD:EE:01", self.calls())

    def test_connect_disconnect_forget(self):
        self.put("paired", "AA:BB:CC:DD:EE:02 Gamepad\n")
        self.assertEqual(self.run_bt("connect", "AA:BB:CC:DD:EE:02")[0], 0)
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:02\t1\tGamepad\n")
        self.assertEqual(self.run_bt("disconnect", "AA:BB:CC:DD:EE:02")[0], 0)
        self.assertEqual(self.run_bt("paired")[1], "AA:BB:CC:DD:EE:02\t0\tGamepad\n")
        self.assertEqual(self.run_bt("forget", "AA:BB:CC:DD:EE:02")[0], 0)
        self.assertEqual(self.run_bt("paired")[1], "")

    def test_an_address_is_checked(self):
        for cmd in ("pair", "connect", "disconnect", "forget"):
            self.assertEqual(self.run_bt(cmd, "not-a-mac")[0], 2, cmd)
            self.assertEqual(self.run_bt(cmd)[0], 2, cmd)

    def test_unknown_command(self):
        self.assertEqual(self.run_bt("dance")[0], 2)


if __name__ == "__main__":
    unittest.main()
