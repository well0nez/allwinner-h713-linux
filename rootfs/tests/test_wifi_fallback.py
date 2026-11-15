#!/usr/bin/env python3
"""h713-wifi's fallback: in station mode, no address within sta_wait seconds -> an access point of its own.

The real script runs against stand-ins for ip, hostapd, dnsmasq, wpa_supplicant and dhclient (they record how they were called), with the
run directory and wifi.env in a temporary directory. The radio itself is not involved: the script's module and firmware part is not run
(`fallback-wait` is what `up` starts in the background). stdlib only, ~7 s."""
import os
import shutil
import signal
import subprocess
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "overlay", "usr", "local", "sbin", "h713-wifi")
SH = shutil.which("dash") or "sh"

STA = ["mode=sta", "ssid=Home", "password=homepass1", "country=DE", "sta_wait=2", "fallback_ssid=rescue", "fallback_password=rescue123",
       "fallback_retry=0"]       # the watcher ends once the access point is up; the retry has tests of its own


class Fallback(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = self.t = self.tmp.name
        os.makedirs(os.path.join(t, "bin"))
        os.makedirs(os.path.join(t, "run"))
        self.log = os.path.join(t, "calls.log")
        # ip: "-4 -o addr show dev wlan0" answers with an address when the file `addr` is there; everything else is only noted
        self.stub("ip", 'case "$*" in *"-o addr show"*) [ -e "%s/addr" ] && echo "3: wlan0    inet 192.168.0.9/24 brd 192.168.0.255 scope global wlan0"; exit 0 ;; esac\n'
                        'echo "ip $*" >> "%s"' % (t, self.log))
        # hostapd -B -P PID CONF: note the call, keep the config, leave a pid file that points at a sleeping process
        self.stub("hostapd", 'echo "hostapd $*" >> "%s"; for last; do :; done; cp "$last" "%s/hostapd.conf"' % (self.log, t))
        for name in ("dnsmasq", "wpa_supplicant", "dhclient"):
            self.stub(name, 'echo "%s $*" >> "%s"' % (name, self.log))
        self.env = dict(os.environ, PATH=os.path.join(t, "bin") + ":" + os.environ["PATH"], H713_WIFI_RUN=os.path.join(t, "run"),
                        H713_WIFI_ENV=os.path.join(t, "wifi.env"))

    def tearDown(self):
        self.tmp.cleanup()

    def stub(self, name, body):
        p = os.path.join(self.t, "bin", name)
        with open(p, "w") as f:
            f.write("#!/bin/sh\n" + body + "\n")
        os.chmod(p, 0o755)

    def conf(self, lines):
        with open(self.env["H713_WIFI_ENV"], "w") as f:
            f.write("\n".join(lines) + "\n")

    def run_script(self, *args, timeout=20):
        return subprocess.run([SH, SCRIPT, *args], env=self.env, capture_output=True, text=True, timeout=timeout)

    def calls(self):
        try:
            with open(self.log) as f:
                return f.read().splitlines()
        except OSError:
            return []

    def test_no_address_starts_the_fallback_access_point(self):
        self.conf(STA)
        t0 = time.time()
        r = self.run_script("fallback-wait")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreaterEqual(time.time() - t0, 2)                       # it waited sta_wait seconds
        self.assertIn("starting the access point 'rescue'", r.stdout)
        with open(os.path.join(self.t, "hostapd.conf")) as f:
            conf = f.read()
        self.assertIn("ssid=rescue\n", conf)
        self.assertIn("wpa_passphrase=rescue123\n", conf)
        self.assertNotIn("homepass1", conf)                                  # the network's password is not the access point's
        self.assertIn("channel=6\n", conf)                                   # the shipped defaults where the file has no band, channel, addresses
        self.assertTrue(any(c.startswith("dnsmasq ") and "192.168.4.10,192.168.4.100" in c for c in self.calls()), self.calls())
        self.assertTrue(any("addr add 192.168.4.1/24" in c for c in self.calls()), self.calls())
        self.assertTrue(os.path.exists(os.path.join(self.t, "run", "fallback-active")))

    def test_an_address_in_time_leaves_everything_alone(self):
        self.conf(STA)
        open(os.path.join(self.t, "addr"), "w").close()
        r = self.run_script("fallback-wait")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([c for c in self.calls() if c.startswith(("hostapd", "dnsmasq"))], [])
        self.assertFalse(os.path.exists(os.path.join(self.t, "run", "fallback-active")))

    def test_an_address_that_comes_during_the_wait_is_enough(self):
        self.conf(STA[:4] + ["sta_wait=6", "fallback_password=rescue123"])
        p = subprocess.Popen([SH, SCRIPT, "fallback-wait"], env=self.env, stdout=subprocess.PIPE, text=True)
        time.sleep(1.5)
        open(os.path.join(self.t, "addr"), "w").close()
        p.communicate(timeout=10)
        self.assertEqual([c for c in self.calls() if c.startswith("hostapd")], [])

    def test_the_fallback_waits_only_where_a_password_asks_for_it(self):
        for lines in (STA[:4] + ["sta_wait=1"],                               # no fallback_password: nothing to start
                      STA[:4] + ["sta_wait=0", "fallback_password=rescue123"]):  # sta_wait=0: switched off
            self.conf(lines)
            r = self.run_script("fallback-wait", timeout=10)
            self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([c for c in self.calls() if c.startswith("hostapd")], [])

    def test_down_ends_a_watcher_that_is_still_waiting(self):
        self.conf(STA)
        w = subprocess.Popen(["sleep", "60"])
        try:
            with open(os.path.join(self.t, "run", "fallback.pid"), "w") as f:
                f.write(str(w.pid))
            self.assertEqual(self.run_script("down").returncode, 0)
            self.assertEqual(w.wait(timeout=5), -signal.SIGTERM)
            self.assertFalse(os.path.exists(os.path.join(self.t, "run", "fallback.pid")))
        finally:
            w.kill()
            w.wait()

    def test_a_wrong_fallback_is_an_error_not_a_silent_open_network(self):
        self.conf(STA[:4] + ["fallback_password=short"])
        r = self.run_script("fallback-wait", timeout=10)
        self.assertEqual(r.returncode, 1)
        self.assertIn("fallback_password must be 8..63", r.stderr)
        self.assertEqual([c for c in self.calls() if c.startswith("hostapd")], [])

    def test_in_the_background_the_lines_and_a_failure_go_to_the_journal(self):
        self.conf(STA)
        self.stub("hostapd", "exit 1")                                        # the access point does not start
        self.stub("logger", 'echo "logger $*" >> "%s"' % self.log)
        r = subprocess.run([SH, SCRIPT, "fallback-wait"], env=dict(self.env, H713_WIFI_LOG="journal"),
                           capture_output=True, text=True, timeout=20)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (1, "", ""))      # nothing is left for the discarded stdout and stderr
        calls = self.calls()
        self.assertTrue(any("logger" in c and "starting the access point 'rescue'" in c for c in calls), calls)
        self.assertTrue(any("logger" in c and "ERROR: hostapd does not start" in c for c in calls), calls)
        self.assertFalse(os.path.exists(os.path.join(self.t, "run", "fallback-active")))
        # the station is joined again: no access point, no radio left down
        self.assertTrue(any(c.startswith("wpa_supplicant ") for c in calls), calls)
        self.assertTrue(any(c.startswith("dhclient ") and " -r " not in c for c in calls), calls)
        self.assertTrue(any("joining 'Home' again" in c for c in calls), calls)

    def retrying(self, client):
        """`fallback-wait` with fallback_retry=2 and the access point up; client: somebody is connected to it. Returns the process."""
        self.conf(STA[:-1] + ["fallback_retry=2"])
        self.stub("logger", 'echo "logger $*" >> "%s"' % self.log)             # the watcher the retry starts logs to the journal
        self.stub("iw", '[ -e "%s/client" ] && echo "Station aa:bb:cc:dd:ee:ff (on wlan0)"; exit 0' % self.t)
        if client:
            open(os.path.join(self.t, "client"), "w").close()
        p = subprocess.Popen([SH, SCRIPT, "fallback-wait"], env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(lambda: (self.run_script("down"), p.kill(), p.wait()))
        return p

    def wait_for_call(self, start, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if any(c.startswith(start) for c in self.calls()):
                return True
            time.sleep(0.2)
        return False

    def test_the_fallback_tries_the_network_again_when_nobody_is_on_it(self):
        self.retrying(client=False)
        self.assertTrue(self.wait_for_call("hostapd", 8), self.calls())          # no address: the access point (2 s)
        self.assertFalse(any(c.startswith("wpa_supplicant") for c in self.calls()))
        self.assertTrue(self.wait_for_call("wpa_supplicant", 8), self.calls())    # and after fallback_retry s the station again
        self.assertTrue(any(c.startswith("dhclient ") and " -r " not in c for c in self.calls()), self.calls())

    def test_somebody_on_the_fallback_access_point_is_not_cut_off(self):
        self.retrying(client=True)
        self.assertTrue(self.wait_for_call("hostapd", 8), self.calls())
        time.sleep(5)                                                           # more than two retry periods
        self.assertFalse(any(c.startswith("wpa_supplicant") for c in self.calls()), self.calls())
        self.assertTrue(os.path.exists(os.path.join(self.t, "run", "fallback-active")))

    def test_down_ends_the_retry_wait(self):
        p = self.retrying(client=True)
        self.assertTrue(self.wait_for_call("hostapd", 8), self.calls())
        pidfile = os.path.join(self.t, "run", "fallback.pid")                   # registered once the access point is up
        end = time.time() + 8
        while time.time() < end and not os.path.exists(pidfile):
            time.sleep(0.1)
        self.assertEqual(self.run_script("down").returncode, 0)
        p.wait(timeout=5)                                                       # `down` finds the pid the retry wait registered

    def test_fallback_retry_must_be_a_number_of_seconds(self):
        self.conf(STA[:-1] + ["fallback_retry=soon"])
        r = self.run_script("fallback-wait", timeout=10)
        self.assertEqual(r.returncode, 1)
        self.assertIn("fallback_retry must be a number of seconds", r.stderr)

    def test_the_pid_file_does_not_outlive_the_watcher(self):
        self.conf(STA[:4] + ["sta_wait=6", "fallback_password=rescue123"])
        pidfile = os.path.join(self.t, "run", "fallback.pid")
        p = subprocess.Popen([SH, SCRIPT, "fallback-wait"], env=self.env)     # no address yet: it waits, as `up` left it
        with open(pidfile, "w") as f:
            f.write(str(p.pid))
        open(os.path.join(self.t, "addr"), "w").close()                       # the address comes: the watcher ends
        p.wait(timeout=10)
        self.assertFalse(os.path.exists(pidfile))
        with open(pidfile, "w") as f:                                         # a pid file that names another process is left alone
            f.write("1")
        self.run_script("fallback-wait")
        self.assertTrue(os.path.exists(pidfile))

if __name__ == "__main__":
    unittest.main()
