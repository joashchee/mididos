/* See perf.h. SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#define _GNU_SOURCE
#include <dirent.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "midi.h"
#include "perf.h"

void mm_hist_init(struct mm_hist *h, double step)
{
	memset(h, 0, sizeof *h);
	h->step = step;
}

void mm_hist_add(struct mm_hist *h, double v)
{
	if (v < 0) v = 0;
	int i = (int)(v / h->step);
	if (i >= MM_HB) i = MM_HB - 1;
	h->b[i]++;
	h->n++;
	h->sum += v;
	if (v > h->max) h->max = v;
}

double mm_hist_pct(const struct mm_hist *h, double percent)
{
	if (!h->n) return 0;
	unsigned long want = (unsigned long)(h->n * percent / 100.0 + 0.999999), seen = 0;
	if (want < 1) want = 1;
	for (int i = 0; i < MM_HB; i++) {
		seen += h->b[i];
		if (seen >= want) return i == MM_HB - 1 ? h->max : (i + 1) * h->step;
	}
	return h->max;
}

double mm_hist_mean(const struct mm_hist *h) { return h->n ? h->sum / h->n : 0; }

static int read_line(const char *path, char *out, size_t size)
{
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	int ok = fgets(out, (int)size, f) != NULL;
	fclose(f);
	if (ok) out[strcspn(out, "\r\n")] = 0;
	return ok;
}

static long read_num(const char *path)
{
	char l[64];
	return read_line(path, l, sizeof l) ? atol(l) : -1;
}

void mm_sys_read(struct mm_sys *s)
{
	char l[64];
	s->khz = read_num("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
	s->governor[0] = 0;
	if (read_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", s->governor, sizeof s->governor)) {}
	long t = read_num("/sys/class/thermal/thermal_zone0/temp");
	s->temp_c = t >= 0 ? t / 1000.0 : -1;
	s->cores_online = 0;
	if (read_line("/sys/devices/system/cpu/online", l, sizeof l)) {          /* "0-3" or "0,2-3" */
		for (const char *p = l; *p;) {
			int a = atoi(p), b = a;
			while (*p >= '0' && *p <= '9') p++;
			if (*p == '-') { p++; b = atoi(p); while (*p >= '0' && *p <= '9') p++; }
			s->cores_online += b - a + 1;
			if (*p == ',') p++; else if (*p) break;
		}
	}
	s->ddr_mhz = -1;
	DIR *d = opendir("/sys/class/devfreq");
	for (struct dirent *e; d && (e = readdir(d));) {
		if (!strstr(e->d_name, "dmc")) continue;
		char p[300];
		snprintf(p, sizeof p, "/sys/class/devfreq/%s/cur_freq", e->d_name);
		long hz = read_num(p);
		if (hz > 0) s->ddr_mhz = hz / 1000000;
	}
	if (d) closedir(d);
}

const char *mm_policy_name(int policy)
{
	switch (policy) {
	case SCHED_OTHER: return "normal";
	case SCHED_FIFO: return "real-time FIFO";
	case SCHED_RR: return "real-time round-robin";
#ifdef __linux__
	case SCHED_BATCH: return "batch";
	case SCHED_IDLE: return "idle";
#endif
	default: return "other";
	}
}

int mm_threads(struct mm_thread *t, int max)
{
	DIR *d = opendir("/proc/self/task");
	int n = 0;
	const long hz = sysconf(_SC_CLK_TCK);
	for (struct dirent *e; d && n < max && (e = readdir(d));) {
		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		char p[96], line[512];
		snprintf(p, sizeof p, "/proc/self/task/%s/stat", e->d_name);
		if (!read_line(p, line, sizeof line)) continue;
		/* pid (comm) state ...: comm may hold spaces and brackets, so go from the last ')' ; fields 14 and 15 are utime and stime */
		char *close = strrchr(line, ')'), *open = strchr(line, '(');
		if (!close || !open) continue;
		*close = 0;
		snprintf(t[n].name, sizeof t[n].name, "%s", open + 1);
		unsigned long ut = 0, st = 0;
		/* after ')': state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime stime */
		if (sscanf(close + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &ut, &st) != 2) continue;
		t[n].cpu_s = hz > 0 ? (double)(ut + st) / hz : 0;
		const pid_t tid = (pid_t)atoi(e->d_name);
#ifdef __linux__
		t[n].policy = sched_getscheduler(tid);
		struct sched_param sp = { 0 };
		sched_getparam(tid, &sp);
		t[n].prio = sp.sched_priority;
#else
		(void)tid;
		t[n].policy = SCHED_OTHER;
		t[n].prio = 0;
#endif
		n++;
	}
	if (d) closedir(d);
	return n;
}

