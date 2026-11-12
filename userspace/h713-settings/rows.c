// SPDX-License-Identifier: GPL-2.0
/*
 * The areas and their rows: what each one reads from a tool, and the one command it sends back. The page
 * (main.c, ui.c) knows nothing of h713-tv or h713-warp; this file knows nothing of pixels.
 *
 * What a tool cannot do has no row: no gamma or colour temperature on a board whose curves h713-tv could not read (it says
 * so in its status), no sound output choice (one output), no autofocus at power-on (nothing runs it), no list of saved
 * Wi-Fi networks (wifi.env holds one). The report lists them.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <dirent.h>
#include <glob.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

#include "settings.h"

struct area areas[MAXAREA];
int nareas;
int area_keystone = -1, area_sound = -1, area_wifi = -1;
static int area_lamp = -1;
static struct row *r_btpower, *r_btstatus, *r_btname, *r_btadd, *r_btfound, *r_btpaired, *r_btforget;
static bool bt_on[MAXOPT];		/* the paired devices (r_btpaired's options) that are connected now */

/*
 * The Colour area (hue and saturation of six primaries, the firmware's colour manager) is left out: on the HY310 the block
 * has no visible effect in any state, measured with the camera (cm-diagnose, 20.10.2026; TODO 2.119 asks whether it works
 * under the vendor's system at all). `h713-tv ctl set cm_*` stays. H713_SETTINGS_COLOUR=1 brings the area back (the host tests).
 */
static bool colour_area(void)
{
	const char *e = getenv("H713_SETTINGS_COLOUR");

	return e && !strcmp(e, "1");
}

static char out[4096];
static bool have_accel, have_cam, have_motor, standby_ok;
static int active = -1;			/* the area that is open */

