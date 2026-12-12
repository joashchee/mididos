/* Host test of perf.c: histograms, the sysfs readers on a machine without them, and the advice the report gives for made-up runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../host/linux/midi.h"
#include "../../host/linux/perf.h"

static int fails;
#define CHECK(what, cond) do { if (cond) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); fails++; } } while (0)

static char *report(const struct mm_run *r)
{
	static char buf[16384];
	FILE *f = fmemopen(buf, sizeof buf, "w");
	memset(buf, 0, sizeof buf);
	mm_run_report(f, r);
	fclose(f);
	return buf;
}

static void base(struct mm_run *r)
{
	memset(r, 0, sizeof *r);
	r->version = "t"; r->core_pin = "t"; r->audio_driver = "alsa"; r->audio_rate = 48000; r->queue_ms = 40; r->buffer_frames = 1024;
	r->fps = 70; r->ran_s = 120; r->sleep_s = 60; r->frames = 8400; r->emu_cpu_s = 50; r->proc_cpu_s = 60;
	mm_hist_init(&r->frame_ms, 0.5); mm_hist_init(&r->gap_ms, 0.5); mm_hist_init(&r->queue_ms_at, 1); mm_hist_init(&r->oversleep_ms, 0.5);
	for (int i = 0; i < 1000; i++) { mm_hist_add(&r->frame_ms, 5); mm_hist_add(&r->gap_ms, 14); mm_hist_add(&r->queue_ms_at, 40); mm_hist_add(&r->oversleep_ms, 0.2); }
	r->start.khz = r->end.khz = r->khz_min = r->khz_max = 1416000; strcpy(r->start.governor, "performance"); r->start.cores_online = 4;
	r->start.temp_c = 50; r->end.temp_c = 60; r->temp_max = 62; r->batches = 8400; r->batch_min = 600; r->batch_max = 700;
}

int main(void)
{
	struct mm_hist h;
	mm_hist_init(&h, 1);
	for (int i = 1; i <= 100; i++) mm_hist_add(&h, i - 0.5);
	CHECK("a histogram's median and 99th percentile", mm_hist_pct(&h, 50) == 50 && mm_hist_pct(&h, 99) == 99);
	mm_hist_add(&h, 5000);
	CHECK("a value past the last bucket is kept as the worst", h.max == 5000 && h.n == 101);

	struct mm_sys s;
	mm_sys_read(&s);
	CHECK("reading the machine does not fail where sysfs lacks the files", s.khz >= -1 && s.cores_online >= 0);
	struct mm_thread t[MM_MAX_THREADS];
	CHECK("the threads of this process are listed on Linux and nothing breaks elsewhere",
#ifdef __linux__
	      mm_threads(t, MM_MAX_THREADS) >= 1
#else
	      mm_threads(t, MM_MAX_THREADS) >= 0
#endif
	);

	struct mm_run r;
	base(&r);
	char *text = report(&r);
	CHECK("a clean run says it keeps up and suggests a shorter queue", strstr(text, "no underruns") && strstr(text, "shorter --sound-queue"));

	base(&r); r.underruns = 40; r.dry_on_time = 40; r.oversleep_ms.max = 9;
	CHECK("underruns with the emulator on time suggest a longer queue and name the real-time priority", strstr(report(&r), "Raise --sound-queue from 40 to 80") && strstr(report(&r), "real-time priority"));

	base(&r); r.underruns = 9; r.dry_slow = 9; for (int i = 0; i < 100; i++) mm_hist_add(&r.frame_ms, 30);
	CHECK("underruns with the emulator behind point at cycles and the clock, not the queue", strstr(report(&r), "the emulator, not the queue, is the limit"));

	base(&r); r.underruns = 30; r.dry_start = 30;
	CHECK("underruns only at the start are called the program starting", strstr(report(&r), "first 5 s"));

	base(&r); r.sleep_s = 3; r.ran_s = 120;
	CHECK("a loop with no idle time is called out", strstr(report(&r), "idle only 2.5 %"));

	base(&r); r.start.khz = 1416000; r.khz_min = 816000; r.temp_max = 80;
	CHECK("a clock that fell and a hot unit are reported", strstr(report(&r), "fell from 1416 to 816") && strstr(report(&r), "reached 80 C"));

	base(&r); r.rep_known = 1; r.rep_elems = 120 * 900000UL;
	CHECK("a program that copies much is told what the REP charge does", strstr(report(&r), "gets less done than under 0.2.0"));

	struct mm_midi_stats m = { .out_bytes = 100, .out_writes = 10, .out_worst_us = 30000, .in_bytes = 20, .in_taken = 20, .in_wait_total_us = 20000, .in_wait_worst_us = 9000, .out_lost = 3 };
	base(&r); r.midi = &m;
	text = report(&r);
	CHECK("MIDI figures and their warnings are in the report", strstr(text, "MIDI\n") && strstr(text, "3 out") && strstr(text, "waited 9.0 ms") && strstr(text, "took 30.0 ms"));
	return fails ? 1 : 0;
}
