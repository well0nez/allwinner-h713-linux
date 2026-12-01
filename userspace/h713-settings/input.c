// SPDX-License-Identifier: GPL-2.0
/*
 * The remote's keys for the page. The launcher starts its entries detached and lets go of the remote's devices, so a page
 * that is opened from it reads them itself - the same two as h713-keys: the Bluetooth remote (1d5a:c081) and the IR
 * receiver (input name "sunxi-ir") - and holds them alone (EVIOCGRAB) while it is open: Kodi under cage gets no key from the
 * page's navigation, and nothing happens twice. h713-keys and h713-power see nothing meanwhile, so what they would do with
 * the keys that matter is done here: volume, mute and focus by the row's own commands, Power by h713-power's datagram.
 * Another keyboard (USB, Bluetooth) is held too while the page is open, and moves it: arrows, Enter, Esc or Backspace for Back, Home;
 * none of the remote's volume, focus or Power keys.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "settings.h"

#define MAXDEV 10

static int fd[MAXDEV], nfd;
static bool kbd[MAXDEV];		/* a keyboard, not the remote: it has the arrows, Enter and Back only */
static bool grabbed;
static double stamp_ms;		/* the kernel's time (CLOCK_REALTIME) of the key input_key returned last: the key-to-wall measurement starts here */

double input_stamp(void)
{
	double t = stamp_ms;

	stamp_ms = 0;
	return t;
}

static bool read_line(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");

	out[0] = '\0';
	if (!f)
		return false;
	if (fgets(out, (int)n, f))
		out[strcspn(out, "\n")] = '\0';
	fclose(f);
	return out[0] != '\0';
}

/* true when the device node at `path` is one of the open ones (same device number: a node that was removed and made again, a phone that
 * paired again, is not - its old descriptor has gone dead and is dropped before a look) */
static bool is_open(const char *path)
{
	struct stat st, o;

	if (stat(path, &st))
		return false;
	for (int i = 0; i < nfd; i++)
		if (!fstat(fd[i], &o) && o.st_rdev == st.st_rdev && S_ISCHR(o.st_mode))
			return true;
	return false;
}

/* a keyboard: Esc, Enter, A and Up in the key bitmap of sysfs (capabilities/key: longs, the highest first - the longs of this machine) */
static bool has_keys(const char *base, const char *event)
{
	static const int need[] = { KEY_ESC, KEY_ENTER, KEY_A, KEY_UP };
	char p[512], v[512], *save = NULL;
	unsigned long words[16];
	size_t n = 0;

	snprintf(p, sizeof(p), "%s/%s/device/capabilities/key", base, event);
	if (!read_line(p, v, sizeof(v)))
		return false;
	for (char *w = strtok_r(v, " ", &save); w && n < 16; w = strtok_r(NULL, " ", &save))
		words[n++] = strtoul(w, NULL, 16);
	for (size_t i = 0; i < sizeof(need) / sizeof(need[0]); i++) {
		size_t word = (size_t)need[i] / (8 * sizeof(unsigned long));

		if (word >= n || !(words[n - 1 - word] >> (need[i] % (8 * sizeof(unsigned long))) & 1))
			return false;
	}
	return true;
}

static void discover(void);

static bool find_mode;		/* the devices were looked for in the sysfs (not listed by the tests): they are looked for again */
static long next_scan_ms;

static int scan_interval(void)
{
	const char *v = getenv("H713_SETTINGS_SCAN_MS");

	return v && atoi(v) > 0 ? atoi(v) : 2000;
}

static long mono_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static int hold(int i)
{
	return getenv("H713_SETTINGS_NOGRAB") ? 0 : ioctl(fd[i], EVIOCGRAB, 1);	/* (the tests' FIFOs cannot be grabbed) */
}

static void drop(int i)
{
	close(fd[i]);
	memmove(&fd[i], &fd[i + 1], (size_t)(nfd - i - 1) * sizeof(fd[0]));
	memmove(&kbd[i], &kbd[i + 1], (size_t)(nfd - i - 1) * sizeof(kbd[0]));
	nfd--;
}

/* a device that went away (unplugged, paired again) reports an error and hang-up for ever: close it, or the loop spins on it */
static void drop_dead(void)
{
	for (int i = nfd - 1; i >= 0; i--) {
		struct pollfd p = { fd[i], 0, 0 };

		if (poll(&p, 1, 0) > 0 && (p.revents & (POLLERR | POLLHUP | POLLNVAL)))
			drop(i);
	}
}