static double now_s(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static void add_opt(struct row *r, const char *arg, const char *label)
{
	if (r->n < MAXOPT) {
		snprintf(r->arg[r->n], sizeof(r->arg[0]), "%s", arg);
		snprintf(r->opt[r->n], sizeof(r->opt[0]), "%s", label);
		r->n++;
	}
}

static int opt_find(const struct row *r, const char *arg)
{
	for (int i = 0; i < r->n; i++)
		if (!strcmp(r->arg[i], arg))
			return i;
	return -1;
}

/* "energy_saving" -> "Energy saving" */
static void title(const char *s, char *d, size_t n)
{
	snprintf(d, n, "%s", s);
	for (char *c = d; *c; c++)
		if (*c == '_')
			*c = ' ';
	d[0] = (char)toupper((unsigned char)d[0]);
}

static struct row *new_row(struct area *a, const char *label, enum kind kind)
{
	struct row *r = &a->row[a->n++];

	r->label = label;
	r->kind = kind;
	return r;
}

/* --- the picture values reach the eMMC once, when the hand has rested (h713-tv ctl save) --------------------- */

static double save_at;			/* when ctl save is due; 0: nothing waits */

static void picture_dirty(void)
{
	save_at = now_s() + 1.5;
}

static void picture_save(void)
{
	char v[32];

	save_at = 0;
	tv("save");
	/* the kept values apply at the start only for the preset they belong to: "last" makes it the one kept */
	if (!conf_get(etc("tv.conf"), "preset", v, sizeof(v)) || strcmp(v, "last"))
		conf_set(etc("tv.conf"), "preset", "last");
}

static void turn_settle(void);
static void turn_start(void);
static void bt_snap_stop(void);

void rows_flush(void)
{
	if (save_at)
		picture_save();
	turn_settle();			/* the last value the hand set is applied, though the page ends: its run goes on alone */
	turn_start();
	bt_snap_stop();			/* a Bluetooth snapshot still being read does not outlive the page */
}

/* --- a few things the tools print --------------------------------------------------------------------------- */

static int num_after(const char *s, const char *tag, int def)
{
	const char *p = strstr(s, tag);

	return p ? atoi(p + strlen(tag)) : def;
}

static void features(void)
{
	const char *argv[] = { "h713-features", "status", NULL };
	static bool known;			/* the hardware does not change: asked once (a Python start is 0.2 s on the board) */
	char *save = NULL, *line;

	if (known)
		return;
	have_accel = have_cam = have_motor = false;
	if (run(argv, out, sizeof(out), 5000) != 0)
		return;		/* unknown: the controls stay hidden, nothing is guessed */
	known = true;
	for (line = strtok_r(out, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		const char *w = line + strcspn(line, " ");
		bool there;

		w += strspn(w, " ");
		there = !strncmp(w, "present", 7);	/* "not present on this board" starts with "not" */

		if (!strncmp(line, "accelerometer", 13))
			have_accel = there;
		else if (!strncmp(line, "camera", 6))
			have_cam = there;
		else if (!strncmp(line, "focus-motor", 11))
			have_motor = there;
	}
}

/* --- the single job: a tool that runs for seconds (autofocus, measuring, focus by hand) ---------------------- */

static struct { pid_t pid; struct row *row; const char *ok, *bad; } job;
static int focus_pending;		/* presses of focus by hand that wait for the motor */
static struct row *r_focus;

static void focus_start(void);

static bool job_start(struct row *r, const char *const *argv, const char *running, const char *ok, const char *bad)
{
	if (job.pid > 0) {
		snprintf(r->text, sizeof(r->text), "Busy");
		return false;
	}
	job.pid = spawn(argv);
	job.row = r;
	job.ok = ok;
	job.bad = bad;
	snprintf(r->text, sizeof(r->text), "%s", job.pid > 0 ? running : bad);
	return job.pid > 0;
}

/* --- Picture ------------------------------------------------------------------------------------------------- */

#define GAMMA_STANDARD	3		/* the stop of 2.2, the standard for video (h713-tv's level 3) */

static struct row *r_preset, *r_aspect, *r_gamma, *r_ctemp;

static bool stops_read(struct row *r);

static void slider_load_from(struct row *r, const char *list)
{
	/* "  brightness                 50  (0..100)" */
	char key[40], *p = strstr(list, "\n  ");

	for (; p; p = strstr(p + 1, "\n  ")) {
		int v, lo, hi;

		if (sscanf(p + 1, " %39s %d (%d..%d)", key, &v, &lo, &hi) == 4 && !strcmp(key, r->tag)) {
			r->val = v, r->min = lo, r->max = hi;
			r->hidden = false;
			return;
		}
	}
	r->hidden = true;		/* this device has no such control */
}

static void slider_apply(struct row *r, int dir)
{
	int v = clampi(r->val + dir * r->step, r->min, r->max);

	if (v == r->val || !tv("set %s %d", r->tag, v))
		return;
	r->val = v;
	picture_dirty();
}

static const char *aspect_label(const char *a)
{
	return !strcmp(a, "auto") ? "Auto" : !strcmp(a, "proportional") ? "Original" : !strcmp(a, "full") ? "Fill" : a;
}

static void preset_apply(struct row *r, int dir)
{
	(void)dir;
	if (tv("preset %s", r->arg[r->val]))
		picture_dirty();
	areas[0].enter(&areas[0]);	/* the nine controls moved with the preset */
}

/* the value of a choice as the tool says it now (the answer to a bare ask), not as it was asked for: a refusal shows */
static void choice_read(struct row *r, bool (*ask)(const char *fmt, ...), const char *cmd, const char *prefix)
{
	char cur[24] = "";

	if (ask("%s", cmd) && !strncmp(reply, prefix, strlen(prefix)) && sscanf(reply + strlen(prefix), "%23s", cur) == 1 &&
	    opt_find(r, cur) >= 0)
		r->val = opt_find(r, cur);
}

static void aspect_apply(struct row *r, int dir)
{
	(void)dir;
	if (tv("aspect %s", r->arg[r->val]))
		picture_dirty();
	choice_read(r, tv, "aspect", "ok aspect ");
}

static void picture_reset(struct row *r, int dir)
{
	(void)dir;
	tv("preset standard");
	tv("aspect auto");
	if (!r_gamma->hidden)
		tv("set gamma %d", GAMMA_STANDARD);	/* the standard for video, 2.2; the colour temperature has its own Reset (White balance) */
	picture_save();
	areas[0].enter(&areas[0]);
	snprintf(r->text, sizeof(r->text), "Done");
}

static void picture_enter(struct area *a)
{
	char *p, *save = NULL, cur[40] = "";

	tv("list");
	snprintf(out, sizeof(out), "%s", reply);
	for (int i = 0; i < a->n; i++)
		if (a->row[i].kind == R_SLIDER && !a->row[i].n)		/* a slider with named stops is not one of the tool's list */
			slider_load_from(&a->row[i], out);
	/* gamma has no row on a board whose curves h713-tv could not read; the colour temperature goes with it (the same curves) */
	r_gamma->hidden = !stops_read(r_gamma);
	r_preset->note = r_gamma->hidden ? NULL : "Also sets the colour temperature (White balance) while that is on Auto.";
	/* the presets: asking without a name makes h713-tv list the ones this device has */
	r_preset->n = 0;
	tv("preset");
	p = strstr(reply, "name: ");
	if (p)
		for (char *w = strtok_r(p + 6, " \n", &save); w; w = strtok_r(NULL, " \n", &save)) {
			char label[24];

			title(w, label, sizeof(label));
			add_opt(r_preset, w, label);
		}
	r_preset->hidden = !r_preset->n;
	tv("status brief");		/* 8 ms; the full status asks the firmware and takes 55 */
	p = strstr(reply, "\npreset ");
	if (p)
		sscanf(p + 8, " %39s", cur);
	r_preset->val = opt_find(r_preset, cur) < 0 ? 0 : opt_find(r_preset, cur);
	r_aspect->n = 0;
	r_aspect->hidden = !tv("aspect");
	if ((p = strstr(reply, "possible: "))) {
		for (char *w = strtok_r(p + 10, " \n", &save); w; w = strtok_r(NULL, " \n", &save))
			if (strcmp(w, "zoom"))		/* refused: the firmware stops the picture with it */
				add_opt(r_aspect, w, aspect_label(w));
		tv("aspect");
		sscanf(reply, "ok aspect %39s", cur);
		r_aspect->val = opt_find(r_aspect, cur) < 0 ? 0 : opt_find(r_aspect, cur);
	}
}

/* --- Gamma and Colour temperature: h713-tv's own curves (ctl set gamma N, ctl set colour_temperature NAME) ----- */

/*
 * Both are judged on the picture, so both are sliders with named stops that adjust as one pill over the real picture.
 * Gamma: five stops, 1.8 / 2.0 / 2.1 / 2.2 / 2.4 (h713-tv's levels 0..4, the standard 2.2 is the fourth). Colour
 * temperature: Auto / Warm / Normal / Cool, the track reads warm to cool like the Warm - Cool slider; Auto is "not set by hand":
 * the picture mode brings the value (cinema and hdr warm, vivid cool, the others normal), the other three stay whatever the
 * picture mode is. What a row shows is what h713-tv answers, not what was asked for: its answer to a set is the same line as
 * the answer to a get ("ok gamma = 3 (2.2)", "ok colour_temperature = auto (normal)"), and a refusal shows what it holds.
 */
/* "Normal" and so on, from the first word of "(normal: this board has no warm curve)" or "(normal)" */
static bool stops_parse(struct row *r, const char *line)
{
	char key[48], word[24] = "", eff[24] = "";
	const char *p;
	int at;

	snprintf(key, sizeof(key), "ok %s = ", r->tag);
	if (strncmp(line, key, strlen(key)))
		return false;
	p = line + strlen(key);
	sscanf(p, "%23s", word);
	at = opt_find(r, word);
	if (at < 0)
		return false;
	r->val = at;
	r->text[0] = '\0';
	p += strcspn(p, "(\n");
	if (*p == '(' && r->tag && !strcmp(r->tag, "colour_temperature") && sscanf(p + 1, "%23[a-z]", eff) == 1 && opt_find(r, eff) >= 0)
		snprintf(r->text, sizeof(r->text), "%s: %s", r->opt[at], r->opt[opt_find(r, eff)]);	/* "Auto: Warm": what it comes to */
	return true;
}

static bool stops_read(struct row *r)
{
	return tv("get %s", r->tag) && stops_parse(r, reply);
}

static void stops_apply(struct row *r, int dir)
{
	int old = r->val, v = clampi(r->val + dir, 0, r->n - 1);

	if (v == old)
		return;
	if (tv("set %s %s", r->tag, r->arg[v]) && stops_parse(r, reply)) {
		picture_dirty();
		return;
	}
	stops_read(r);			/* refused: the row shows what the tool holds */
}

static struct row *stops_row(struct area *a, const char *label, const char *tag)
{
	struct row *r = new_row(a, label, R_SLIDER);

	r->tag = tag;
	r->min = 0;
	r->step = 1;
	r->over = true;
	r->hidden = true;		/* until h713-tv has said it has the curves */
	r->apply = stops_apply;
	return r;
}

static void stops_add(struct row *r, const char *arg, const char *label, const char *note)
{
	r->opt_note[r->n] = note;
	add_opt(r, arg, label);
	r->max = r->n - 1;
}

static void gamma_row(struct area *a)
{
	r_gamma = stops_row(a, "Gamma", "gamma");
	r_gamma->val = GAMMA_STANDARD;
	stops_add(r_gamma, "0", "1.8", "Lifts shadows and midtones. For a bright room.");
	stops_add(r_gamma, "1", "2.0", "A little lifted in the shadows.");
	stops_add(r_gamma, "2", "2.1", "A touch lighter than the standard.");
	stops_add(r_gamma, "3", "2.2", "The standard for video. Start here.");
	stops_add(r_gamma, "4", "2.4", "Deeper shadows, more contrast. For a dark room.");
}

static void ctemp_row(struct area *a)
{
	r_ctemp = stops_row(a, "Colour temperature", "colour_temperature");
	stops_add(r_ctemp, "auto", "Auto", "Follows the picture mode: Cinema and HDR are Warm, Vivid is Cool, the rest Normal. Pick a stop to keep it whatever the mode.");
	/* Warm, Normal and Cool are curves the maker measured for this panel; the Warm - Cool and Green - Magenta sliders are set on top of them */
	stops_add(r_ctemp, "warm", "Warm", "Redder whites. The maker's measured warm curve for this panel; it stays when the picture mode changes.");
	stops_add(r_ctemp, "normal", "Normal", "Neutral whites. The maker's measured normal curve for this panel; it stays when the picture mode changes.");
	stops_add(r_ctemp, "cool", "Cool", "Bluer whites. The maker's measured cool curve for this panel; it stays when the picture mode changes.");
}

/* --- White balance and Colour: the firmware's own (h713-tv ctl wb, ctl cm) --------------------------------- */

/*
 * Two sliders for the eye, no instrument: "Warm - Cool" and "Green - Magenta", -50..+50. What they mean in gains lives in
 * h713-tv (color.c): `wb sliders COOL MAGENTA` sends them, the answer of `wb` says where they stand.
 */
static struct row *r_wb_warm, *r_wb_tint, *r_wb_gone, *r_wb_reset;

static bool wb_send(void)
{
	return tv("wb sliders %d %d", r_wb_warm->val, r_wb_tint->val);
}

static void wb_slider_apply(struct row *r, int dir)
{
	int old = r->val, v = clampi(r->val + dir * r->step, r->min, r->max);

	if (v == old)
		return;
	r->val = v;
	if (!wb_send()) {
		r->val = old;
		return;
	}
	picture_dirty();
}

/* Reset gives back everything the page holds: the white balance neutral, and the colour temperature to Auto (the picture mode's) */
static void wb_reset(struct row *r, int dir)
{
	bool ok = tv("wb reset");

	(void)dir;
	if (ok)
		r_wb_warm->val = r_wb_tint->val = 0;
	if (!r_ctemp->hidden && r_ctemp->val) {		/* Auto is the first stop; already on it: nothing to send */
		stops_apply(r_ctemp, -r_ctemp->val);
		ok = ok && !r_ctemp->val;
	}
	if (ok)
		picture_save();
	snprintf(r->text, sizeof(r->text), "%s", ok ? "Done" : "Failed");
}

static void wb_enter(struct area *a)
{
	int w, t;
	bool there = tv("wb") && !strstr(reply, "not available") &&
		     sscanf(reply, "ok wb %*d %*d %*d %*d %*d %*d sliders %d %d", &w, &t) == 2;

	for (int i = 0; i < a->n; i++)
		if (&a->row[i] != r_ctemp)			/* the colour temperature is the curves' (h713-tv), not the firmware's registers */
			a->row[i].hidden = there ? &a->row[i] == r_wb_gone : &a->row[i] != r_wb_gone;
	if (there) {
		r_wb_warm->val = w, r_wb_tint->val = t;
		r_wb_reset->text[0] = '\0';
	}
	r_ctemp->hidden = !stops_read(r_ctemp);
}

/*
 * Colour by primary: one choice of the colour, then its hue and its saturation, as a step on what the picture mode itself
 * puts there (0 = as the board comes). Six of the firmware's ten axes are offered: the primaries and secondaries.
 */
static struct row *r_cm_prim, *r_cm_hue, *r_cm_sat, *r_cm_gone;

static const char *cm_axis(void)
{
	return r_cm_prim->arg[r_cm_prim->val];
}

/* the two sliders as h713-tv holds them for the chosen colour */
static void cm_load(void)
{
	int h = 0, sa = 0;
	char *p;

	if (tv("cm %s", cm_axis()) && (p = strstr(reply, "hue ")))
		sscanf(p, "hue %d sat %d", &h, &sa);
	r_cm_hue->val = clampi(h, r_cm_hue->min, r_cm_hue->max);
	r_cm_sat->val = clampi(sa, r_cm_sat->min, r_cm_sat->max);
}

static void cm_prim_apply(struct row *r, int dir)
{
	(void)r;
	(void)dir;
	cm_load();
}

static void cm_slider_apply(struct row *r, int dir)
{
	int old = r->val, v = clampi(r->val + dir * r->step, r->min, r->max);

	if (v == old)
		return;
	r->val = v;
	if (!tv("set cm_%s_%s %d", cm_axis(), r->tag, v)) {
		r->val = old;
		return;
	}
	picture_dirty();
}

static void cm_reset(struct row *r, int dir)
{
	(void)dir;
	if (tv("cm reset")) {
		r_cm_hue->val = r_cm_sat->val = 0;
		picture_save();
		snprintf(r->text, sizeof(r->text), "Done");
	} else {
		snprintf(r->text, sizeof(r->text), "Failed");
	}
}

static void cm_enter(struct area *a)
{
	bool there = tv("wb") && !strstr(reply, "not available");	/* the same machinery as the white balance */

	for (int i = 0; i < a->n; i++)
		a->row[i].hidden = there ? &a->row[i] == r_cm_gone : &a->row[i] != r_cm_gone;
	if (there)
		cm_load();
}

/* --- Keystone ------------------------------------------------------------------------------------------------ */

static const char *const corner_name[4] = { "tl", "tr", "bl", "br" };
static int corner_v[4][2];
static struct row *r_corners, *r_auto, *r_afterfocus, *r_measure, *r_zoom, *r_mode, *r_turn;

static void after_move_set(const char *v)
{
	const char *restart[] = { "systemctl", "restart", "--no-block", "h713-keystone-auto", NULL };
	char o[128];

	conf_set(etc("keystone.conf"), "after_move", v);
	run(restart, o, sizeof(o), 5000);	/* the unit reads the key at its start; queued, not waited for */
}

static void after_move_load(void)
{
	char v[32] = "off";

	conf_get(etc("keystone.conf"), "after_move", v, sizeof(v));
	r_auto->val = strcmp(v, "off") != 0;
	r_afterfocus->val = !strcmp(v, "keystone+focus");
}

static void auto_apply(struct row *r, int dir)
{
	r->val = dir ? dir > 0 : !r->val;
	after_move_set(r->val ? "keystone" : "off");
	after_move_load();
}

static void afterfocus_apply(struct row *r, int dir)
{
	r->val = dir ? dir > 0 : !r->val;
	/* the autofocus after a move runs behind the automatic keystone: turning it on turns that on too */
	after_move_set(r->val ? "keystone+focus" : r_auto->val ? "keystone" : "off");
	after_move_load();
}

/*
 * Turn to wall: how far the projector stands turned to the side of the wall, which no accelerometer can see. The value is a
 * key of keystone.conf (turn_to_wall, degrees, + when the right side of the picture is the higher one) and is judged on the
 * picture, so it is a pill and the picture follows the keys: every change writes the key and runs `h713-keystone once --apply`,
 * which takes the tilt from the sensor and the turn from the file and writes the eight corners (the ones set by hand go).
 * A run takes a good part of a second, so there is never more than one: a press while it runs only changes the key, and the
 * run that follows takes the last value - presses are not queued, and none is lost.
 */
#define TURN_MAX 30			/* degrees to either side: what h713-keystone accepts */
static bool turn_pending;		/* the file holds a value no run has applied yet */

static void turn_start(void)
{
	const char *argv[] = { "h713-keystone", "once", "--apply", NULL };

	if (!turn_pending || job.pid > 0)
		return;
	turn_pending = false;
	job.pid = spawn(argv);
	job.row = r_turn;
	job.ok = job.bad = "";
	if (job.pid < 0)
		job.pid = 0;
}

/*
 * a job that is under way is waited for (3 s at most), whichever it is: before the keystone is reset and when the page ends.
 * Measure again now and the autofocus have read the configuration at their start, so a turn pressed in the last seconds
 * would stand in the file and wait for the next run if the page left while one of them was going.
 */
static void turn_settle(void)
{
	for (int i = 0; i < 60 && job.pid > 0; i++) {
		int status;

		if (waitpid(job.pid, &status, WNOHANG) == job.pid)
			job.pid = 0;
		else
			usleep(50000);
	}
}

static void turn_apply(struct row *r, int dir)
{
	int v = clampi(r->val + dir * r->step, r->min, r->max);
	char s[8];

	if (v == r->val)
		return;
	r->val = v;
	snprintf(s, sizeof(s), "%d", v);
	conf_set(etc("keystone.conf"), "turn_to_wall", s);
	turn_pending = true;
	turn_start();
}

static void measure_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-keystone", "once", "--apply", NULL };

	(void)dir;
	job_start(r, argv, "Measuring...", "Done", "Failed");
}

static void zoom_apply(struct row *r, int dir)
{
	int v = clampi(r->val + dir * r->step, r->min, r->max);

	if (v == r->val || !warp("zoom %d", v))
		return;
	if (v < 100)
		warp("on");		/* a screen zoom needs the warp, as the web page does it */
	r->val = v;
}

static void mode_apply(struct row *r, int dir)
{
	(void)dir;
	warp("mode %s", r->arg[r->val]);
	choice_read(r, warp, "mode", "ok mode ");
}

static void keystone_reset(struct row *r, int dir)
{
	(void)dir;
	turn_settle();			/* a run of the automatic that is under way would write its corners after the reset */
	turn_pending = false;
	warp("keystone reset");
	warp("zoom 100");
	r_turn->val = 0;		/* no turn is part of a reset: the next measurement must not bring it back */
	conf_set(etc("keystone.conf"), "turn_to_wall", "0");
	memset(corner_v, 0, sizeof(corner_v));
	areas[AREA_KEYSTONE].enter(&areas[AREA_KEYSTONE]);
	snprintf(r->text, sizeof(r->text), "Done");
}

static void keystone_enter(struct area *a)
{
	struct row *z = r_zoom, *m = r_mode;
	static const char *const word[] = { "front", "rear", "ceiling", "rear-ceiling" };
	static const char *const label[] = { "Front", "Rear", "Ceiling", "Rear ceiling" };
	char cur[24] = "front", turn[16];

	(void)a;
	features();
	after_move_load();
	r_auto->hidden = !have_accel;
	r_measure->hidden = !have_accel;
	r_turn->hidden = !have_accel;	/* the automatic needs the sensor's tilt to be run at all */
	r_turn->val = conf_get(etc("keystone.conf"), "turn_to_wall", turn, sizeof(turn)) ?
		      clampi((int)lround(atof(turn)), r_turn->min, r_turn->max) : 0;	/* the page works in whole degrees */
	r_corners->hidden = !warp("zoom");
	z->hidden = m->hidden = r_corners->hidden;
	z->val = clampi(num_after(reply, "ok zoom ", 100), z->min, z->max);
	if (m->n == 0)
		for (int i = 0; i < 4; i++)
			add_opt(m, word[i], label[i]);
	warp("mode");
	sscanf(reply, "ok mode %23s", cur);
	m->val = opt_find(m, cur) < 0 ? 0 : opt_find(m, cur);
	corner_load();
}

/* the eight values as h713-warp keeps them in warp.conf (it rewrites the file at every change) */
void corner_load(void)
{
	char v[16];

	for (int c = 0; c < 4; c++)
		for (int x = 0; x < 2; x++) {
			char key[8];

			snprintf(key, sizeof(key), "%s_%c", corner_name[c], x ? 'y' : 'x');
			corner_v[c][x] = conf_get(etc("warp.conf"), key, v, sizeof(v)) ? atoi(v) : 0;
		}
}

bool corner_move(int c, int dx, int dy, char *shown, size_t n)
{
	/* the arrow is the way the corner goes on the wall; the warp's numbers count inward (0..1000 per mille) */
	int step[2] = { (c & 1 ? -dx : dx) * 10, (c & 2 ? -dy : dy) * 10 };
	bool ok = true;

	for (int a = 0; a < 2; a++) {
		char key[8];

		if (!step[a])
			continue;
		ok &= warp("keystone nudge %s %c %d", corner_name[c], a ? 'y' : 'x', step[a]);
		snprintf(key, sizeof(key), "%s_%c", corner_name[c], a ? 'y' : 'x');
		if (ok && strstr(reply, key))
			corner_v[c][a] = num_after(reply, " = ", corner_v[c][a]);
	}
	snprintf(shown, n, "%d, %d", corner_v[c][0], corner_v[c][1]);
	return ok;
}

void corner_mask(int c)
{
	if (c < 0)
		warp("test off");
	else
		warp("test mask %s", corner_name[c]);
}

/* --- Sound --------------------------------------------------------------------------------------------------- */

static void volume_apply(struct row *r, int dir)
{
	int v = clampi(r->val + dir * r->step, r->min, r->max);

	if (v != r->val && tv("volume %d", v))
		r->val = v;
}

static void mute_apply(struct row *r, int dir)
{
	r->val = dir ? dir > 0 : !r->val;
	tv("mute %s", r->val ? "on" : "off");
	if (tv("mute"))
		r->val = !strncmp(reply, "ok mute on", 10);
}

static void sound_enter(struct area *a)
{
	tv("volume");
	a->row[0].val = clampi(num_after(reply, "ok volume ", 50), 0, 100);
	a->row[0].hidden = a->row[1].hidden = !strncmp(reply, "error", 5);
	tv("mute");
	a->row[1].val = !strncmp(reply, "ok mute on", 10);
}

/* the keys h713-keys would act on - it sees nothing while the page holds the remote */
bool rows_hotkey(int key)
{
	char v[16];
	int step = 5, cur, vol;

	if (key == KE_VOL_UP || key == KE_VOL_DOWN) {
		if (conf_get(etc("keys.conf"), "volume_step", v, sizeof(v)))
			step = clampi(atoi(v), 1, 20);
		tv("volume");
		cur = num_after(reply, "ok volume ", 50);
		vol = clampi(cur + (key == KE_VOL_UP ? step : -step), 0, 100);
		tv("volume %d", vol);
		tv("mute off");		/* both lift a mute: the owner's choice of 11.10.2026 */
	} else if (key == KE_MUTE) {
		tv("mute");
		tv("mute %s", strncmp(reply, "ok mute on", 10) ? "on" : "off");
	} else if (key == KE_FOCUS_UP || key == KE_FOCUS_DOWN) {
		if (r_focus && !r_focus->hidden)
			r_focus->apply(r_focus, key == KE_FOCUS_UP ? 1 : -1);
		return false;
	} else {
		return false;
	}
	if (active != AREA_SOUND)
		return false;
	sound_enter(&areas[AREA_SOUND]);
	return true;
}

/* --- Focus --------------------------------------------------------------------------------------------------- */

static void autofocus_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-autofocus", "-q", "run", NULL };

	(void)dir;
	job_start(r, argv, "Focusing...", "Done", "No sharp point found");
}

