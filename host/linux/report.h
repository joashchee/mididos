/* The machine under DOS, told to DOS: a program started by MIDIDOS can read what it runs on and use only what is there.
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
 *
 * The host sets `ANSIHOST=1` and `AH_*` environment variables at the top of the configuration's [autoexec]. docs/HOST.md lists them. */
#ifndef MIDIDOS_REPORT_H
#define MIDIDOS_REPORT_H

/* the real machine, as the host finds it */
struct mm_machine {
	const char *version;     /* MIDIDOS's */
	const char *device;      /* what the host knows it is ("mac", "iphone", "ipad"), or NULL to tell from the model */
	char model[128];         /* the board's name from the device tree, or "" */
	int cores, mhz;          /* 0 when not known */
	int pad, touch;          /* there is a gamepad, a touch screen */
	int midi;                /* a MIDI output is there now */
	int midi_in;             /* a MIDI input is there now: what it plays reaches the MPU-401 when MIDI is on */
	int midi_port;           /* MIDI is on: a device may be there now or be plugged in later */
};

/* fills model, cores and mhz from the system; `model_file` is /proc/device-tree/model */
void mm_machine_look(struct mm_machine *m, const char *model_file);

/* the cell screen this machine shows: 64 by 24 on an R36S, else 80 by 30 */
void mm_cells(const struct mm_machine *m, unsigned *cols, unsigned *rows);

/* Copies the configuration `conf` to `out` with the report at the top of its [autoexec] (and, when MIDI is on, the
 * settings that join the MPU-401 to it, unless the configuration chose a synthesizer), and writes the same report as lines of
 * key=value to `text` (not when NULL; a failure there is not one here). 0 when `out` could not be written. */
int mm_report(const struct mm_machine *m, const char *conf, const char *out, const char *text);

#endif