/* the page is open for minutes: a keyboard that connects, or pairs again, meanwhile is held like the others, or Kodi would get its keys */
static void rescan(void)
{
	int old;

	drop_dead();
	old = nfd;
	discover();
	for (int i = nfd - 1; i >= old; i--)
		if (hold(i)) {
			fprintf(stderr, "h713-settings: a new %s cannot be held: %s\n", kbd[i] ? "keyboard" : "device", strerror(errno));
			drop(i);
		}
}

/* the event nodes of the stock remote and of h713-pad's keyboard, by the sysfs the way h713-keys finds them, the other keyboards, and the
 * other nodes of the same device (a phone in keyboard mode has a keyboard, a consumer control and a mouse: one Bluetooth address, `uniq`;
 * a node without one, the power button, is nobody's sibling) */
static void discover(void)
{
	const char *sys = getenv("H713_SETTINGS_SYS");
	char base[200], p[512], name[64], vendor[16], product[16], uniq[48], kbuniq[8][48];
	int nkb = 0;
	struct dirent *e;
	DIR *d;

	snprintf(base, sizeof(base), "%s/class/input", sys && *sys ? sys : "/sys");
	d = opendir(base);
	while (d && (e = readdir(d)) && nkb < 8) {
		if (strncmp(e->d_name, "event", 5) || !has_keys(base, e->d_name))
			continue;
		snprintf(p, sizeof(p), "%s/%s/device/name", base, e->d_name);
		read_line(p, name, sizeof(name));
		snprintf(p, sizeof(p), "%s/%s/device/uniq", base, e->d_name);
		if (strcmp(name, "sunxi-ir") && strcmp(name, "h713-pad") && read_line(p, kbuniq[nkb], sizeof(kbuniq[0])))
			nkb++;
	}
	if (d)
		rewinddir(d);
	while (d && (e = readdir(d)) && nfd < MAXDEV) {
		bool ble, ir, pad, sibling = false;

		if (strncmp(e->d_name, "event", 5))
			continue;
		snprintf(p, sizeof(p), "%s/%s/device/id/vendor", base, e->d_name);
		read_line(p, vendor, sizeof(vendor));
		snprintf(p, sizeof(p), "%s/%s/device/id/product", base, e->d_name);
		read_line(p, product, sizeof(product));
		snprintf(p, sizeof(p), "%s/%s/device/name", base, e->d_name);
		read_line(p, name, sizeof(name));
		ble = !strcmp(vendor, "1d5a") && !strcmp(product, "c081");
		ir = !strcmp(name, "sunxi-ir");
		pad = !strcmp(name, "h713-pad");		/* h713-pad's virtual keyboard: a gamepad's buttons as keys */
		kbd[nfd] = !ble && !ir && !pad;
		snprintf(p, sizeof(p), "%s/%s/device/uniq", base, e->d_name);
		if (read_line(p, uniq, sizeof(uniq)))
			for (int i = 0; i < nkb; i++)
				sibling |= !strcmp(uniq, kbuniq[i]);
		if (kbd[nfd] && !has_keys(base, e->d_name) && !sibling)
			continue;
		snprintf(p, sizeof(p), "%s/%s", getenv("H713_SETTINGS_DEV") ? getenv("H713_SETTINGS_DEV") : "/dev/input", e->d_name);
		if (is_open(p))
			continue;
		if ((fd[nfd] = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) >= 0)
			nfd++;
	}
	if (d)
		closedir(d);
}

static void launcher_keys_load(void);

/* the devices to hold: H713_SETTINGS_INPUT = a comma-separated list of files (the tests: FIFOs, which cannot be grabbed).
 * Opened read-write: a FIFO without a writer reports POLLHUP for ever, and the loop would spin between two keys (12 s of
 * CPU in 40 s, Mythos 18.10.2026); holding a writer ourselves keeps poll() asleep until the next key. */
