/* A lookahead limiter for the sum of the core's sound and the built-in synthesizer's (synth.c): what would pass full scale is turned
 * down smoothly before it comes, both channels alike, instead of being cut off. Sound that fits is not touched: the core's own samples
 * come out bit for bit, 2 ms later.
 *
 * Each frame says the gain it needs; the lowest need within the lookahead is held, let go slowly, and averaged over the lookahead, so
 * the gain is down in full when the loud frame comes out. The average is kept in whole numbers, so it returns to exactly 1.
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#ifndef MIDIDOS_LIMITER_H
#define MIDIDOS_LIMITER_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define LIM_MOST 512                  /* the longest lookahead, in frames, and one more */
#define LIM_ONE (1u << 24)            /* a gain of 1 */
#define LIM_LOOKAHEAD_S 0.002f
#define LIM_RELEASE_S 0.150f          /* how fast it lets go (a time constant): shorter distorts low notes, longer pumps */

struct mm_limiter {
	unsigned ahead;                   /* the lookahead in frames: how late the sound comes out */
	double letting_go;                /* the part of the way back to 1 taken each frame */
	uint64_t at;                      /* frames taken */
	float held[LIM_MOST][2];          /* the sound waiting */
	unsigned held_at;
	struct { uint64_t at; float need; } low[LIM_MOST]; /* the needs below 1 in the lookahead, rising: the first is the lowest */
	unsigned low_first, low_n;
	double now;                       /* the gain before the average; a float would stop short of 1, its steps are too coarse */
	uint32_t box[LIM_MOST];
	uint64_t sum;
	unsigned box_at;
	/* figures */
	unsigned long limited;            /* frames turned down */
	unsigned long cut;                /* samples cut off all the same: 0, or a mistake here */
	float least;                      /* the lowest gain */
};

static inline void lim_start(struct mm_limiter *l, unsigned rate)
{
	memset(l, 0, sizeof *l);
	l->ahead = (unsigned)(rate * LIM_LOOKAHEAD_S);
	if (l->ahead < 1) l->ahead = 1;
	if (l->ahead > LIM_MOST - 1) l->ahead = LIM_MOST - 1;
	l->letting_go = 1.0 - exp(-1.0 / (LIM_RELEASE_S * rate));
	l->now = l->least = 1;
	for (unsigned i = 0; i <= l->ahead; i++) l->box[i] = LIM_ONE;
	l->sum = (uint64_t)(l->ahead + 1) * LIM_ONE;
}

/* the gain that brings a sample to full scale, 1 when it fits */
static inline float lim_need(float v)
{
	return v > 32767.0f ? 32767.0f / v : v < -32768.0f ? -32768.0f / v : 1.0f;
}

static inline int16_t lim_whole(struct mm_limiter *l, float v)
{
	const int n = (int)(v < 0 ? v - 0.5f : v + 0.5f);
	if (n > 32767) { l->cut++; return 32767; }
	if (n < -32768) { l->cut++; return -32768; }
	return (int16_t)n;
}

/* One frame in, the frame of `ahead` frames ago out. */
static inline void lim_frame(struct mm_limiter *l, float left, float right, int16_t *out)
{
	const unsigned window = l->ahead + 1;
	const uint64_t full = (uint64_t)window * LIM_ONE;
	const float a = lim_need(left), b = lim_need(right), need = a < b ? a : b;

	float *slot = l->held[l->held_at];
	const float was_left = slot[0], was_right = slot[1];
	slot[0] = left;
	slot[1] = right;
	if (++l->held_at == l->ahead) l->held_at = 0;

	const uint64_t at = l->at++;
	if (need == 1.0f && !l->low_n && l->now == 1.0 && l->sum == full) { /* nothing to do, nearly always */
		out[0] = lim_whole(l, was_left);
		out[1] = lim_whole(l, was_right);
		return;
	}
	if (l->low_n && l->low[l->low_first].at + l->ahead < at) { l->low_first = (l->low_first + 1) % LIM_MOST; l->low_n--; }
	if (need < 1.0f) {
		while (l->low_n && l->low[(l->low_first + l->low_n - 1) % LIM_MOST].need >= need) l->low_n--;
		const unsigned end = (l->low_first + l->low_n++) % LIM_MOST;
		l->low[end].at = at;
		l->low[end].need = need;
	}
	const float lowest = l->low_n ? l->low[l->low_first].need : 1.0f;
	l->now += (1.0 - l->now) * l->letting_go;
	if (l->now > 0.9999) l->now = 1.0;   /* the way back ends: 3 steps of 32767 at most, eased by the average */
	if (l->now > lowest) l->now = lowest;

	const uint32_t g = (uint32_t)(l->now * LIM_ONE);
	l->sum += g;
	l->sum -= l->box[l->box_at];
	l->box[l->box_at] = g;
	if (++l->box_at == window) l->box_at = 0;
	const float gain = (float)((double)l->sum / (double)full);
	if (gain < 1.0f) {
		l->limited++;
		if (gain < l->least) l->least = gain;
	}
	out[0] = lim_whole(l, was_left * gain);
	out[1] = lim_whole(l, was_right * gain);
}

#endif