static void focus_start(void)
{
	char n[16], v[16] = "20", word[8];
	const char *argv[] = { "h713-focus", word, n, NULL };
	int steps = 20;

	if (job.pid > 0 || !focus_pending)
		return;
	if (conf_get(etc("keys.conf"), "focus_steps", v, sizeof(v)))
		steps = clampi(atoi(v), 1, 100);
	snprintf(word, sizeof(word), "%s", focus_pending > 0 ? "up" : "down");
	snprintf(n, sizeof(n), "%d", clampi(abs(focus_pending) * steps, 1, 100));
	focus_pending = 0;
	job.pid = spawn(argv);
	job.row = r_focus;
	job.ok = job.bad = "< >";
}

static void focus_by_hand(struct row *r, int dir)
{
	(void)r;
	if (job.pid > 0 && job.row != r_focus)
		return;			/* the autofocus has the motor: a press now would run when it is over */
	focus_pending += dir;
	focus_start();
}

static void focus_enter(struct area *a)
{
	features();
	after_move_load();
	a->row[0].hidden = !(have_cam && have_motor);
	a->row[1].hidden = !(have_accel && have_cam && have_motor);
	a->row[2].hidden = !have_motor;
}

/* --- Input --------------------------------------------------------------------------------------------------- */

/*
 * What the projector shows when it has started: h713-keys reads `on_start` once, at the start of the box. The options are the
 * launcher, the HDMI input, every mode - a launcher.d entry that names a `unit`: Kodi, and Browser or Desktop with no change here - and
 * the one that ran last. A mode is named by its file (20-kodi.conf: kodi), as h713-keys names it.
 *
 * There is no "Source" row any more (Marco, 17.10.2026): which of the two the wall shows is not a thing to choose - a program that runs
 * is on the wall, with none it is the HDMI input. `h713-tv ctl source` stays a tool for tests and the web page.
 */