int input_open(void)
{
	const char *list = getenv("H713_SETTINGS_INPUT");

	launcher_keys_load();
	if (list && *list) {
		char buf[512], *save = NULL;

		snprintf(buf, sizeof(buf), "%s", list);
		for (char *p = strtok_r(buf, ",", &save); p && nfd < MAXDEV; p = strtok_r(NULL, ",", &save)) {
			kbd[nfd] = !strncmp(p, "kbd:", 4);	/* "kbd:" in front of a file: another keyboard, not the remote */
			if ((fd[nfd] = open(kbd[nfd] ? p + 4 : p, O_RDWR | O_NONBLOCK | O_CLOEXEC)) >= 0)
				nfd++;
		}
		return nfd;
	}
	discover();
	for (int i = 0; i < nfd; i++)
		if (hold(i)) {
			fprintf(stderr, "h713-settings: the %s cannot be held: %s\n", kbd[i] ? "keyboard" : "remote's device", strerror(errno));
			if (kbd[i]) {		/* a keyboard only shares its keys with Kodi: leave it out */
				drop(i--);
				continue;
			}
			input_close();
			return 0;	/* a page the keys of which Kodi would share is worse than none */
		}
	grabbed = nfd > 0;
	find_mode = true;
	next_scan_ms = mono_ms() + scan_interval();
	return nfd;
}

void input_close(void)
{
	for (int i = 0; i < nfd; i++) {
		if (grabbed)
			ioctl(fd[i], EVIOCGRAB, 0);
		close(fd[i]);
	}
	nfd = 0;
	grabbed = false;
	find_mode = false;
}

#ifndef KEY_VOICECOMMAND
#define KEY_VOICECOMMAND 0x246
#endif
#ifndef KEY_MICMUTE
#define KEY_MICMUTE 0xf8
#endif

/* The keys that open the launcher (keys.conf launcher_keys; KEY_HOMEPAGE is the page's Home already): a source key on a remote with a
 * Home key of its own (KEY_RECORD, say). h713-keys cannot see it while the page holds the remote, so the page ends into the
 * launcher on it. The names are the ones h713-keys accepts (its CODES table), so that the two agree on which keys these are; a key
 * the page already gives a meaning (arrows, OK, Back, Power, volume, focus) keeps it, and another name is a warning. */
static int launcher_code[8], nlauncher;

static void launcher_keys_load(void)
{
	static const struct { const char *name; int code; } known[] = {
		{ "KEY_RECORD", KEY_RECORD }, { "KEY_MENU", KEY_MENU }, { "KEY_F3", KEY_F3 }, { "KEY_F6", KEY_F6 },
		{ "KEY_SEARCH", KEY_SEARCH }, { "KEY_VOICECOMMAND", KEY_VOICECOMMAND }, { "KEY_MICMUTE", KEY_MICMUTE },
	};
	char v[256], *save = NULL;

	nlauncher = 0;
	if (!conf_get(etc("keys.conf"), "launcher_keys", v, sizeof(v)))
		return;
	for (char *w = strtok_r(v, " \t", &save); w; w = strtok_r(NULL, " \t", &save)) {
		bool ok = !strcmp(w, "KEY_HOMEPAGE");	/* the page's Home */

		for (size_t i = 0; i < sizeof(known) / sizeof(known[0]) && !ok; i++)
			if (!strcmp(w, known[i].name) && nlauncher < 8)
				launcher_code[nlauncher++] = known[i].code, ok = true;
		if (!ok)
			fprintf(stderr, "h713-settings: launcher_keys: %s is not a key name h713-keys knows, it does not close the page\n", w);
	}
}

/* the key names of the kernel: what h713-keys reads (docs/tools/h713-keys.md). Menu (KEY_COMPOSE since the rule, KEY_MENU) is
 * recognised and has no meaning on the page. */
