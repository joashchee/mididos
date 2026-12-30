/* What a run says about the sound, for tuning: histograms, the machine's clock and heat, each thread's CPU, and the report that
 * reads them. Nothing here needs SDL or the core, so the test builds it alone (tests/test_perf.sh).
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#ifndef MIDIDOS_PERF_H
#define MIDIDOS_PERF_H

#include <stdio.h>

#define MM_HB 200               /* buckets in a histogram */

/* Values from 0 up in buckets `step` wide (the last takes everything above). */
struct mm_hist { double step, sum, max; unsigned long n, b[MM_HB]; };
void mm_hist_init(struct mm_hist *h, double step);
void mm_hist_add(struct mm_hist *h, double v);
double mm_hist_pct(const struct mm_hist *h, double percent);    /* the value that percent of them are at or below (to its bucket) */
double mm_hist_mean(const struct mm_hist *h);

/* The machine now, from sysfs (an R36S's names). What cannot be read is -1 (numbers) or empty (the governor). */
struct mm_sys { long khz, ddr_mhz; double temp_c; int cores_online; char governor[24]; };
void mm_sys_read(struct mm_sys *s);

/* Every thread of this process: its name, the CPU it has used, its scheduling policy and priority. */
#define MM_MAX_THREADS 24
struct mm_thread { char name[20]; double cpu_s; int policy, prio; };
int mm_threads(struct mm_thread *t, int max);
const char *mm_policy_name(int policy);

struct mm_midi_stats;            /* midi.h */

#define MM_MAX_PROGRAMS 16
struct mm_run {
	const char *version, *core_pin, *audio_driver;
	unsigned audio_rate;
	int queue_ms, buffer_frames;
	double fps, ran_s, sleep_s;                       /* how long it ran, and how much of that the loop was idle */
	unsigned long frames, frames_slow, frames_shown;
	struct mm_hist frame_ms, gap_ms, queue_ms_at, oversleep_ms;   /* run time of a frame; time between sound batches; queue when a batch came; wake-up lateness */
	unsigned long batches, batch_min, batch_max, underruns, dry_start, dry_slow, dry_on_time, dropped;
	double emu_cpu_s, proc_cpu_s;
	int loudest;                                      /* the sound given to the device, 32767 at most */
	double heard_s;                                   /* how much of it was not silence */
	struct mm_sys start, end;
	long khz_min, khz_max;
	double temp_max;
	unsigned long rep_elems;                          /* repeated string elements the recompiler charged; ~0 when the core cannot say */
	int rep_known;
	struct mm_thread threads[MM_MAX_THREADS];
	int n_threads;
	char programs[MM_MAX_PROGRAMS][80];
	double program_at[MM_MAX_PROGRAMS];
	int n_programs;
	const struct mm_midi_stats *midi;                 /* NULL: no MIDI */
};

/* The report, a person's to read: the figures, then what they suggest changing (the sound queue and buffer, the clock, the
 * cycles) and what to run next. */
void mm_run_report(FILE *f, const struct mm_run *r);

#endif