struct mode {
	char id[24], label[24], unit[64];
};

static char onstart_note[MAXOPT][128];

/* the modes in file-name order, at most `max`; how many */
static int modes_read(struct mode *m, int max)
{
	struct dirent **names;
	int n = scandir(etc("launcher.d"), &names, NULL, alphasort), k = 0;

	for (int i = 0; i < n; i++) {
		const char *f = names[i]->d_name;
		size_t len = strlen(f), digits = strspn(f, "0123456789");
		const char *id = digits && f[digits] == '-' ? f + digits + 1 : f;	/* "20-kodi.conf" is "kodi" */
		char file[300];

		if (len > 5 && !strcmp(f + len - 5, ".conf") && k < max) {
			snprintf(file, sizeof(file), "%s/%s", etc("launcher.d"), f);
			if (conf_get(file, "unit", m[k].unit, sizeof(m[k].unit)) && m[k].unit[0] &&
			    conf_get(file, "label", m[k].label, sizeof(m[k].label)) && m[k].label[0]) {
				snprintf(m[k].id, sizeof(m[k].id), "%.*s", (int)(len - 5 - (size_t)(id - f)), id);
				k++;
			}
		}
		free(names[i]);
	}
	if (n >= 0)
		free(names);
	return k;
}

static void onstart_apply(struct row *r, int dir)
{
	char v[24];

	(void)dir;
	conf_set(etc("keys.conf"), "on_start", r->arg[r->val]);	/* h713-keys reads it at the next start */
	if (conf_get(etc("keys.conf"), "on_start", v, sizeof(v)) && opt_find(r, v) >= 0)
		r->val = opt_find(r, v);	/* what the file holds, not what was asked */
}

