// SPDX-License-Identifier: GPL-2.0
/*
 * The remote's keys for the page. The launcher starts its entries detached and lets go of the remote's devices, so a page
 * that is opened from it reads them itself - the same two as h713-keys: the Bluetooth remote (1d5a:c081) and the IR
 * receiver (input name "sunxi-ir") - and holds them alone (EVIOCGRAB) while it is open: Kodi under cage gets no key from the
 * page's navigation, and nothing happens twice. h713-keys and h713-power see nothing meanwhile, so what they would do with
 * the keys that matter is done here: volume, mute and focus by the row's own commands, Power by h713-power's datagram.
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
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "settings.h"

#define MAXDEV 6

static int fd[MAXDEV], nfd;
static char node[MAXDEV][32];	/* the event node behind fd[i]; empty: a file of the tests' list */
static bool grabbed;
static bool live;		/* the devices come from sysfs, so they can come and go while the page is open */
static double scanned_ms;	/* when sysfs was last looked through */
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

/* the event nodes of the stock remote, by the sysfs the way h713-keys finds them */
static void discover(void)
{
	const char *sys = getenv("H713_SETTINGS_SYS");
	char base[200], p[512], name[64], vendor[16], product[16];
	struct dirent *e;
	DIR *d;

	snprintf(base, sizeof(base), "%s/class/input", sys && *sys ? sys : "/sys");
	d = opendir(base);
	while (d && (e = readdir(d)) && nfd < MAXDEV) {
		bool ble, ir, held = false;

		if (strncmp(e->d_name, "event", 5))
			continue;
		for (int i = 0; i < nfd; i++)
			held |= !strcmp(node[i], e->d_name);
		if (held)
			continue;
		snprintf(p, sizeof(p), "%s/%s/device/id/vendor", base, e->d_name);
		read_line(p, vendor, sizeof(vendor));
		snprintf(p, sizeof(p), "%s/%s/device/id/product", base, e->d_name);
		read_line(p, product, sizeof(product));
		snprintf(p, sizeof(p), "%s/%s/device/name", base, e->d_name);
		read_line(p, name, sizeof(name));
		ble = !strcmp(vendor, "1d5a") && !strcmp(product, "c081");
		ir = !strcmp(name, "sunxi-ir");
		if (!ble && !ir)
			continue;
		snprintf(p, sizeof(p), "%s/%s", getenv("H713_SETTINGS_DEV") ? getenv("H713_SETTINGS_DEV") : "/dev/input", e->d_name);
		if ((fd[nfd] = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) >= 0)
			snprintf(node[nfd++], sizeof(node[0]), "%.31s", e->d_name);
	}
	if (d)
		closedir(d);
}

static double mono_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void drop(int i)
{
	close(fd[i]);
	nfd--;
	memmove(&fd[i], &fd[i + 1], (size_t)(nfd - i) * sizeof(fd[0]));
	memmove(&node[i], &node[i + 1], (size_t)(nfd - i) * sizeof(node[0]));
}

/* A Bluetooth remote that connects while the page is open is a new event node (HY310, 02.01.2027: the page was opened over infrared,
 * the remote connected five seconds later, and from then on its keys went to h713-keys and the page was dead). Once a second sysfs is
 * looked through again; what is new is held like the others, and what cannot be held is left alone and tried again. */
static void rescan(void)
{
	int had = nfd;

	if (!live || mono_ms() - scanned_ms < 1000)
		return;
	scanned_ms = mono_ms();
	discover();
	for (int i = nfd - 1; i >= had; i--)
		if (ioctl(fd[i], EVIOCGRAB, 1) && !getenv("H713_SETTINGS_DEV"))	/* (the tests' nodes are FIFOs) */
			drop(i);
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
		for (char *p = strtok_r(buf, ",", &save); p && nfd < MAXDEV; p = strtok_r(NULL, ",", &save))
			if ((fd[nfd] = open(p, O_RDWR | O_NONBLOCK | O_CLOEXEC)) >= 0)
				nfd++;
		return nfd;
	}
	live = true;
	scanned_ms = mono_ms();
	discover();
	for (int i = 0; i < nfd; i++)
		if (ioctl(fd[i], EVIOCGRAB, 1) && !getenv("H713_SETTINGS_DEV")) {
			fprintf(stderr, "h713-settings: the remote's device cannot be held: %s\n", strerror(errno));
			input_close();
			return 0;	/* a page the keys of which Kodi would share is worse than none */
		}
	grabbed = nfd > 0;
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
	memset(node, 0, sizeof(node));
	grabbed = false;
	live = false;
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

static int key_once(int timeout_ms)
{
	struct pollfd p[MAXDEV];

	for (int i = 0; i < nfd; i++)
		p[i] = (struct pollfd){ fd[i], POLLIN, 0 };
	if (!nfd) {
		if (timeout_ms > 0)
			usleep((useconds_t)timeout_ms * 1000);
		return KE_NONE;
	}
	if (poll(p, (nfds_t)nfd, timeout_ms) <= 0)
		return KE_NONE;
	for (int i = nfd - 1; i >= 0; i--) {
		struct input_event ev;

		if (!(p[i].revents & POLLIN)) {
			if (live && p[i].revents & (POLLERR | POLLHUP | POLLNVAL))
				drop(i);	/* the remote went away: poll() would answer at once for ever */
			continue;
		}
		if (read(fd[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev) && ev.type == EV_KEY) {
			int k = map(ev.code, ev.value);

			if (k) {
				stamp_ms = ev.time.tv_sec * 1e3 + ev.time.tv_usec / 1e3;
				return k;
			}
		}
	}
	return KE_NONE;
}

/* the next key, or KE_NONE after timeout_ms at the latest; a wait is cut at the next look for new devices */
int input_key(int timeout_ms)
{
	double end = mono_ms() + timeout_ms;

	for (;;) {
		double left = end - mono_ms(), look = scanned_ms + 1000 - mono_ms();
		int k;

		rescan();
		if (!live || left <= look || left <= 0)
			return key_once(left > 0 ? (int)left : 0);
		k = key_once(look > 0 ? (int)look + 1 : 1);
		if (k)
			return k;
	}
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
