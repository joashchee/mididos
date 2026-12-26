/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "report.h"

static int failed;
static char dir[600], conf[700], out[700], text[700];

static const char *slurp(const char *path)
{
	static char buf[2][8192];
	static int which;
	char *b = buf[which ^= 1];
	FILE *f = fopen(path, "rb");
	size_t n = f ? fread(b, 1, sizeof buf[0] - 1, f) : 0;
	if (f) fclose(f);
	b[n] = 0;
	return b;
}

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "wb");
	if (!f) { perror(path); exit(1); }
	fputs(s, f);
	fclose(f);
}

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed = 1;
}

static int has(const char *s, const char *line) { return strstr(s, line) != NULL; }

int main(int argc, char **argv)
{
	if (argc != 3) return 2;
	snprintf(dir, sizeof dir, "%s", argv[1]);
	snprintf(conf, sizeof conf, "%s/in.conf", dir);
	snprintf(out, sizeof out, "%s/out.conf", dir);
	snprintf(text, sizeof text, "%s/ANSIHOST.TXT", dir);

	/* an R36S with the repository's machine */
	struct mm_machine r36s = { .version = "9.9", .model = "GameConsole R36S", .cores = 4, .mhz = 1416, .pad = 1 };
	char whole[8192];
	snprintf(whole, sizeof whole, "%s\n[autoexec]\n@echo off\nmount c \"/x\"\nexit\n", slurp(argv[2]));
	put(conf, whole);
	check("the copy is written", mm_report(&r36s, conf, out, text));
	const char *o = slurp(out);
	check("the variables come first in [autoexec]", has(o, "[autoexec]\n@set ANSIHOST=1\n@set AH_HOST=mididos 9.9\n@set AH_DEVICE=r36s\n"));
	check("the machine the configuration gives", has(o, "@set AH_CYCLES=8000\n@set AH_MEMORY=16\n@set AH_SOUND=gus,sb16,opl,speaker,lpt\n"));
	check("the pad, long file names, and no software mixer at 8000 cycles",
	      has(o, "@set AH_INPUT=pad,mouse,keyboard\n@set AH_LFN=1\n@set AH_MIDIIN=0\n@set AH_SOUNDIN=0\n@set AH_CELLS=64x24\n@set AH_MIXER=0\n@echo off\nmount c \"/x\"\nexit\n"));
	check("no rate where there is no mixer", !has(o, "AH_RATE"));
	const char *t = slurp(text);
	check("the same as a text file, with what else was found",
	      has(t, "ansihost=1\nhost=mididos 9.9\ndevice=r36s\n") && has(t, "mixer=0\nmodel=GameConsole R36S\ncores=4\nmhz=1416\n"));

	/* the stock kernel's name for the board */
	struct mm_machine stock = r36s;
	snprintf(stock.model, sizeof stock.model, "Game Console R35S/R36S fix by lxc");
	mm_report(&stock, conf, out, NULL);
	check("the stock kernel's board name is an R36S too", has(slurp(out), "AH_DEVICE=r36s\n"));

	/* a later line wins, a MIDI output that opened, an unknown computer with no pad; CRLF and no newline at the end */
	struct mm_machine pc = { .version = "9.9", .midi = 1, .midi_port = 1 };
	put(conf, "[cpu]\r\ncycles = fixed 8000\r\n[midi]\r\nmididevice = default\r\n[sblaster]\r\nsbtype = sbpro2\r\n"
	          "[speaker]\r\ndisney=false\r\n[cpu]\r\ncycles = max\r\n[dosbox]\r\nmemsize = 32\r\n[autoexec]");
	mm_report(&pc, conf, out, NULL);
	o = slurp(out);
	check("a speed that is not fixed is not known, and the mixer is left to measure",
	      has(o, "AH_CYCLES=0\n") && has(o, "AH_MIXER=auto\n@set AH_RATE=auto\n"));
	check("cards: no SB16 or UltraSound or printer port, MIDI there", has(o, "AH_SOUND=opl,speaker,midi\n"));
	check("a MIDI output is given to DOS, before [autoexec]", has(o, "\n[midi]\nmpu401 = intelligent\nmididevice = default\nmidiconfig = frontend\n[autoexec]"));
	check("a computer gets the 80 by 30 cell screen", has(o, "AH_CELLS=80x30\n"));
	check("an unknown machine, no pad", has(o, "AH_DEVICE=unknown\n") && has(o, "AH_INPUT=mouse,keyboard\n") && has(o, "AH_MEMORY=32\n"));
	check("[autoexec] on the last line with no newline", has(o, "[autoexec]\n@set ANSIHOST=1\n"));

	/* the repository's machine says no MIDI; a device that opened turns it on */
	struct mm_machine plugged = r36s;
	plugged.midi = plugged.midi_port = 1;
	put(conf, whole);
	mm_report(&plugged, conf, out, NULL);
	o = slurp(out);
	check("a device plugged into the R36S turns MIDI on and is said", has(o, "AH_SOUND=gus,sb16,opl,speaker,lpt,midi\n") && has(o, "midiconfig = frontend\n[autoexec]\n"));

	check("an output alone is no MIDI input", has(o, "AH_MIDIIN=0\n"));
	plugged.midi_in = 1;
	put(conf, whole);
	mm_report(&plugged, conf, out, NULL);
	check("a device that plays into DOS is said", has(slurp(out), "AH_MIDIIN=1\n"));
	struct mm_machine keyboard_only = r36s;
	keyboard_only.midi_in = keyboard_only.midi_port = 1;
	put(conf, whole);
	mm_report(&keyboard_only, conf, out, text);
	o = slurp(out);
	check("an input with no output: MIDI in, but no MIDI to play to", has(o, "AH_MIDIIN=1\n") && has(o, "AH_SOUND=gus,sb16,opl,speaker,lpt\n")
	      && has(slurp(text), "midiin=1\n"));

	put(conf, "[midi]\nmididevice = default\nmidiconfig = MY.SF2\n[autoexec]\n");
	mm_report(&plugged, conf, out, NULL);
	o = slurp(out);
	check("a SoundFont the configuration chose is left alone, and gets no input", !has(o, "frontend") && has(o, "AH_MIDIIN=0\n"));

	put(conf, "[midi]\nmpu401 = uart\n");
	mm_report(&plugged, conf, out, NULL);
	check("UART stays UART, and a configuration without [autoexec] gets both", has(slurp(out), "mpu401 = uart\nmididevice = default\nmidiconfig = frontend\n[autoexec]\n@set ANSIHOST=1\n"));

	/* MIDI on, nothing plugged in yet */
	struct mm_machine waiting = r36s;
	waiting.midi_port = 1;
	put(conf, whole);
	mm_report(&waiting, conf, out, NULL);
	o = slurp(out);
	check("with nothing plugged in the MPU-401 is still there for later, and DOS is not told there is MIDI",
	      has(o, "midiconfig = frontend\n[autoexec]\n") && has(o, "AH_SOUND=gus,sb16,opl,speaker,lpt\n"));

	/* a host that knows what it runs on says so */
	struct mm_machine mac = { .version = "9.9", .device = "mac" };
	mm_report(&mac, conf, out, NULL);
	check("a Mac is said to be one", has(slurp(out), "AH_DEVICE=mac\n"));

	/* MIDI off; no [autoexec] at all */
	put(conf, "[midi]\nmididevice = none\n[sblaster]\nsbtype = none");
	pc.midi = pc.midi_port = 0;
	mm_report(&pc, conf, out, NULL);
	o = slurp(out);
	check("MIDI is not offered with no output, nor FM without a Sound Blaster", has(o, "AH_SOUND=speaker,lpt\n") && !has(o, "frontend"));
	check("a configuration without [autoexec] gets one", has(o, "sbtype = none\n[autoexec]\n@set ANSIHOST=1\n"));

	snprintf(conf, sizeof conf, "%s/not-there.conf", dir);
	check("a missing configuration is said to have failed", !mm_report(&pc, conf, out, NULL));
	return failed;
}