static void input_enter(struct area *a)
{
	struct row *st = &a->row[0], *now = &a->row[1];
	struct mode m[MAXOPT - 3];
	const char *name = NULL;
	char v[24] = "";
	bool client;
	int n = modes_read(m, MAXOPT - 3);

	if (!st->n) {
		add_opt(st, "launcher", "Launcher");
		add_opt(st, "hdmi", "HDMI input");
		for (int i = 0; i < n; i++)
			add_opt(st, m[i].id, m[i].label);
		add_opt(st, "last", "Last used");
		for (int i = 0; i < st->n; i++) {
			if (!strcmp(st->arg[i], "launcher"))
				st->opt_note[i] = "Launcher: when the projector has started, the launcher is on the wall, like the home screen of a phone.";
			else if (!strcmp(st->arg[i], "hdmi"))
				st->opt_note[i] = "HDMI input: the HDMI picture, as soon as there is one.";
			else if (!strcmp(st->arg[i], "last"))
				st->opt_note[i] = "Last used: what ran when the projector was switched off comes back, the HDMI input or a program.";
			else {
				snprintf(onstart_note[i], sizeof(onstart_note[i]), "%s: %s opens by itself when the projector has started.",
					 st->opt[i], st->opt[i]);
				st->opt_note[i] = onstart_note[i];
			}
		}
	}
	conf_get(etc("keys.conf"), "on_start", v, sizeof(v));	/* not in the file: the launcher, h713-keys' default */
	st->val = opt_find(st, v) < 0 ? 0 : opt_find(st, v);
	st->hidden = access(etc("launcher.d"), F_OK) != 0;	/* no launcher in this image */
	now->hidden = !tv("source");
	client = strstr(reply, "Wayland client") != NULL;	/* the next question overwrites the reply */
	for (int i = 0; i < n && !name; i++) {
		const char *argv[] = { "systemctl", "is-active", "--quiet", m[i].unit, NULL };
		char o[64];

		if (run(argv, o, sizeof(o), 3000) == 0)
			name = m[i].label;			/* the mode that runs: its own name, Browser is not Kodi */
	}
	/* the HDMI input with nothing to show: h713-osd's page "No signal on HDMI" is on the wall (h713-tv's status says so: the line
	 * "nosignal        page: ...") - no mode runs, and the wall is not "the HDMI picture" */
	if (!name && !client && !now->hidden && tv("status brief") && strstr(reply, "\nnosignal        page"))
		name = "No HDMI signal";
	snprintf(now->text, sizeof(now->text), "%s", name ? name : client ? "Kodi" : "HDMI picture");
}

/* --- Power --------------------------------------------------------------------------------------------------- */

static void power_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-power", "set", "default", r->arg[r->val], NULL };
	char o[256];

	(void)dir;
	run(argv, o, sizeof(o), 15000);
	if (conf_get(etc("power.conf"), "default", o, sizeof(o)) && opt_find(r, o) >= 0)
		r->val = opt_find(r, o);	/* what h713-power wrote, not what was asked */
}

static void remote_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-power", "set", "remote", NULL, NULL };
	char o[256];

	r->val = dir ? dir > 0 : !r->val;
	argv[3] = r->val ? "on" : "off";
	run(argv, o, sizeof(o), 15000);
	if (conf_get(etc("power.conf"), "remote", o, sizeof(o)))
		r->val = strcmp(o, "off") != 0;
}

static void power_enter(struct area *a)
{
	const char *argv[] = { "h713-power", "status", NULL };
	struct row *k = &a->row[0], *rem = &a->row[1];
	char v[24] = "poweroff";

	static bool asked;			/* whether a standby can happen does not change while the box runs */

	if (!k->n)
		add_opt(k, "poweroff", "Power off");
	if (!asked) {
		standby_ok = run(argv, out, sizeof(out), 8000) == 0 && strstr(out, "offered in the countdown");
		asked = true;
	}
	if (standby_ok && k->n == 1)
		add_opt(k, "standby", "Standby");
	if (!conf_get(etc("power.conf"), "default", v, sizeof(v)))
		conf_get(etc("power.conf"), "short", v, sizeof(v));
	k->val = opt_find(k, v) < 0 ? 0 : opt_find(k, v);
	conf_get(etc("power.conf"), "remote", v, sizeof(v));
	rem->val = strcmp(v, "off") != 0;
}

/* --- Projector: the lamp's modes, where the board has them (the L018: lamp and fan together, h713-lamp) ------- */

/*
 * The area is there only on a board whose board manager owns the lamp: kernel 0332 creates lamp_mode there. That is looked
 * up in sysfs once at the start - asking h713-lamp would cost a Python start on every board. Reading and setting go through
 * h713-lamp, like every row through its tool. Fan and temperature are shown, never set; they are read again every 5 s while
 * the area is open, so the fan is seen to follow the lamp.
 */
static struct row *r_lamp, *r_fan, *r_temp;
static char lamp_note[160];
static double lamp_at;

static bool lamp_board(void)
{
	const char *sys = getenv("H713_SETTINGS_SYS");
	char pat[256];
	glob_t g;
	bool there;

	snprintf(pat, sizeof(pat), "%s/bus/platform/drivers/hy310-board-mgr/*/lamp_mode", sys && *sys ? sys : "/sys");
	there = glob(pat, 0, NULL, &g) == 0 && g.gl_pathc > 0;
	globfree(&g);
	return there;
}

static const char *lamp_label(const char *mode)
{
	return !strcmp(mode, "low") ? "Low" : !strcmp(mode, "std") ? "Standard" : !strcmp(mode, "high") ? "High" : NULL;
}

/* "mode     std" -> "std": the value after the tool's label column */
static bool lamp_field(const char *line, const char *key, char *v, size_t n)
{
	size_t k = strlen(key);

	if (strncmp(line, key, k) || line[k] != ' ')
		return false;
	line += k + strspn(line + k, " ");
	snprintf(v, n, "%s", line);
	return true;
}

/* the sentence of each mode on the wall; one of a mode this page does not know: none */
static const char *lamp_sentence(const char *mode)
{
	return !strcmp(mode, "low") ? "Low: darker, and the fan is quieter." :
	       !strcmp(mode, "std") ? "Standard: the projector's usual brightness." :
	       !strcmp(mode, "high") ? "High: brighter, and the fan is louder." : NULL;
}

static void lamp_options(const char *modes)
{
	static const char *const order[] = { "low", "std", "high" };
	char list[160], key[40], *save = NULL, *w;

	/* Low, Standard, High in that order, then what else the board offers, in its own order */
	snprintf(list, sizeof(list), " %s ", modes);
	for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
		snprintf(key, sizeof(key), " %s ", order[i]);
		if (strstr(list, key))
			add_opt(r_lamp, order[i], lamp_label(order[i]));
	}
	snprintf(list, sizeof(list), "%s", modes);
	for (w = strtok_r(list, " ", &save); w; w = strtok_r(NULL, " ", &save))
		if (!lamp_label(w)) {
			title(w, key, sizeof(key));
			add_opt(r_lamp, w, key);
		}
}

