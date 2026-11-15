// SPDX-License-Identifier: GPL-2.0
/*
 * h713-repeat -- how fast a held key repeats under Kodi, set in /etc/h713/keys.conf.
 *
 * Wayland leaves the repeat of a held key to the client: the compositor tells it a rate and a delay, and Kodi repeats on that
 * basis, and then speeds a held list up. cage, the compositor Kodi runs under, hard-codes them (seat.c: 25 a second after 600 ms)
 * and has no setting for them. This library is loaded into cage (LD_PRELOAD in h713-kodi.service) and stands in front of the one
 * call that sets them, wlr_keyboard_set_repeat_info(): the numbers of keys.conf's repeat_rate and repeat_delay replace cage's. A
 * file without the lines, or with a line that is not a number in range, leaves cage's own. Read at each call (once per keyboard
 * that cage finds), so a change takes effect when Kodi is started again.
 *
 *   repeat_delay = 500     milliseconds before a held key repeats, 100..2000
 *   repeat_rate  = 15      repeats a second, 0..100 (0: no repeat)
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct wlr_keyboard;				/* wlroots' type: only passed on, never looked into */

/* the value of "key = number" in the file, when the file has such a line and the number is lo..hi; the last such line counts */
static int conf_number(const char *path, const char *key, int lo, int hi, int *out)
{
	FILE *f = fopen(path, "r");
	char line[256];
	size_t n = strlen(key);
	int found = 0;

	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f)) {
		char *p = line, *end;
		long v;

		while (isspace((unsigned char)*p))
			p++;
		if (strncmp(p, key, n) || (p[n] != '=' && !isspace((unsigned char)p[n])))
			continue;
		p += n;
		while (isspace((unsigned char)*p))
			p++;
		if (*p++ != '=')
			continue;
		v = strtol(p, &end, 10);
		if (end == p)
			continue;
		while (isspace((unsigned char)*end))
			end++;
		if ((*end && *end != '#' && *end != '\n') || v < lo || v > hi)
			continue;
		*out = (int)v;
		found = 1;
	}
	fclose(f);
	return found;
}

void wlr_keyboard_set_repeat_info(struct wlr_keyboard *kb, int32_t rate, int32_t delay)
{
	static void (*real)(struct wlr_keyboard *, int32_t, int32_t);
	const char *path = getenv("H713_KEYS_CONF");
	int v;

	if (!real)
		real = (void (*)(struct wlr_keyboard *, int32_t, int32_t))dlsym(RTLD_NEXT, "wlr_keyboard_set_repeat_info");
	if (!real)
		return;
	if (!path || !*path)
		path = "/etc/h713/keys.conf";
	if (conf_number(path, "repeat_rate", 0, 100, &v))
		rate = v;
	if (conf_number(path, "repeat_delay", 100, 2000, &v))
		delay = v;
	real(kb, rate, delay);
}
