/* The built-in synthesizer's thread and ring (synth.h).
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#define _GNU_SOURCE
#include "synth.h"

#ifndef MIDIDOS_SYNTH

int mm_synth_built(void) { return 0; }
void mm_synth_cores(unsigned workers) { (void)workers; }
int mm_synth_start(unsigned rate, const char *bank, void (*say)(const char *)) { (void)rate; (void)bank; (void)say; return 0; }
void mm_synth_take(const uint8_t *data, size_t n) { (void)data; (void)n; }
void mm_synth_quiet(void) {}
void mm_synth_mix(int16_t *pcm, size_t frames) { (void)pcm; (void)frames; }
void mm_synth_stop(void) {}
void mm_synth_stats_get(struct mm_synth_stats *out) { *out = (struct mm_synth_stats){ 0 }; }

#else

#include "limiter.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#endif

/* host/synth/lib.rs */
struct nmidi;
struct nmidi *nmidi_new(uint32_t rate);
void nmidi_free(struct nmidi *s);
void nmidi_bytes(struct nmidi *s, const uint8_t *data, size_t n);
void nmidi_silence(struct nmidi *s);
void nmidi_cores(struct nmidi *s, size_t workers);
void nmidi_render(struct nmidi *s, float *left, float *right, size_t frames);
struct nmidi_bank;
struct nmidi_bank *nmidi_bank_load(const char *path);
size_t nmidi_bank_bytes(const struct nmidi_bank *b);
void nmidi_set_bank(struct nmidi *s, struct nmidi_bank *b);
void nmidi_bank_free(struct nmidi_bank *b);

#define BLOCK 256             /* frames rendered at a time */
#define RING 8192             /* frames the ring holds */
#define BYTES 65536           /* MIDI bytes waiting for the thread */
/* The levels: the reference song STRIVING.MID, which plays hot, peaks at 0.98 of full scale (host/synth/examples/level.rs,
 * tests/test_synth.sh). Measured 2026-12-24: its peak 1.1209 through Fluid (R3) GM, 1.1305 through Neumetik's own instruments.
 * Another bank (--soundfont) gets the bank's level. */
#define GAIN_BANK 0.874f
#define GAIN_OWN 0.866f

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wanted = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int running, stopping, quiet_asked;
static struct nmidi *synth;
static float ring[RING * 2];          /* 32767 is full scale, and it may pass it: the limiter comes after the sum */
static size_t ring_start, ring_fill, ahead;
static uint8_t bytes[BYTES];
static size_t bytes_held;
static struct mm_synth_stats st;
static struct mm_limiter limiter;      /* the sound path's */
static pthread_t loader;
static unsigned workers;
static char bank_path[1024];
static void (*tell)(const char *);
static struct nmidi_bank *bank_ready; /* read, for the synthesizer's thread to take */

static double now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* Reads the bank at low priority, so the emulation and the sound are not kept waiting; the card is shared with the program. */
static void *read_bank(void *unused)
{
	(void)unused;
#ifdef __linux__
	prctl(PR_SET_NAME, "mididos-bank", 0, 0, 0);
	setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
	const double began = now_s();
	struct nmidi_bank *b = nmidi_bank_load(bank_path);
	const double took = now_s() - began;
	const size_t bytes = b ? nmidi_bank_bytes(b) : 0;
	pthread_mutex_lock(&lock);
	if (b && !stopping) bank_ready = b;
	else if (b) { nmidi_bank_free(b); b = NULL; }
	st.bank = b ? 1 : -1;
	st.bank_s = took;
	st.bank_bytes = bytes;
	pthread_mutex_unlock(&lock);
	if (tell) {
		char line[1200];
		const char *name = strrchr(bank_path, '/');
		if (b) snprintf(line, sizeof line, "sound bank %s: in after %.1f s, %.0f MB in memory", name ? name + 1 : bank_path, took, bytes / 1e6);
		else snprintf(line, sizeof line, "sound bank %s could not be read: the synthesizer's own instruments play", bank_path);
		tell(line);
	}
	return NULL;
}

static void *render_ahead(void *unused)
{
	(void)unused;
#ifdef __linux__
	prctl(PR_SET_NAME, "mididos-synth", 0, 0, 0);
#endif
	static uint8_t taken[BYTES];
	float left[BLOCK], right[BLOCK];
	float block[BLOCK * 2];
	float gain = GAIN_OWN;                /* until a bank is in */
	pthread_mutex_lock(&lock);
	for (;;) {
		while (!stopping && ring_fill + BLOCK > ahead) pthread_cond_wait(&wanted, &lock);
		if (stopping) break;
		const size_t n = bytes_held;
		memcpy(taken, bytes, n);
		bytes_held = 0;
		const int quiet = quiet_asked;
		quiet_asked = 0;
		struct nmidi_bank *b = bank_ready;
		bank_ready = NULL;
		pthread_mutex_unlock(&lock);

		if (b) {
			nmidi_set_bank(synth, b);
			gain = GAIN_BANK;
		}
		if (quiet) nmidi_silence(synth);
		if (n) nmidi_bytes(synth, taken, n);
		nmidi_render(synth, left, right, BLOCK);
		float loudest = 0;
		for (size_t i = 0; i < BLOCK; i++) {
			block[2 * i] = left[i] * gain * 32767.0f;
			block[2 * i + 1] = right[i] * gain * 32767.0f;
			const float a = fabsf(block[2 * i]), b = fabsf(block[2 * i + 1]);
			if (a > loudest) loudest = a;
			if (b > loudest) loudest = b;
		}
		struct timespec t;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);

		pthread_mutex_lock(&lock);
		for (size_t i = 0; i < BLOCK; i++) {
			const size_t at = (ring_start + ring_fill + i) % RING;
			ring[2 * at] = block[2 * i];
			ring[2 * at + 1] = block[2 * i + 1];
		}
		ring_fill += BLOCK;
		if (loudest > st.loudest) st.loudest = (int)loudest;
		st.cpu_s = t.tv_sec + t.tv_nsec / 1e9;
	}
	pthread_mutex_unlock(&lock);
	return NULL;
}