static void lamp_enter(struct area *a)
{
	const char *argv[] = { "h713-lamp", "status", NULL };
	char mode[24] = "", modes[128] = "", thermal[80] = "", fan[48] = "", ntc[48] = "", *save = NULL, *line;
	bool hot;
	size_t k;

	(void)a;
	lamp_at = now_s() + 5.0;
	snprintf(r_fan->text, sizeof(r_fan->text), "-");
	snprintf(r_temp->text, sizeof(r_temp->text), "-");
	if (run(argv, out, sizeof(out), 5000) != 0) {
		r_lamp->hidden = true;		/* the tool could not say what the lamp is at: nothing is guessed */
		return;
	}
	for (line = strtok_r(out, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		(void)(lamp_field(line, "mode", mode, sizeof(mode)) || lamp_field(line, "modes", modes, sizeof(modes)) ||
		       lamp_field(line, "thermal", thermal, sizeof(thermal)) || lamp_field(line, "fan", fan, sizeof(fan)) ||
		       lamp_field(line, "ntc", ntc, sizeof(ntc)));
	if (!r_lamp->n)
		lamp_options(modes);
	r_lamp->hidden = !r_lamp->n;
	r_lamp->val = opt_find(r_lamp, mode) < 0 ? 0 : opt_find(r_lamp, mode);

	/*
	 * The board manager holds the lamp dimmed while the box is hot: the row says so instead of the mode's sentence, and a
	 * mode chosen meanwhile is kept by the driver and comes back when it has cooled down.
	 */
	hot = !strncmp(thermal, "on", 2);
	snprintf(lamp_note, sizeof(lamp_note), "The projector is hot: the lamp is dimmed until it has cooled down. Then %s comes back.",
		 r_lamp->n ? r_lamp->opt[r_lamp->val] : mode);
	r_lamp->note = hot ? lamp_note : NULL;
	for (int i = 0; i < r_lamp->n; i++)
		r_lamp->opt_note[i] = hot ? NULL : lamp_sentence(r_lamp->arg[i]);

	if (fan[0])
		snprintf(r_fan->text, sizeof(r_fan->text), "%.40s", fan);
	k = strlen(ntc);
	if (k > 2 && !strcmp(ntc + k - 2, " C"))	/* "21.4 C" from the tool, with its degree sign on the wall */
		snprintf(r_temp->text, sizeof(r_temp->text), "%.*s \u00b0C", (int)(k - 2), ntc);
	else if (k)
		snprintf(r_temp->text, sizeof(r_temp->text), "%.40s", ntc);
}

static void lamp_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-lamp", "set", r->arg[r->val], NULL };
	char o[256];

	(void)dir;
	run(argv, o, sizeof(o), 15000);
	lamp_enter(NULL);			/* what h713-lamp holds now, not what was asked */
}

/* --- Wi-Fi: shown, not changed (a password needs a keyboard; wifi.env holds one network) -------------------- */

static double wifi_at;

static void wifi_enter(struct area *a)
{
	const char *iw[] = { "iw", "dev", "wlan0", "link", NULL }, *ip[] = { "ip", "-4", "-brief", "addr", "show", "dev", "wlan0", NULL };
	char mode[16] = "ap", ssid[40] = "-", *p;
	struct row *rm = &a->row[0], *rn = &a->row[1], *rs = &a->row[2], *ra = &a->row[3];

	conf_get(etc("wifi.env"), "mode", mode, sizeof(mode));	/* the password is never read */
	snprintf(rm->text, sizeof(rm->text), "%s", !strcmp(mode, "sta") ? "Client" : !strcmp(mode, "off") ? "Off" : "Access point");
	snprintf(rn->text, sizeof(rn->text), "-");
	snprintf(rs->text, sizeof(rs->text), "-");
	if (!strcmp(mode, "sta") && run(iw, out, sizeof(out), 4000) == 0 && (p = strstr(out, "SSID: "))) {
		int dbm;

		snprintf(rn->text, sizeof(rn->text), "%.*s", (int)strcspn(p + 6, "\n"), p + 6);
		if ((p = strstr(out, "signal: ")) && sscanf(p + 8, "%d", &dbm) == 1)
			snprintf(rs->text, sizeof(rs->text), "%d dBm, %s", dbm,
				 dbm >= -55 ? "excellent" : dbm >= -67 ? "good" : dbm >= -75 ? "fair" : "weak");
	} else if (!strcmp(mode, "sta")) {
		snprintf(rn->text, sizeof(rn->text), "Not connected");
	} else {
		conf_get(etc("wifi.env"), "ssid", ssid, sizeof(ssid));
		snprintf(rn->text, sizeof(rn->text), "%s", ssid);
	}
	snprintf(ra->text, sizeof(ra->text), "-");
	if (run(ip, out, sizeof(out), 4000) == 0 && (p = strstr(out, "UP")))
		sscanf(p + 2, " %39[^/ \n]", ra->text);
	wifi_at = now_s() + 5.0;
}

/* --- Bluetooth: look for, pair, connect and forget devices (h713-bt, over bluez) ------------------------------ */

/*
 * What the controller and bluez say is fetched by one `h713-bt snapshot` that runs beside the page: status, the devices found, the
 * devices paired. It takes a second or more (bluetoothctl is slow while the radio scans) and the page must keep answering keys, so
 * rows_tick() collects it when it ends. The first time the area shows "Loading..."; after that (a job ended, the area is entered again)
 * what was read last stays on the page until the new answer replaces it.
 */
static struct { pid_t pid; int fd; char buf[4096]; size_t len; double deadline; } bt_snap = { .fd = -1 };
static bool bt_have;			/* a snapshot has been read at least once */
static char bt_keep[48];		/* the word a job ended with on the status row: it stays over the next snapshot */

static void bt_snap_stop(void)
{
	if (bt_snap.pid > 0) {
		kill(-bt_snap.pid, SIGKILL);	/* its own process group: h713-bt and the bluetoothctl it started */
		waitpid(bt_snap.pid, NULL, 0);
	}
	if (bt_snap.fd >= 0)
		close(bt_snap.fd);
	bt_snap.pid = 0;
	bt_snap.fd = -1;
}

/* S cut to at most MAX bytes without leaving half of a multi-byte character (a name like "Müllers Telefon") */
static void utf8_clip(char *s, size_t max)
{
	if (strlen(s) <= max)
		return;
	while (max > 0 && ((unsigned char)s[max] & 0xC0) == 0x80)
		max--;
	s[max] = '\0';
}

/* one line of the snapshot ("MAC <TAB> connected <TAB> name") as an option of a choice; a connected one says so */
static void bt_add(struct row *r, bool *connected, const char *line)
{
	char mac[24], name[48], label[24];
	int on;

	if (r->n >= MAXOPT || sscanf(line, "%23[^\t]\t%d\t%47[^\n]", mac, &on, name) != 3)
		return;
	utf8_clip(name, on ? 16 : 23);
	snprintf(label, sizeof(label), on ? "%s (on)" : "%s", name);
	if (connected)
		connected[r->n] = on != 0;
	add_opt(r, mac, label);
}

bool rows_hold;

/* the snapshot read (text, what it printed), or none (text NULL: it did not answer in time, or could not be started) */
static void bt_snap_apply(char *text)
{
	bool ctrl = false, on = false;
	struct row *into = NULL;
	char *save = NULL, *line;

	if (!text && bt_have) {			/* no answer in time: what was read last stays on the page, the status says so */
		snprintf(r_btstatus->text, sizeof(r_btstatus->text), "No answer");
		bt_keep[0] = '\0';
		return;
	}
	r_btfound->n = r_btpaired->n = r_btforget->n = 0;
	r_btname->text[0] = '\0';
	for (line = text ? strtok_r(text, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
		if (!strcmp(line, "controller yes"))
			ctrl = true;
		else if (!strncmp(line, "name ", 5))
			snprintf(r_btname->text, sizeof(r_btname->text), "%s", line + 5);	/* what other devices call this one: read only */
		else if (!strcmp(line, "powered yes"))
			on = true;
		else if (!strcmp(line, "found") || !strcmp(line, "paired")) {
			into = line[0] == 'f' ? r_btfound : r_btpaired;
			into->n = 0;
			into->val = 0;
			add_opt(into, "", "Choose...");	/* the row stands on this: choosing the first device is then a change, and a change is what acts */
			if (into == r_btpaired)
				bt_on[0] = false;
		} else if (into)
			bt_add(into, into == r_btpaired ? bt_on : NULL, line);
	}
	if (r_btfound->n == 1)
		r_btfound->n = 0;		/* only the placeholder: no devices */
	if (r_btpaired->n == 1)
		r_btpaired->n = 0;
	memcpy(r_btforget->opt, r_btpaired->opt, sizeof(r_btforget->opt));
	memcpy(r_btforget->arg, r_btpaired->arg, sizeof(r_btforget->arg));
	r_btforget->n = r_btpaired->n;
	r_btforget->val = 0;
	r_btpower->val = on;
	r_btpower->hidden = !ctrl;
	r_btname->hidden = !ctrl || !r_btname->text[0];
	r_btadd->hidden = !ctrl || !on;
	r_btfound->hidden = !r_btfound->n;
	r_btpaired->hidden = !r_btpaired->n;
	r_btforget->hidden = !r_btpaired->n;
	snprintf(r_btstatus->text, sizeof(r_btstatus->text), "%s",
		 bt_keep[0] ? bt_keep : !text ? "No answer" : !ctrl ? "No controller" : !on ? "Off" : "On");
	bt_keep[0] = '\0';
	bt_have = true;
}

/* start reading the controller and the lists; the answer comes through rows_tick() */
static void bt_load(void)
{
	const char *argv[] = { "h713-bt", "snapshot", NULL };

	bt_snap_stop();
	bt_snap.len = 0;
	bt_snap.buf[0] = '\0';
	bt_snap.pid = spawn_out(argv, &bt_snap.fd);
	if (bt_snap.pid <= 0) {
		bt_snap.pid = 0;
		bt_snap_apply(NULL);
		return;
	}
	bt_snap.deadline = now_s() + (getenv("H713_SETTINGS_BT_WAIT") ? atof(getenv("H713_SETTINGS_BT_WAIT")) : 30);	/* snapshot's own calls may take 10 s each */
	if (!bt_have) {
		r_btpower->hidden = r_btname->hidden = r_btadd->hidden = r_btfound->hidden = r_btpaired->hidden = r_btforget->hidden = true;
		snprintf(r_btstatus->text, sizeof(r_btstatus->text), "Loading...");
	}
}

/* called from rows_tick(): take what the snapshot printed so far; at its end (or when it takes too long) show it */
static void bt_snap_poll(bool *changed)
{
	bool end = false, got_eof = false;

	if (bt_snap.pid <= 0)
		return;
	for (;;) {
		ssize_t got = read(bt_snap.fd, bt_snap.buf + bt_snap.len, sizeof(bt_snap.buf) - bt_snap.len - 1);

		if (got > 0) {
			bt_snap.len += (size_t)got;
			bt_snap.buf[bt_snap.len] = '\0';
			if (bt_snap.len + 1 < sizeof(bt_snap.buf))
				continue;
			end = true;		/* more than the list holds: show what fits */
		} else if (got == 0) {
			end = got_eof = true;
		} else if (errno != EAGAIN && errno != EINTR) {
			end = true;
		}
		break;
	}
	if (rows_hold)
		return;			/* a list of devices is open: its options stay what the user sees, the reading is shown once it is closed */
	if (end) {
		int status = 0;
		bool whole = got_eof;

		if (waitpid(bt_snap.pid, &status, WNOHANG) != bt_snap.pid) {	/* still running (the list did not fit, or the pipe broke): do not wait for it */
			kill(-bt_snap.pid, SIGKILL);
			waitpid(bt_snap.pid, &status, 0);
			whole = false;
		}
		bt_snap.pid = 0;
		bt_snap_apply(whole ? (WIFEXITED(status) && WEXITSTATUS(status) == 0 ? bt_snap.buf : NULL) : bt_snap.len ? bt_snap.buf : NULL);
		bt_snap_stop();
		*changed = true;
	} else if (now_s() > bt_snap.deadline) {
		bt_snap_stop();
		bt_snap_apply(NULL);
		*changed = true;
	}
}

static void bt_enter(struct area *a)
{
	(void)a;
	bt_load();
}

static void bt_power_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-bt", "power", NULL, NULL };

	r->val = dir ? dir > 0 : !r->val;
	argv[2] = r->val ? "on" : "off";
	/* a job on the status row: its word shows while the controller switches, and the snapshot that follows says what it did */
	if (!job_start(r_btstatus, argv, r->val ? "Turning on..." : "Turning off...", "", "Failed"))
		bt_load();
}

static void bt_scan_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-bt", "scan", "12", NULL };

	(void)dir;
	job_start(r, argv, "Looking...", "Done", "Failed");
}