static int map(int code, int value)
{
	if (value == 0)
		return 0;		/* a release is no key (on the box a press and its release moved an arrow twice) */
	switch (code) {			/* the arrows go on repeating: a held key moves on */
	case KEY_UP:
		return KE_UP;
	case KEY_DOWN:
		return KE_DOWN;
	case KEY_LEFT:
		return KE_LEFT;
	case KEY_RIGHT:
		return KE_RIGHT;
	}
	if (value != 1)
		return 0;		/* the rest counts on the press, not on the repeat */
	switch (code) {
	case KEY_ENTER:			/* the remote's OK since 70-h713-remote.rules: a client (cage, Kodi) gets no code above 247 */
	case 352:			/* KEY_OK: the same key without the rule */
	case 353:			/* KEY_SELECT: the Bluetooth remote's "Menu Pick" without it */
	case BTN_LEFT:			/* the remote in its mouse mode sends OK as the left button; the page has no pointer */
		return KE_OK;
	case KEY_BACK:
		return KE_BACK;
	case KEY_HOMEPAGE:
		return KE_HOME;
	case KEY_POWER:
		return KE_POWER;
	case KEY_VOLUMEUP:
		return KE_VOL_UP;
	case KEY_VOLUMEDOWN:
		return KE_VOL_DOWN;
	case KEY_MUTE:
		return KE_MUTE;
	case KEY_F4:
		return KE_FOCUS_UP;
	case KEY_F5:
		return KE_FOCUS_DOWN;
	}
	for (int i = 0; i < nlauncher; i++)
		if (code == launcher_code[i])
			return KE_LAUNCHER;
	return 0;
}

/* a keyboard's keys: the arrows (they go on repeating), Enter, OK and Select, Esc, Backspace and Back, Home and the home-page key. Nothing else: its volume keys are Kodi's. */
static int map_keyboard(int code, int value)
{
	switch (code) {
	case KEY_UP:
		return value ? KE_UP : 0;
	case KEY_DOWN:
		return value ? KE_DOWN : 0;
	case KEY_LEFT:
		return value ? KE_LEFT : 0;
	case KEY_RIGHT:
		return value ? KE_RIGHT : 0;
	}
	if (value != 1)
		return 0;
	switch (code) {
	case KEY_ENTER:
	case KEY_KPENTER:
	case 352:			/* KEY_OK and KEY_SELECT: a phone's remote mode has them, as the stock remote does */
	case 353:
		return KE_OK;
	case KEY_ESC:
	case KEY_BACKSPACE:
	case KEY_BACK:
		return KE_BACK;
	case KEY_HOME:
	case KEY_HOMEPAGE:
		return KE_HOME;
	}
	return 0;
}

int input_key(int timeout_ms)
{
	struct pollfd p[MAXDEV];

	if (find_mode) {
		long now = mono_ms();

		if (now >= next_scan_ms) {
			rescan();
			next_scan_ms = now + scan_interval();
		}
		if (timeout_ms < 0 || timeout_ms > scan_interval())
			timeout_ms = scan_interval();
	}
	for (int i = 0; i < nfd; i++)
		p[i] = (struct pollfd){ fd[i], POLLIN, 0 };
	if (!nfd) {
		if (timeout_ms > 0)
			usleep((useconds_t)timeout_ms * 1000);
		return KE_NONE;
	}
	if (poll(p, (nfds_t)nfd, timeout_ms) <= 0)
		return KE_NONE;
	for (int i = 0; i < nfd; i++)
		if (p[i].revents & (POLLERR | POLLHUP | POLLNVAL) && !(p[i].revents & POLLIN)) {
			if (find_mode)
				drop_dead();	/* (a test's FIFO never hangs up: it has our own writer) */
			return KE_NONE;
		}
	for (int i = 0; i < nfd; i++) {
		struct input_event ev;

		if (!(p[i].revents & POLLIN))
			continue;
		if (read(fd[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev) && ev.type == EV_KEY) {
			int k = kbd[i] ? map_keyboard(ev.code, ev.value) : map(ev.code, ev.value);

			if (k) {
				stamp_ms = ev.time.tv_sec * 1e3 + ev.time.tv_usec / 1e3;
				return k;
			}
		}
	}
	return KE_NONE;
}

/* the press the page cannot take: h713-power's (the datagram h713-keys sends for a Power press with its launcher open). "down": the
 * remote is let go and h713-power did not see the press, so it starts it now on the device that has Power down - a short press
 * on the release gives the countdown, a hold of long_s the power-off, as without the page */
void input_power(void)
{
	const char *path = getenv("H713_SETTINGS_POWER");
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);

	snprintf(a.sun_path, sizeof(a.sun_path), "%s", path && *path ? path : "/run/h713-power.sock");
	if (s >= 0) {
		if (sendto(s, "down", 4, MSG_NOSIGNAL, (struct sockaddr *)&a, sizeof(a)) < 0)
			fprintf(stderr, "h713-settings: h713-power does not answer (%s) - the Power press is lost\n", strerror(errno));
		close(s);
	}
}
