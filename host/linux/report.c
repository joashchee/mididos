/* The machine under DOS, told to DOS (report.h).
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#define _GNU_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "report.h"

/* What the configuration gives DOS. A setting it does not name has the core's default, and the last line that names one wins. */
struct given {
	long cycles;                     /* 0: not a fixed number */
	int memory;
	char sbtype[16], oplmode[16], mididevice[16], midiconfig[16], mpu401[16];
	int gus, speaker, lpt;
};

#define N_KEYS 16      /* room for every key HOST.md names (12 now) */
struct report { char key[N_KEYS][12], value[N_KEYS][64]; int n; };

static char *trim(char *s)
{
	while (isspace((unsigned char)*s)) s++;
	char *end = s + strlen(s);
	while (end > s && isspace((unsigned char)end[-1])) *--end = 0;
	return s;
}

static int is_true(const char *v) { return !strcasecmp(v, "true") || !strcasecmp(v, "on") || !strcmp(v, "1"); }

/* "8000" and "fixed 8000" are a speed; "max", "auto" and "auto 3000 limit 20000" are not */
static long fixed_cycles(const char *v)
{
	if (!strncasecmp(v, "fixed", 5)) v = v + 5;
	while (*v == ' ') v++;
	if (!isdigit((unsigned char)*v)) return 0;
	return strtol(v, NULL, 10);
}

static void setting(struct given *g, const char *section, const char *key, const char *v)
{
	if (!strcasecmp(section, "cpu") && !strcasecmp(key, "cycles")) g->cycles = fixed_cycles(v);
	else if (!strcasecmp(section, "dosbox") && !strcasecmp(key, "memsize")) g->memory = atoi(v);
	else if (!strcasecmp(section, "sblaster") && !strcasecmp(key, "sbtype")) snprintf(g->sbtype, sizeof g->sbtype, "%s", v);
	else if (!strcasecmp(section, "sblaster") && !strcasecmp(key, "oplmode")) snprintf(g->oplmode, sizeof g->oplmode, "%s", v);
	else if (!strcasecmp(section, "midi") && !strcasecmp(key, "mididevice")) snprintf(g->mididevice, sizeof g->mididevice, "%s", v);
	else if (!strcasecmp(section, "midi") && !strcasecmp(key, "midiconfig")) snprintf(g->midiconfig, sizeof g->midiconfig, "%s", v);
	else if (!strcasecmp(section, "midi") && !strcasecmp(key, "mpu401")) snprintf(g->mpu401, sizeof g->mpu401, "%s", v);
	else if (!strcasecmp(section, "gus") && !strcasecmp(key, "gus")) g->gus = is_true(v);
	else if (!strcasecmp(section, "speaker") && !strcasecmp(key, "pcspeaker")) g->speaker = is_true(v);
	else if (!strcasecmp(section, "speaker") && !strcasecmp(key, "disney")) g->lpt = is_true(v);
}

/* the section a line "[name]" opens, into `section`; 0 when the line is not one */
static int opens(const char *line, char *section, size_t size)
{
	const char *end = *line == '[' ? strchr(line, ']') : NULL;
	if (!end) return 0;
	snprintf(section, size, "%.*s", (int)(end - line - 1), line + 1);
	return 1;
}

static int read_given(const char *conf, struct given *g)
{
	*g = (struct given){ .memory = 16, .sbtype = "sb16", .oplmode = "auto", .mididevice = "default", .speaker = 1, .lpt = 1 };
	FILE *f = fopen(conf, "r");
	if (!f) return 0;
	char *line = NULL, section[32] = "";
	size_t cap = 0;
	while (getline(&line, &cap, f) >= 0) {
		char *s = trim(line);
		if (*s == '#' || *s == '%' || opens(s, section, sizeof section) || !strcasecmp(section, "autoexec")) continue;
		char *eq = strchr(s, '=');
		if (!eq) continue;
		*eq = 0;
		setting(g, section, trim(s), trim(eq + 1));
	}
	free(line);
	fclose(f);
	return 1;
}