static void bt_pair_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-bt", "pair", r->arg[r->val], NULL };

	(void)dir;
	if (r->n && r->arg[r->val][0])
		job_start(r_btstatus, argv, "Pairing...", "Paired", "Pairing failed");
}

static void bt_connect_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-bt", bt_on[r->val] ? "disconnect" : "connect", r->arg[r->val], NULL };

	(void)dir;
	if (r->n && r->arg[r->val][0])
		job_start(r_btstatus, argv, bt_on[r->val] ? "Disconnecting..." : "Connecting...", "Done", "Failed");
}

static void bt_forget_apply(struct row *r, int dir)
{
	const char *argv[] = { "h713-bt", "forget", r->arg[r->val], NULL };

	(void)dir;
	if (r->n && r->arg[r->val][0])
		job_start(r_btstatus, argv, "Forgetting...", "Forgotten", "Failed");
}

/* a job on the page's Bluetooth rows ended: the lists changed with it, the word it ended with stays on its row */
static void bt_job_done(struct row *r, int code)
{
	/* h713-bt pair: exit 3 is paired, not connected; any other word the job left on the status row stays over the next snapshot */
	snprintf(bt_keep, sizeof(bt_keep), "%.47s", r != r_btstatus ? "" : code == 3 ? "Paired, not connected" : r->text);
	bt_load();
}

/* --- the page's timers: jobs that ended, the save when the hand has rested, the Wi-Fi line ------------------ */

void rows_enter(int i)
{
	/*
	 * What an action said after it ran ("Done", "Failed") belongs to that visit of its area: leaving the area clears it
	 * (Marco 18.10.2026: "Reset done" was still there after a change of area). A job that still runs keeps its line; one
	 * that ends while its area is not open shows its result on the next visit, once.
	 */
	if (active >= 0 && active != i)
		for (int k = 0; k < areas[active].n; k++) {
			struct row *r = &areas[active].row[k];

			if (r->kind == R_ACTION && !(job.pid > 0 && job.row == r))
				r->text[0] = 0;
		}
	active = i;
	if (areas[i].enter)
		areas[i].enter(&areas[i]);
}

int rows_wake_ms(void)
{
	double next = 0, t = now_s();

	if (job.pid > 0)
		next = t + 0.2;
	if (bt_snap.pid > 0 && (!next || t + 0.1 < next))
		next = t + 0.1;
	if (save_at && (!next || save_at < next))
		next = save_at;
	if (active == AREA_WIFI && wifi_at && (!next || wifi_at < next))
		next = wifi_at;
	if (active >= 0 && active == area_lamp && lamp_at && (!next || lamp_at < next))
		next = lamp_at;
	return next ? (int)((next > t ? next - t : 0) * 1000) + 1 : -1;
}

