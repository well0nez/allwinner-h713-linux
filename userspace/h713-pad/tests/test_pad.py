#!/usr/bin/env python3
"""Tests of h713-pad: the translation of pad events into keys, the detection of a pad, and the daemon over files and a FIFO."""

import errno
import importlib.machinery
import importlib.util
import os
import shutil
import struct
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "h713-pad")


def load(env):
    for k, v in env.items():
        os.environ[k] = v
    loader = importlib.machinery.SourceFileLoader("h713_pad_under_test", TOOL)
    spec = importlib.util.spec_from_loader(loader.name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def key_bitmap(codes):
    """What /sys/class/input/eventN/device/capabilities/key prints for a set of key codes: 64-bit words, the highest first."""
    top = max(codes) // 64
    words = [0] * (top + 1)
    for c in codes:
        words[c // 64] |= 1 << (c % 64)
    return " ".join("%x" % w for w in reversed(words))


PAD_KEYS = [304, 305, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 544, 545, 546, 547]


class Translation(unittest.TestCase):
    def setUp(self):
        self.m = load({})
        self.k = self.m.KEYS

    def pad(self, keymap=None, absinfo=None):
        return self.m.Pad(keymap or dict(self.m.DEFAULTS), absinfo)

    def test_a_is_enter_b_is_back_home_is_home(self):
        p = self.pad()
        self.assertEqual(p.event(1, 305, 1), [(self.k["KEY_ENTER"], 1)])
        self.assertEqual(p.event(1, 305, 0), [(self.k["KEY_ENTER"], 0)])
        self.assertEqual(p.event(1, 304, 1), [(self.k["KEY_BACK"], 1)])
        self.assertEqual(p.event(1, 316, 1), [(self.k["KEY_HOMEPAGE"], 1)])
        self.assertEqual(p.event(1, 314, 1), [])                              # Minus: nothing unless the launcher is on another key
        self.assertEqual(p.event(1, 315, 1), [(self.k["KEY_MENU"], 1)])

    def test_minus_is_the_launcher_key_where_home_is_not(self):
        with tempfile.TemporaryDirectory() as d:
            self.minus_in(d)

    def minus_in(self, d):
        path = os.path.join(d, "keys.conf")
        for text, want in (("launcher_keys = KEY_RECORD\n", "KEY_RECORD"), ("launcher_keys = KEY_HOMEPAGE\n", None),
                           ("launcher_keys = KEY_HOMEPAGE KEY_MENU   # both\n", "KEY_MENU"), ("launcher_keys = KEY_NOPE\n", None),
                           ("# launcher_keys = KEY_RECORD\nvolume_step = 5\n", None), ("", None)):
            with open(path, "w") as f:
                f.write(text)
            self.assertEqual(self.m.launcher_key(path), want, text)
        self.assertIsNone(self.m.launcher_key(os.path.join(d, "none")))
        with open(os.path.join(d, "pad.conf"), "w") as f:
            f.write("#minus = none\n")
        keymap = self.m.load_conf(os.path.join(d, "pad.conf"), "KEY_RECORD")
        self.assertEqual(self.pad(keymap).event(1, 314, 1), [(self.k["KEY_RECORD"], 1)])
        with open(os.path.join(d, "pad.conf"), "w") as f:
            f.write("minus = KEY_ESC\n")                                         # the pad's own file wins
        keymap = self.m.load_conf(os.path.join(d, "pad.conf"), "KEY_RECORD")
        self.assertEqual(self.pad(keymap).event(1, 314, 1), [(self.k["KEY_ESC"], 1)])

    def test_a_button_without_a_key_does_nothing(self):
        p = self.pad()
        for code in (307, 308, 310, 311, 312, 313, 309, 317, 318):          # x y l r zl zr capture lstick rstick
            self.assertEqual(p.event(1, code, 1), [], code)

    def test_the_dpad_buttons_are_the_arrows(self):
        p = self.pad()
        for code, key in ((544, "KEY_UP"), (545, "KEY_DOWN"), (546, "KEY_LEFT"), (547, "KEY_RIGHT")):
            self.assertEqual(p.event(1, code, 1), [(self.k[key], 1)])
            self.assertEqual(p.event(1, code, 0), [(self.k[key], 0)])

    def test_the_hat_is_the_arrows_too(self):
        p = self.pad()
        self.assertEqual(p.event(3, 17, -1), [(self.k["KEY_UP"], 1)])
        self.assertEqual(p.event(3, 17, 1), [(self.k["KEY_UP"], 0), (self.k["KEY_DOWN"], 1)])     # straight across
        self.assertEqual(p.event(3, 17, 0), [(self.k["KEY_DOWN"], 0)])
        self.assertEqual(p.event(3, 16, 1), [(self.k["KEY_RIGHT"], 1)])
        self.assertEqual(p.event(3, 16, 0), [(self.k["KEY_RIGHT"], 0)])

    def test_the_left_stick_presses_above_half_and_lets_go_below_a_third(self):
        p = self.pad(absinfo={0: (-32767, 32767), 1: (-32767, 32767)})
        self.assertEqual(p.event(3, 0, 10000), [])                                   # a little: nothing
        self.assertEqual(p.event(3, 0, 20000), [(self.k["KEY_RIGHT"], 1)])           # past half
        self.assertEqual(p.event(3, 0, 12000), [])                                   # 0.37: still held (hysteresis)
        self.assertEqual(p.event(3, 0, 5000), [(self.k["KEY_RIGHT"], 0)])            # below 0.3
        self.assertEqual(p.event(3, 1, -30000), [(self.k["KEY_UP"], 1)])             # up is negative
        self.assertEqual(p.event(3, 1, 0), [(self.k["KEY_UP"], 0)])
        self.assertEqual(p.event(3, 1, 30000), [(self.k["KEY_DOWN"], 1)])

    def test_a_direction_is_held_while_any_source_holds_it(self):
        p = self.pad(absinfo={0: (-32767, 32767)})
        self.assertEqual(p.event(1, 547, 1), [(self.k["KEY_RIGHT"], 1)])             # the d-pad
        self.assertEqual(p.event(3, 0, 30000), [])                                   # and the stick: already down, no second press
        self.assertEqual(p.event(1, 547, 0), [])                                     # the stick still holds it
        self.assertEqual(p.event(3, 0, 0), [(self.k["KEY_RIGHT"], 0)])

    def test_a_pad_that_goes_away_lets_go_of_everything(self):
        p = self.pad()
        p.event(1, 305, 1)
        p.event(1, 544, 1)
        self.assertEqual(sorted(p.release_all()), sorted([(self.k["KEY_ENTER"], 0), (self.k["KEY_UP"], 0)]))
        self.assertEqual(p.release_all(), [])

    def test_a_value_other_than_press_and_release_is_ignored(self):
        self.assertEqual(self.pad().event(1, 305, 2), [])

    def test_a_different_range_is_scaled(self):
        p = self.pad(absinfo={0: (0, 255)})                                          # an 8-bit stick, centre 127.5
        self.assertEqual(p.event(3, 0, 200), [(self.k["KEY_RIGHT"], 1)])
        self.assertEqual(p.event(3, 0, 128), [(self.k["KEY_RIGHT"], 0)])


class Config(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.m = load({})

    def conf(self, text):
        path = os.path.join(self.dir, "pad.conf")
        with open(path, "w") as f:
            f.write(text)
        return self.m.load_conf(path)

    def test_no_file_is_the_defaults(self):
        self.assertEqual(self.m.load_conf(os.path.join(self.dir, "none")), self.m.DEFAULTS)

    def test_a_line_changes_a_button(self):
        got = self.conf("# my pad\nb = KEY_ENTER\na = KEY_BACK   # swapped\nx = KEY_PLAYPAUSE\n")
        self.assertEqual((got["a"], got["b"], got["x"]), ("KEY_BACK", "KEY_ENTER", "KEY_PLAYPAUSE"))
        self.assertEqual(got["home"], "KEY_HOMEPAGE")

    def test_none_takes_a_key_away(self):
        self.assertNotIn("plus", self.conf("plus = none\n"))

    def test_nonsense_is_ignored(self):
        got = self.conf("a = KEY_NOPE\nfoo = KEY_UP\nthis is no line\n")
        self.assertEqual(got, self.m.DEFAULTS)


class Repeating(unittest.TestCase):
    def setUp(self):
        self.m = load({})
        self.up, self.enter = self.m.KEYS["KEY_UP"], self.m.KEYS["KEY_ENTER"]

    def test_a_held_arrow_repeats_after_the_delay_at_the_rate(self):
        r = self.m.Repeater(500, 15)
        r.keys([(self.up, 1)], 10.0)
        self.assertEqual(r.due(10.4), [])                                            # before the delay: nothing
        self.assertEqual(r.due(10.5), [(self.up, 0), (self.up, 1)])                  # a release and a press
        self.assertEqual(r.due(10.55), [])                                           # not before one period (66 ms) has passed
        self.assertEqual(r.due(10.57), [(self.up, 0), (self.up, 1)])
        r.keys([(self.up, 0)], 10.6)
        self.assertEqual(r.due(11.0), [])                                            # let go: it stops
        self.assertIsNone(r.wait(11.0))

    def test_a_button_that_is_not_an_arrow_does_not_repeat(self):
        r = self.m.Repeater(500, 15)
        r.keys([(self.enter, 1)], 10.0)
        self.assertEqual(r.due(20.0), [])

    def test_a_rate_of_zero_is_no_repeat(self):
        r = self.m.Repeater(500, 0)
        r.keys([(self.up, 1)], 10.0)
        self.assertEqual(r.due(20.0), [])

    def test_a_stall_is_not_made_up_for_in_a_burst(self):
        r = self.m.Repeater(500, 15)
        r.keys([(self.up, 1)], 10.0)
        self.assertEqual(len(r.due(15.0)), 2)                                        # one repeat, though five seconds went by

    def test_wait_says_when_the_next_repeat_is_due(self):
        r = self.m.Repeater(500, 15)
        self.assertIsNone(r.wait(1.0))
        r.keys([(self.up, 1)], 10.0)
        self.assertAlmostEqual(r.wait(10.2), 0.3)

    def test_keys_conf_sets_the_repeat(self):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        path = os.path.join(d, "keys.conf")
        with open(path, "w") as f:
            f.write("volume_step = 5\nrepeat_delay = 800   # slow\nrepeat_rate = 10\nlauncher_keys = KEY_HOMEPAGE\n")
        self.assertEqual(self.m.load_repeat(path), {"repeat_delay": 800, "repeat_rate": 10})
        with open(path, "w") as f:
            f.write("repeat_rate = fast\nrepeat_delay = 50\nrepeat_rate = 101\n")
        self.assertEqual(self.m.load_repeat(path), self.m.REPEAT_DEFAULTS)           # nonsense and out of range: cage's own numbers
        self.assertEqual(self.m.load_repeat(os.path.join(d, "none")), self.m.REPEAT_DEFAULTS)
        with open(path, "w") as f:
            f.write("repeat_rate = 0\n")
        self.assertEqual(self.m.load_repeat(path)["repeat_rate"], 0)                 # no repeat at all


class Detection(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.m = load({"H713_PAD_SYS": self.dir})

    def node(self, event, name, keys):
        d = os.path.join(self.dir, "class/input", event, "device")
        os.makedirs(os.path.join(d, "capabilities"))
        with open(os.path.join(d, "name"), "w") as f:
            f.write(name + "\n")
        with open(os.path.join(d, "capabilities/key"), "w") as f:
            f.write(key_bitmap(keys) + "\n")

    def test_has_key(self):
        bm = key_bitmap([304, 316, 547])
        self.assertTrue(all(self.m.has_key(bm, c) for c in (304, 316, 547)))
        self.assertFalse(any(self.m.has_key(bm, c) for c in (305, 30, 1000)))

    def test_a_gamepad_is_found_and_the_others_are_not(self):
        self.node("event0", "sunxi-ir", [103, 108, 28])
        self.node("event1", "gpio-keys", [116])
        self.node("event2", "Pro Controller", PAD_KEYS)
        self.node("event3", "Pro Controller (IMU)", PAD_KEYS)           # the motion sensor of the same pad: never
        self.node("event4", "h713-pad", PAD_KEYS)                       # our own keyboard: never
        self.node("event5", "AT Keyboard", list(range(1, 100)))         # a keyboard has no BTN_SOUTH
        self.assertEqual(self.m.find_pads(), {"event2": "Pro Controller"})


class Daemon(unittest.TestCase):
    """serve() over a stand-in for /dev/uinput (a file), a FIFO for the pad and a sysfs tree."""

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir, True)
        os.makedirs(os.path.join(self.dir, "dev"))
        self.uin = os.path.join(self.dir, "uinput")
        open(self.uin, "w").close()
        self.m = load({"H713_PAD_SYS": self.dir, "H713_PAD_DEV": os.path.join(self.dir, "dev"), "H713_PAD_UINPUT": self.uin})
        self.calls = []

        def fake_ioctl(fd, req, arg=0):
            self.calls.append((req, arg))
            if req & 0xFFFFFF00 == self.m.EVIOCGABS & 0xFFFFFF00 and req >= self.m.EVIOCGABS:
                return struct.pack("<6i", 0, -32767, 32767, 0, 0, 0)
            return 0
        self.m.ioctl = fake_ioctl
        d = os.path.join(self.dir, "class/input/event2/device")
        os.makedirs(os.path.join(d, "capabilities"))
        with open(os.path.join(d, "name"), "w") as f:
            f.write("Pro Controller\n")
        with open(os.path.join(d, "capabilities/key"), "w") as f:
            f.write(key_bitmap(PAD_KEYS) + "\n")
        self.fifo = os.path.join(self.dir, "dev/event2")
        os.mkfifo(self.fifo)
        self.writer = None

    def events(self):
        with open(self.uin, "rb") as f:
            data = f.read()
        return [(t, c, v) for _s, _u, t, c, v in self.m.EVENT.iter_unpack(data)]

    def feed(self, *evs):
        # a writer must exist before serve() reads (an empty FIFO with no writer reads as end of file)
        if self.writer is None:
            self.writer = os.open(self.fifo, os.O_RDWR | os.O_NONBLOCK)
        os.write(self.writer, b"".join(self.m.EVENT.pack(0, 0, t, c, v) for t, c, v in evs))

    def test_the_keyboard_is_made_with_the_mapped_keys(self):
        self.feed()
        self.m.serve(dict(self.m.DEFAULTS), rounds=1)
        reqs = [r for r, _ in self.calls]
        self.assertIn(self.m.UI_DEV_CREATE, reqs)
        keybits = sorted(a for r, a in self.calls if r == self.m.UI_SET_KEYBIT)
        self.assertEqual(keybits, sorted({self.m.KEYS[k] for k in self.m.DEFAULTS.values()}))
        self.assertNotIn((self.m.UI_SET_EVBIT, 20), self.calls)                          # no EV_REP: the daemon repeats a held arrow itself
        setup = [a for r, a in self.calls if r == self.m.UI_DEV_SETUP][0]
        self.assertEqual(len(setup), 92)
        self.assertEqual(setup[8:8 + 8].rstrip(b"\0"), b"h713-pad")
        self.assertIn((self.m.EVIOCGRAB, 1), self.calls)                                  # the pad is taken exclusively
        self.assertEqual(reqs[-1], self.m.UI_DEV_DESTROY)

    def test_a_pad_that_cannot_be_taken_is_said_once_not_at_every_scan(self):
        self.m.SCAN_S = 0
        ok = self.m.ioctl

        def refuse(fd, req, arg=0):
            if req == self.m.EVIOCGRAB:
                raise OSError(errno.EBUSY, "Device or resource busy")
            return ok(fd, req, arg)
        self.m.ioctl = refuse
        said = []
        self.m.warn = said.append
        self.feed()
        self.m.serve(dict(self.m.DEFAULTS), rounds=4)
        self.assertEqual(len([w for w in said if "cannot be taken exclusively" in w]), 1)

    def test_a_press_on_the_pad_is_a_key_and_a_sync_on_the_keyboard(self):
        self.feed((1, 305, 1), (1, 305, 0), (3, 17, -1), (3, 17, 0))
        self.m.serve(dict(self.m.DEFAULTS), rounds=1)
        enter, up = self.m.KEYS["KEY_ENTER"], self.m.KEYS["KEY_UP"]
        syn = (0, 0, 0)
        self.assertEqual([e for e in self.events() if e != syn], [(1, enter, 1), (1, enter, 0), (1, up, 1), (1, up, 0)])
        self.assertEqual(self.events().count(syn), 4)                                      # one report per pad event

    def test_a_held_direction_is_repeated_by_the_daemon(self):
        self.feed((1, 547, 1))                                                             # the d-pad's right, never released
        self.m.serve(dict(self.m.DEFAULTS), {"repeat_delay": 0, "repeat_rate": 1000}, rounds=3)
        right = self.m.KEYS["KEY_RIGHT"]
        got = [e for e in self.events() if e != (0, 0, 0)]
        self.assertEqual(got[0], (1, right, 1))                                            # the press itself
        self.assertGreaterEqual(got.count((1, right, 1)), 3)                               # and repeated presses, each after a release
        self.assertEqual(got.count((1, right, 0)), got.count((1, right, 1)))               # (the daemon's exit lets go of the last one)

    def test_a_held_arrow_stops_repeating_when_the_scan_finds_its_pad_gone(self):
        # the periodic look at the pads sees the node vanish before a read says so: the repeater must forget the held key too
        self.m.SCAN_S = 0
        self.feed((1, 547, 1))
        real, passes = self.m.select.select, []

        def select_then_vanish(*args):
            passes.append(1)
            if len(passes) == 2:                                    # before the second pass the pad's node is gone from sysfs
                shutil.rmtree(os.path.join(self.dir, "class"))
            return real(*args)
        self.m.select.select = select_then_vanish
        self.addCleanup(setattr, self.m.select, "select", real)
        self.m.serve(dict(self.m.DEFAULTS), {"repeat_delay": 0, "repeat_rate": 1000}, rounds=4)
        right = self.m.KEYS["KEY_RIGHT"]
        got = [e for e in self.events() if e != (0, 0, 0)]
        self.assertEqual(got[-1], (1, right, 0))                                           # the last thing is a release: no repeat after it
        self.assertEqual(got.count((1, right, 1)), got.count((1, right, 0)))

    def test_a_pad_that_vanishes_releases_its_keys(self):
        self.feed((1, 305, 1))
        real, passes = self.m.select.select, []

        def select_then_unplug(*args):
            passes.append(1)
            if len(passes) == 2 and self.writer is not None:        # before the second pass: the last writer goes, the pad reads as end of file
                os.close(self.writer)
                self.writer = None
            return real(*args)
        self.m.select.select = select_then_unplug
        self.addCleanup(setattr, self.m.select, "select", real)
        self.m.serve(dict(self.m.DEFAULTS), rounds=2)
        enter = self.m.KEYS["KEY_ENTER"]
        got = [e for e in self.events() if e != (0, 0, 0)]
        self.assertEqual(got, [(1, enter, 1), (1, enter, 0)])      # pressed, then let go once (not again when the daemon ends)


if __name__ == "__main__":
    unittest.main()