static void say_key(struct report *r, const char *key, const char *fmt, const char *value)
{
	if (r->n >= N_KEYS) return;
	snprintf(r->key[r->n], sizeof r->key[0], "%s", key);
	snprintf(r->value[r->n], sizeof r->value[0], fmt, value);
	r->n++;
}

static void add_to_list(char *list, size_t size, int there, const char *name)
{
	size_t n = strlen(list);
	if (there) snprintf(list + n, size - n, "%s%s", n ? "," : "", name);
}

static int is_r36s(const struct mm_machine *m) { return strcasestr(m->model, "R36S") != NULL; }

void mm_cells(const struct mm_machine *m, unsigned *cols, unsigned *rows)
{
	const int small = !m->device && is_r36s(m);
	*cols = small ? 64 : 80;
	*rows = small ? 24 : 30;
}

/* `midi`: the MPU-401 is joined to the host's MIDI (gives_midi) */
static void decide(const struct mm_machine *m, const struct given *g, int midi, struct report *r)
{
	const int r36s = is_r36s(m);
	char number[24], sound[64] = "", input[64] = "";
	r->n = 0;
	say_key(r, "host", "mididos %s", m->version);
	say_key(r, "device", "%s", m->device ? m->device : r36s ? "r36s" : "unknown");
	snprintf(number, sizeof number, "%ld", g->cycles);
	say_key(r, "cycles", "%s", number);
	snprintf(number, sizeof number, "%d", g->memory);
	say_key(r, "memory", "%s", number);

	const int sb = strcasecmp(g->sbtype, "none") != 0;
	add_to_list(sound, sizeof sound, g->gus, "gus");
	add_to_list(sound, sizeof sound, !strcasecmp(g->sbtype, "sb16"), "sb16");      /* an older Sound Blaster is not an SB16 */
	add_to_list(sound, sizeof sound, sb && strcasecmp(g->oplmode, "none") && strcasecmp(g->oplmode, "cms"), "opl");
	add_to_list(sound, sizeof sound, g->speaker, "speaker");
	add_to_list(sound, sizeof sound, g->lpt, "lpt");
	add_to_list(sound, sizeof sound, m->midi && strcasecmp(g->mididevice, "none"), "midi");
	say_key(r, "sound", "%s", sound);

	/* the pad gives a mouse (its stick) and a keyboard (on screen); a computer without one is taken to have both */
	add_to_list(input, sizeof input, m->pad, "pad");
	add_to_list(input, sizeof input, m->touch, "touch");
	add_to_list(input, sizeof input, 1, "mouse");
	add_to_list(input, sizeof input, 1, "keyboard");
	say_key(r, "input", "%s", input);
	say_key(r, "lfn", "%s", "1");
	say_key(r, "midiin", "%s", midi && m->midi_in ? "1" : "0");
	say_key(r, "soundin", "%s", "0");      /* the core's Sound Blaster gives silence to a program that records */
	unsigned cols, rows;
	mm_cells(m, &cols, &rows);
	snprintf(number, sizeof number, "%ux%u", cols, rows);
	say_key(r, "cells", "%s", number);

	/* At 8000 cycles an R36S has nothing to spare for mixing sound in software. Nothing else has been measured. */
	const int no_mixer = r36s && g->cycles > 0 && g->cycles <= 8000;
	say_key(r, "mixer", "%s", no_mixer ? "0" : "auto");
	if (!no_mixer) say_key(r, "rate", "%s", "auto");
}

static void put_variables(FILE *f, const struct report *r)
{
	fputs("@set ANSIHOST=1\n", f);
	for (int i = 0; i < r->n; i++) {
		char name[16] = "AH_";
		for (int j = 0; r->key[i][j]; j++) name[3 + j] = (char)toupper((unsigned char)r->key[i][j]);
		fprintf(f, "@set %s=%s\n", name, r->value[i]);
	}
}