void rows_tick(bool *changed)
{
	int status;

	bt_snap_poll(changed);

	if (job.pid > 0 && waitpid(job.pid, &status, WNOHANG) == job.pid) {
		bool good = WIFEXITED(status) && WEXITSTATUS(status) == 0;

		snprintf(job.row->text, sizeof(job.row->text), "%s", good ? job.ok : job.bad);
		if (r_btstatus && (job.row == r_btstatus || job.row == r_btadd))
			bt_job_done(job.row, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
		if (!good && job.row == r_turn)
			fprintf(stderr, "h713-settings: Turn to wall: h713-keystone once --apply did not succeed\n");
		job.pid = 0;
		*changed = true;
		focus_start();
		turn_start();		/* a press that came while the run was under way: the last value */
	}
	if (save_at && now_s() >= save_at)
		picture_save();
	if (active == AREA_WIFI && wifi_at && now_s() >= wifi_at) {
		wifi_enter(&areas[AREA_WIFI]);
		*changed = true;
	}
	if (active >= 0 && active == area_lamp && lamp_at && now_s() >= lamp_at) {
		lamp_enter(&areas[area_lamp]);
		*changed = true;
	}
}

/* --- the tables ---------------------------------------------------------------------------------------------- */

static struct row *slider(struct area *a, const char *label, const char *tag, int step, void (*apply)(struct row *, int))
{
	struct row *r = new_row(a, label, R_SLIDER);

	r->tag = tag;
	r->step = step;
	r->max = 100;
	r->apply = apply;
	r->over = apply != volume_apply;	/* the volume is not judged on the picture */
	return r;
}

static struct row *info(struct area *a, const char *label)
{
	struct row *r = new_row(a, label, R_INFO);

	snprintf(r->text, sizeof(r->text), "-");
	return r;
}

void rows_init(void)
{
	struct area *a;
	struct row *r;

	nareas = 0;
	a = &areas[nareas++];
	a->name = "Picture", a->icon = "pic", a->enter = picture_enter;
	slider(a, "Brightness", "brightness", 5, slider_apply);
	slider(a, "Contrast", "contrast", 5, slider_apply);
	slider(a, "Colour", "saturation", 5, slider_apply);
	slider(a, "Tint", "hue", 5, slider_apply);
	slider(a, "Sharpness", "sharpness", 5, slider_apply);
	gamma_row(a);
	r_preset = r = new_row(a, "Picture mode", R_CHOICE);
	r->apply = preset_apply, r->more = true;
	r_aspect = r = new_row(a, "Aspect ratio", R_CHOICE);
	r->apply = aspect_apply, r->more = true;
	r = new_row(a, "Reset picture", R_ACTION);
	r->apply = picture_reset;

	a = &areas[nareas++];
	a->name = "White balance", a->icon = "pic", a->enter = wb_enter;
	ctemp_row(a);
	r_wb_warm = r = slider(a, "Warm - Cool", "wb_warm", 2, wb_slider_apply);
	r->min = -50, r->max = 50;
	r->note = "Left: warmer, less blue. Right: cooler, less red. Judged on the picture.";
	r_wb_tint = r = slider(a, "Green - Magenta", "wb_tint", 2, wb_slider_apply);
	r->min = -50, r->max = 50;
	r->note = "Left: greener. Right: more magenta. Judged on the picture.";
	r_wb_reset = r = new_row(a, "Reset", R_ACTION);
	r->apply = wb_reset;
	r_wb_gone = r = info(a, "White balance");
	snprintf(r->text, sizeof(r->text), "Not available");
	r->hidden = true;

	if (colour_area()) {
		a = &areas[nareas++];
		a->name = "Colour", a->icon = "pic", a->enter = cm_enter;
		r_cm_prim = r = new_row(a, "Primary colour", R_CHOICE);
		r->apply = cm_prim_apply, r->more = true;
		add_opt(r, "red", "Red");
		add_opt(r, "yellow", "Yellow");
		add_opt(r, "green", "Green");
		add_opt(r, "cyan", "Cyan");
		add_opt(r, "blue", "Blue");
		add_opt(r, "purple", "Purple");
		r->val = 1;				/* Yellow: the one that is judged most often */
		r_cm_hue = r = slider(a, "Hue", "hue", 5, cm_slider_apply);
		r->min = -100, r->max = 100;
		r->note = "Turns this colour towards its neighbour on one side or the other. Other colours and white stay.";
		r_cm_sat = r = slider(a, "Saturation", "sat", 5, cm_slider_apply);
		r->min = -100, r->max = 100;
		r->note = "Makes this colour paler or stronger. Other colours and white stay.";
		r = new_row(a, "Reset", R_ACTION);
		r->apply = cm_reset;
		r_cm_gone = r = info(a, "Colour");
		snprintf(r->text, sizeof(r->text), "Not available");
		r->hidden = true;
	}

	a = &areas[nareas++];
	a->name = "Keystone", a->icon = "trap", a->enter = keystone_enter;
	area_keystone = nareas - 1;
	r_auto = r = new_row(a, "Auto keystone", R_SWITCH);
	r->apply = auto_apply;
	r->note = "Corrects the picture once after the projector has been moved.";
	r_measure = r = new_row(a, "Measure again now", R_ACTION);
	r->apply = measure_apply, r->more = true;
	r_turn = r = slider(a, "Turn to wall", "turn", 1, turn_apply);
	r->min = -TURN_MAX, r->max = TURN_MAX;
	r->note = "Right if the right side of the picture is higher, Left if the left side is. The picture follows at once and the corners set by hand are replaced.";
	r->hint = "Left/Right: the side that is higher    Up/Down next slider    OK or Back done";
	r_corners = r = new_row(a, "Adjust corners by hand", R_CORNERS);
	r->more = true;
	r_zoom = r = slider(a, "Zoom", "zoom", 5, zoom_apply);
	r->min = 50;
	r_mode = r = new_row(a, "Projection", R_CHOICE);
	r->apply = mode_apply, r->more = true;
	r = new_row(a, "Reset keystone", R_ACTION);
	r->apply = keystone_reset;

	if (lamp_board()) {			/* the L018: lamp and fan together (kernel 0332, h713-lamp) */
		a = &areas[nareas++];
		a->name = "Projector", a->icon = "lamp", a->enter = lamp_enter;
		area_lamp = nareas - 1;
		r_lamp = r = new_row(a, "Lamp", R_CHOICE);
		r->apply = lamp_apply, r->more = true;
		r_fan = info(a, "Fan");
		r_temp = info(a, "Temperature");
	}

	a = &areas[nareas++];
	a->name = "Sound", a->icon = "speaker", a->enter = sound_enter;
	area_sound = nareas - 1;
	slider(a, "Volume", NULL, 5, volume_apply);
	r = new_row(a, "Mute", R_SWITCH);
	r->apply = mute_apply;

	a = &areas[nareas++];
	a->name = "Focus", a->icon = "focus", a->enter = focus_enter;
	r = new_row(a, "Autofocus now", R_ACTION);
	r->apply = autofocus_apply, r->more = true;
	r_afterfocus = r = new_row(a, "Autofocus after a move", R_SWITCH);
	r->apply = afterfocus_apply;
	r->note = "Needs Auto keystone: it runs after the keystone has been corrected.";
	r_focus = r = new_row(a, "Focus by hand", R_STEPPER);
	r->apply = focus_by_hand;
	snprintf(r->text, sizeof(r->text), "< >");

	a = &areas[nareas++];
	a->name = "Input", a->icon = "hdmi", a->enter = input_enter;
	r = new_row(a, "On start", R_CHOICE);
	r->apply = onstart_apply, r->more = true;		/* the options and their sentences: input_enter, from launcher.d */
	info(a, "On the wall now");

	a = &areas[nareas++];
	a->name = "Power", a->icon = "power", a->enter = power_enter;
	r = new_row(a, "Power key", R_CHOICE);
	r->apply = power_apply, r->more = true;
	r->note = "What a short press of the power key does after its countdown.";
	r = new_row(a, "Remote power key", R_SWITCH);
	r->apply = remote_apply;

	a = &areas[nareas++];
	a->name = "Wi-Fi", a->icon = "wifi", a->enter = wifi_enter;
	area_wifi = nareas - 1;
	info(a, "Mode");
	info(a, "Network");
	info(a, "Signal");
	info(a, "Address");
	areas[AREA_WIFI].row[0].note = "Changing the network needs a keyboard: use the web page of the projector.";

	/* Bluetooth: only where h713-bt is in the image; without a controller (Wi-Fi's modules are not loaded) the area says so */
	{
		if (tool_present("h713-bt")) {
			a = &areas[nareas++];
			a->name = "Bluetooth", a->icon = "bt", a->enter = bt_enter;
			r_btpower = r = new_row(a, "Bluetooth", R_SWITCH);
			r->apply = bt_power_apply;
			r_btstatus = info(a, "Status");
			r_btname = info(a, "Visible as");
			r_btadd = r = new_row(a, "Look for devices", R_ACTION);
			r->apply = bt_scan_apply;
			r->note = "Puts a device in pairing mode first, then looks for twelve seconds.";
			r_btfound = r = new_row(a, "Pair a device", R_CHOICE);
			r->apply = bt_pair_apply, r->more = true;
			r->note = "The devices found and not paired yet. A device that shows a passkey to type cannot be paired here.";
			r_btpaired = r = new_row(a, "Paired devices", R_CHOICE);
			r->apply = bt_connect_apply, r->more = true;
			r->note = "Choose one to connect it, or to disconnect it when it is connected (on).";
			r_btforget = r = new_row(a, "Forget a device", R_CHOICE);
			r->apply = bt_forget_apply, r->more = true;
			r->note = "Removes the device and its keys; it has to be paired again.";
		}
	}
}