int mm_synth_built(void) { return 1; }
void mm_synth_cores(unsigned n) { workers = n; }

int mm_synth_start(unsigned rate, const char *bank, void (*say)(const char *))
{
	if (running || !rate) return 0;
	synth = nmidi_new(rate);
	if (workers) nmidi_cores(synth, workers);
	/* two of the core's sound batches (it makes one a frame, about 1/60 s) rendered ahead, in whole blocks */
	ahead = (rate / 30 + BLOCK - 1) / BLOCK * BLOCK;
	if (ahead < 2 * BLOCK) ahead = 2 * BLOCK;
	if (ahead > RING) ahead = RING;
	pthread_mutex_lock(&lock);
	ring_start = ring_fill = 0;       /* bytes taken before the start stay: the core runs DOS before the sound's rate is known */
	stopping = quiet_asked = 0;
	const unsigned long early = st.bytes;
	memset(&st, 0, sizeof st);
	st.bytes = early;
	st.ahead = (unsigned)ahead;
	lim_start(&limiter, rate);
	pthread_mutex_unlock(&lock);
	if (pthread_create(&thread, NULL, render_ahead, NULL)) {
		nmidi_free(synth);
		synth = NULL;
		return 0;
	}
	running = 1;
	tell = say;
	if (bank && *bank && strlen(bank) < sizeof bank_path) {
		snprintf(bank_path, sizeof bank_path, "%s", bank);
		/* never waited for: a run that ends while it reads must not wait seconds for the card; it lets go of what it read */
		if (!pthread_create(&loader, NULL, read_bank, NULL)) pthread_detach(loader);
	}
	return 1;
}

void mm_synth_take(const uint8_t *data, size_t n)
{
	pthread_mutex_lock(&lock);
	const size_t room = BYTES - bytes_held, k = n < room ? n : room;
	memcpy(bytes + bytes_held, data, k);
	bytes_held += k;
	st.bytes += k;
	pthread_mutex_unlock(&lock);
}

void mm_synth_quiet(void)
{
	pthread_mutex_lock(&lock);
	quiet_asked = 1;
	bytes_held = 0;
	pthread_mutex_unlock(&lock);
}

void mm_synth_mix(int16_t *pcm, size_t frames)
{
	if (!running) return;
	static float got[RING * 2];
	pthread_mutex_lock(&lock);
	const size_t n = frames < ring_fill ? frames : ring_fill;
	for (size_t i = 0; i < n; i++) {
		const size_t at = (ring_start + i) % RING;
		got[2 * i] = ring[2 * at];
		got[2 * i + 1] = ring[2 * at + 1];
	}
	ring_start = (ring_start + n) % RING;
	ring_fill -= n;
	st.frames += frames;
	st.short_frames += frames - n;
	pthread_cond_signal(&wanted);
	st.limited = limiter.limited;     /* as of the call before */
	st.cut = limiter.cut;
	st.least = limiter.least;
	pthread_mutex_unlock(&lock);
	for (size_t i = 0; i < frames; i++) {
		const float l = i < n ? got[2 * i] : 0, r = i < n ? got[2 * i + 1] : 0;
		lim_frame(&limiter, pcm[2 * i] + l, pcm[2 * i + 1] + r, pcm + 2 * i);
	}
}

void mm_synth_stop(void)
{
	if (!running) return;
	pthread_mutex_lock(&lock);
	stopping = 1;
	pthread_cond_signal(&wanted);
	pthread_mutex_unlock(&lock);
	pthread_join(thread, NULL);
	pthread_mutex_lock(&lock);
	st.limited = limiter.limited;
	st.cut = limiter.cut;
	st.least = limiter.least;
	if (bank_ready) nmidi_bank_free(bank_ready);
	bank_ready = NULL;
	pthread_mutex_unlock(&lock);
	nmidi_free(synth);
	synth = NULL;
	running = 0;
	bytes_held = 0;
}

void mm_synth_stats_get(struct mm_synth_stats *out)
{
	pthread_mutex_lock(&lock);
	*out = st;
	pthread_mutex_unlock(&lock);
}

#endif
