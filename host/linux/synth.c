/* The built-in synthesizer's thread and ring (synth.h).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "synth.h"

#ifndef MIDIDOS_SYNTH

int mm_synth_built(void) { return 0; }
int mm_synth_start(unsigned rate) { (void)rate; return 0; }
void mm_synth_take(const uint8_t *data, size_t n) { (void)data; (void)n; }
void mm_synth_quiet(void) {}
void mm_synth_mix(int16_t *pcm, size_t frames) { (void)pcm; (void)frames; }
void mm_synth_stop(void) {}
void mm_synth_stats_get(struct mm_synth_stats *out) { *out = (struct mm_synth_stats){ 0 }; }

#else

#include <pthread.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

/* host/synth/lib.rs */
struct nmidi;
struct nmidi *nmidi_new(uint32_t rate);
void nmidi_free(struct nmidi *s);
void nmidi_bytes(struct nmidi *s, const uint8_t *data, size_t n);
void nmidi_silence(struct nmidi *s);
void nmidi_render(struct nmidi *s, float *left, float *right, size_t frames);

#define BLOCK 256             /* frames rendered at a time */
#define RING 8192             /* frames the ring holds */
#define BYTES 65536           /* MIDI bytes waiting for the thread */
#define GAIN 0.6f             /* the synthesizer's level against the core's own sound; not yet set by ear */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wanted = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int running, stopping, quiet_asked;
static struct nmidi *synth;
static int16_t ring[RING * 2];
static size_t ring_start, ring_fill, ahead;
static uint8_t bytes[BYTES];
static size_t bytes_held;
static struct mm_synth_stats st;

static int16_t clip(float v, unsigned long *clipped)
{
	if (v > 32767.0f) { ++*clipped; return 32767; }
	if (v < -32768.0f) { ++*clipped; return -32768; }
	return (int16_t)v;
}

static void *render_ahead(void *unused)
{
	(void)unused;
#ifdef __linux__
	prctl(PR_SET_NAME, "mididos-synth", 0, 0, 0);
#endif
	static uint8_t taken[BYTES];
	float left[BLOCK], right[BLOCK];
	int16_t block[BLOCK * 2];
	pthread_mutex_lock(&lock);
	for (;;) {
		while (!stopping && ring_fill + BLOCK > ahead) pthread_cond_wait(&wanted, &lock);
		if (stopping) break;
		const size_t n = bytes_held;
		memcpy(taken, bytes, n);
		bytes_held = 0;
		const int quiet = quiet_asked;
		quiet_asked = 0;
		pthread_mutex_unlock(&lock);

		if (quiet) nmidi_silence(synth);
		if (n) nmidi_bytes(synth, taken, n);
		nmidi_render(synth, left, right, BLOCK);
		unsigned long clipped = 0;
		int loudest = 0;
		for (size_t i = 0; i < BLOCK; i++) {
			block[2 * i] = clip(left[i] * GAIN * 32767.0f, &clipped);
			block[2 * i + 1] = clip(right[i] * GAIN * 32767.0f, &clipped);
			const int a = block[2 * i] < 0 ? -block[2 * i] : block[2 * i], b = block[2 * i + 1] < 0 ? -block[2 * i + 1] : block[2 * i + 1];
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
		st.clipped += clipped;
		if (loudest > st.loudest) st.loudest = loudest;
		st.cpu_s = t.tv_sec + t.tv_nsec / 1e9;
	}
	pthread_mutex_unlock(&lock);
	return NULL;
}

int mm_synth_built(void) { return 1; }

int mm_synth_start(unsigned rate)
{
	if (running || !rate) return 0;
	synth = nmidi_new(rate);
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
	pthread_mutex_unlock(&lock);
	if (pthread_create(&thread, NULL, render_ahead, NULL)) {
		nmidi_free(synth);
		synth = NULL;
		return 0;
	}
	running = 1;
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
	static int16_t got[RING * 2];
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
	unsigned long clipped = 0;
	pthread_mutex_unlock(&lock);
	for (size_t i = 0; i < 2 * n; i++) pcm[i] = clip((float)pcm[i] + got[i], &clipped);
	if (clipped) {
		pthread_mutex_lock(&lock);
		st.clipped += clipped;
		pthread_mutex_unlock(&lock);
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