/* ---- the report ---- */
static void line(FILE *f, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void line(FILE *f, const char *fmt, ...)
{
	va_list a;
	va_start(a, fmt);
	vfprintf(f, fmt, a);
	va_end(a);
	fputc('\n', f);
}

static void hist_line(FILE *f, const char *what, const struct mm_hist *h, const char *unit)
{
	if (!h->n) { line(f, "  %-34s none", what); return; }
	line(f, "  %-34s mean %.1f, median %.1f, 95%% %.1f, 99%% %.1f, worst %.1f %s (%lu)", what, mm_hist_mean(h), mm_hist_pct(h, 50),
	     mm_hist_pct(h, 95), mm_hist_pct(h, 99), h->max, unit, h->n);
}

void mm_run_report(FILE *f, const struct mm_run *r)
{
	const double period = r->fps > 1 ? 1000.0 / r->fps : 0;
	const double idle = r->ran_s > 0 ? 100.0 * r->sleep_s / r->ran_s : 0;
	line(f, "mididos run report (what to change is at the end)");
	line(f, "");
	line(f, "THE RUN");
	line(f, "  mididos %s, %s", r->version, r->core_pin);
	line(f, "  ran %.1f s; %lu emulated frames at %.2f a second (%.1f ms each); %lu shown", r->ran_s, r->frames, r->fps, period, r->frames_shown);
	for (int i = 0; i < r->n_programs; i++) line(f, "  program at %.1f s: %s", r->program_at[i], r->programs[i]);
	line(f, "  sound %u Hz, %d frames a buffer, %d ms queued (SDL driver %s)", r->audio_rate, r->buffer_frames, r->queue_ms,
	     r->audio_driver ? r->audio_driver : "?");
	line(f, "");
	line(f, "SOUND");
	line(f, "  underruns %lu: %lu while starting (first 5 s), %lu with the emulator behind, %lu with it on time", r->underruns, r->dry_start,
	     r->dry_slow, r->dry_on_time);
	line(f, "  samples dropped (emulator ahead of the sound) %lu", r->dropped);
	line(f, "  loudest %d of 32767; something to hear in %.1f s of the run", r->loudest, r->heard_s);
	line(f, "  sound batches %lu, %lu to %lu frames each", r->batches, r->batch_min, r->batch_max);
	hist_line(f, "queue when a batch arrived", &r->queue_ms_at, "ms");
	hist_line(f, "time between sound batches", &r->gap_ms, "ms");
	line(f, "");
	line(f, "EMULATOR");
	hist_line(f, "time to run a frame", &r->frame_ms, "ms");
	line(f, "  frames longer than they last %lu of %lu (%.2f %%)", r->frames_slow, r->frames, r->frames ? 100.0 * r->frames_slow / r->frames : 0);
	line(f, "  the loop was idle %.1f %% of the run (the room left)", idle);
	hist_line(f, "lateness waking from the wait", &r->oversleep_ms, "ms");
	line(f, "  CPU used: the emulating thread %.1f %% of one core, the whole process %.1f %% (one core = 100)",
	     r->ran_s > 0 ? 100 * r->emu_cpu_s / r->ran_s : 0, r->ran_s > 0 ? 100 * r->proc_cpu_s / r->ran_s : 0);
	for (int i = 0; i < r->n_threads; i++)
		line(f, "    thread %-16s %7.2f s CPU (%.1f %%), %s%s%d", r->threads[i].name, r->threads[i].cpu_s,
		     r->ran_s > 0 ? 100 * r->threads[i].cpu_s / r->ran_s : 0, mm_policy_name(r->threads[i].policy),
		     r->threads[i].prio ? " priority " : "", r->threads[i].prio);
	if (r->rep_known)
		line(f, "  repeated string elements charged a cycle each: %lu (%.0f a second)", r->rep_elems, r->ran_s > 0 ? r->rep_elems / r->ran_s : 0);
	else
		line(f, "  repeated string elements: this core cannot say");
	line(f, "");
	line(f, "MACHINE");
	line(f, "  CPU clock %ld MHz at the start, %ld at the end, %ld to %ld seen; governor %s; %d cores online", r->start.khz / 1000, r->end.khz / 1000,
	     r->khz_min / 1000, r->khz_max / 1000, r->start.governor[0] ? r->start.governor : "?", r->start.cores_online);
	line(f, "  temperature %.0f C at the start, %.0f at the end, %.0f at most", r->start.temp_c, r->end.temp_c, r->temp_max);
	if (r->end.ddr_mhz > 0) line(f, "  memory clock %ld MHz", r->end.ddr_mhz);
	if (r->midi) {
		const struct mm_midi_stats *m = r->midi;
		line(f, "");
		line(f, "MIDI");
		line(f, "  out: %lu bytes sent in %lu writes (slowest %.1f ms, %.2f ms on average), queue held at most %lu bytes, %lu lost", m->out_bytes,
		     m->out_writes, m->out_worst_us / 1000.0, m->out_writes ? m->out_total_us / 1000.0 / m->out_writes : 0.0, m->out_queue_max, m->out_lost);
		line(f, "  in: %lu bytes, %lu dropped (queue full); a byte waited %.2f ms for the core to take it on average, %.2f ms at worst",
		     m->in_bytes, m->in_dropped, m->in_taken ? m->in_wait_total_us / 1000.0 / m->in_taken : 0.0, m->in_wait_worst_us / 1000.0);
		line(f, "  devices plugged in %lu, pulled out %lu", m->plugs, m->pulls);
	}

	/* what the figures suggest */
	line(f, "");
	line(f, "WHAT TO TRY (each is a guess from this one run: change one, run again, compare)");
	int said = 0;
#define TRY(...) do { said++; fputs("  - ", f); line(f, __VA_ARGS__); } while (0)
	const int slow_long = period > 0 && mm_hist_pct(&r->frame_ms, 99) > period;
	int rt = 0;
	for (int i = 0; i < r->n_threads; i++)
		if (!strncmp(r->threads[i].name, "SDLAudio", 8) && (r->threads[i].policy == SCHED_FIFO || r->threads[i].policy == SCHED_RR)) rt = 1;
	if (r->frames < 100) TRY("too short a run to say anything: run for a minute or more.");
	if (r->underruns == 0 && r->dropped == 0 && r->frames >= 100) TRY("no underruns and nothing dropped: this setting keeps up. To save battery try a shorter --sound-queue (%d ms now) until one appears, then go back one step.", r->queue_ms);
	if (r->underruns && r->dry_start * 2 > r->underruns)
		TRY("most underruns (%lu of %lu) came in the first 5 s: the program starting up, loading or changing mode. If it is heard only then, leave it; to hide it raise --sound-queue to %d.", r->dry_start, r->underruns, r->queue_ms * 2 > 500 ? 500 : r->queue_ms * 2);
	if (r->dry_slow)
		TRY("%lu underruns came with the emulator behind (a frame took longer than it lasts; 99%% of frames took up to %.1f ms, the frame lasts %.1f): the emulator, not the queue, is the limit. Lower this program's cycles, or raise the CPU clock%s.", r->dry_slow,
		    mm_hist_pct(&r->frame_ms, 99), period, r->khz_max > 0 && r->khz_max == r->khz_min && r->khz_max < 1416000 ? " (it stayed at a low clock)" : "");
	if (r->dry_on_time)
		TRY("%lu underruns came with the emulator on time: the queue is too short for how the device takes it, or this thread woke late (it woke up to %.1f ms late). Raise --sound-queue from %d to %d, and if the wake-ups are late%s.", r->dry_on_time,
		    r->oversleep_ms.max, r->queue_ms, r->queue_ms * 2 > 500 ? 500 : r->queue_ms * 2,
		    rt ? " look at other work on the unit (the sound thread already has real-time priority)" : " give the sound thread real-time priority (the sound thread had none in this run)");
	if (r->gap_ms.n && r->queue_ms > 0 && r->gap_ms.max > r->queue_ms + r->buffer_frames * 1000.0 / (r->audio_rate ? r->audio_rate : 48000))
		TRY("the longest wait between sound batches (%.1f ms) is more than the sound held (%d ms queued plus one buffer): that alone makes an underrun. A stall that long is the program loading, a disk wait or the unit sleeping the CPU.", r->gap_ms.max, r->queue_ms);
	if (r->dropped) TRY("%lu samples were dropped because the emulator ran ahead: the host's pacing (it runs a hair slower when the queue is long) did not hold it back. Lower --sound-queue, or check that the sound device takes samples at %u Hz.", r->dropped, r->audio_rate ? r->audio_rate : 48000);
	if (r->ran_s > 5 && idle < 10) TRY("the loop was idle only %.1f %% of the time: there is almost no room, so a heavy moment will underrun. Lower cycles, or raise the CPU clock%s.", idle, slow_long ? " (frames already run long)" : "");
	else if (r->ran_s > 5 && idle > 60 && r->underruns == 0) TRY("the loop was idle %.0f %% of the time: there is room for more cycles for this program, or a lower CPU clock to save battery.", idle);
	if (r->khz_min > 0 && r->khz_max > 0 && r->khz_min < r->khz_max * 0.95 && r->start.governor[0] && strcmp(r->start.governor, "performance"))
		TRY("the CPU clock moved (%ld to %ld MHz) under the %s governor: Pockette sets performance for DOS; check that it did (the report's first lines).", r->khz_min / 1000, r->khz_max / 1000, r->start.governor);
	else if (r->start.khz > 0 && r->khz_min > 0 && r->khz_min < r->start.khz * 0.9)
		TRY("the CPU clock fell from %ld to %ld MHz during the run: throttling or the kernel's own decision. The unit reached %.0f C. Let it cool and run again, and compare with the temperature.", r->start.khz / 1000, r->khz_min / 1000, r->temp_max);
	if (r->temp_max >= 75) TRY("the unit reached %.0f C: heat may throttle it on a long run.", r->temp_max);
	if (r->emu_cpu_s > 0 && r->proc_cpu_s > 0 && r->ran_s > 5 && r->proc_cpu_s > r->emu_cpu_s * 1.5)
		TRY("the process used %.0f %% more CPU than the emulating thread alone (picture, sound and MIDI threads): if the clock is limited, the picture's share may be worth cutting (fewer shown frames).", 100 * (r->proc_cpu_s / r->emu_cpu_s - 1));
	if (r->rep_known && r->ran_s > 5 && r->rep_elems / r->ran_s > 500000)
		TRY("repeated string instructions ran %.0f elements a second, each charged a cycle: a program that copies much gets less done than under 0.2.0. If it runs slowly and the cycles are the limit, raise them for it.", r->rep_elems / r->ran_s);
	if (r->midi) {
		const struct mm_midi_stats *m = r->midi;
		if (m->out_lost || m->in_dropped) TRY("MIDI bytes were lost (%lu out, %lu in): the device was too slow or unplugged, or the program sent more than the queue holds.", m->out_lost, m->in_dropped);
		if (m->in_wait_worst_us > 5000) TRY("a MIDI byte waited %.1f ms before the emulator took it: that is added to the playing delay.", m->in_wait_worst_us / 1000.0);
		if (m->out_worst_us > 20000) TRY("one MIDI write took %.1f ms: the device (or its USB hub) stalls; a note sent then is late.", m->out_worst_us / 1000.0);
	}
	if (!said) TRY("nothing stands out.");
#undef TRY
	line(f, "");
	line(f, "timeline.tsv has the same, a second at a time; underruns.tsv has each underrun. Keep the three together.");
}