/* The MPU-401 is joined to the host's MIDI unless the configuration chose a synthesizer of its own (a SoundFont or ROMs in
 * midiconfig, or a device by name). It is there even with nothing plugged in, so that a device plugged in later works; DOS is
 * told `midi` only when an output is there at the start. All three settings are needed: the core switches the MPU-401 off
 * unless it is named. */
static int gives_midi(const struct mm_machine *m, const struct given *g)
{
	return m->midi_port && (!*g->midiconfig || !strcasecmp(g->midiconfig, "frontend"))
	       && (!strcasecmp(g->mididevice, "none") || !strcasecmp(g->mididevice, "default"));
}

static void put_midi(FILE *f, const struct given *g)
{
	const char *mpu = !strcasecmp(g->mpu401, "uart") ? "uart" : "intelligent";
	fprintf(f, "[midi]\nmpu401 = %s\nmididevice = default\nmidiconfig = frontend\n", mpu);
}

/* The configuration with the variables first in its [autoexec]; one without gets that section at its end. `midi`, when not
 * NULL, adds the settings that send MIDI to the host, just before it. */
static int copy_with(const char *conf, const char *out, const struct report *r, const struct given *midi)
{
	FILE *in = fopen(conf, "r"), *f = in ? fopen(out, "w") : NULL;
	if (!f) { if (in) fclose(in); return 0; }
	char *line = NULL, section[32];
	size_t cap = 0;
	int put = 0, ended = 1;
	while (getline(&line, &cap, in) >= 0) {
		const char *s = line;
		while (*s == ' ' || *s == '\t') s++;
		const int autoexec = !put && opens(s, section, sizeof section) && !strcasecmp(section, "autoexec");
		if (autoexec && midi) put_midi(f, midi);
		fputs(line, f);
		ended = line[0] && line[strlen(line) - 1] == '\n';
		if (autoexec) {
			if (!ended) fputc('\n', f);
			put_variables(f, r);
			put = ended = 1;
		}
	}
	if (!put) {
		if (!ended) fputc('\n', f);
		if (midi) put_midi(f, midi);
		fputs("[autoexec]\n", f);
		put_variables(f, r);
	}
	free(line);
	int ok = !ferror(in) && !ferror(f);
	fclose(in);
	return (fclose(f) == 0) && ok;
}

static void write_text(const struct mm_machine *m, const char *path, const struct report *r)
{
	FILE *f = fopen(path, "w");
	if (!f) return;
	fputs("ansihost=1\n", f);
	for (int i = 0; i < r->n; i++) fprintf(f, "%s=%s\n", r->key[i], r->value[i]);
	if (*m->model) fprintf(f, "model=%s\n", m->model);
	if (m->cores) fprintf(f, "cores=%d\n", m->cores);
	if (m->mhz) fprintf(f, "mhz=%d\n", m->mhz);
	fclose(f);
}

void mm_machine_look(struct mm_machine *m, const char *model_file)
{
	m->model[0] = 0;
	FILE *f = fopen(model_file, "r");
	if (f) {
		size_t n = fread(m->model, 1, sizeof m->model - 1, f);     /* the device tree ends it with a zero byte */
		m->model[n] = 0;
		m->model[strcspn(m->model, "\r\n")] = 0;
		fclose(f);
	}
	long cores = sysconf(_SC_NPROCESSORS_ONLN);
	m->cores = cores > 0 ? (int)cores : 0;
	m->mhz = 0;
	f = fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "r");
	if (f) {
		long khz;
		if (fscanf(f, "%ld", &khz) == 1) m->mhz = (int)(khz / 1000);
		fclose(f);
	}
}

int mm_report(const struct mm_machine *m, const char *conf, const char *out, const char *text)
{
	struct given g;
	struct report r;
	if (!read_given(conf, &g)) return 0;
	const int midi = gives_midi(m, &g);
	if (midi) snprintf(g.mididevice, sizeof g.mididevice, "default");
	decide(m, &g, midi, &r);
	if (!copy_with(conf, out, &r, midi ? &g : NULL)) return 0;
	if (text) write_text(m, text, &r);
	return 1;
}
