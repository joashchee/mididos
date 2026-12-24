/* The limiter of the sound path (host/linux/limiter.h): what fits is untouched, what does not is never cut off, and it distorts far
 * less than cutting off does. SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "limiter.h"

#define RATE 48000
#define N (RATE * 3)
static int failed;
static float in[N][2];
static int16_t out[N][2];
static struct mm_limiter l;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed = 1;
}
static void run(void)
{
	lim_start(&l, RATE);
	for (int i = 0; i < N; i++) lim_frame(&l, in[i][0], in[i][1], out[i]);
}
static float noise(void) { return rand() / (float)RAND_MAX * 2 - 1; }

/* what is left of `x` (a sine of `hz` in it) without that sine, against the sine, in dB; over whole periods of the last second */
static double distortion(double hz, double (*x)(int))
{
	double s = 0, c = 0, all = 0;
	for (int i = N - RATE; i < N; i++) {
		const double w = 2 * M_PI * hz * i / RATE, v = x(i);
		s += v * sin(w); c += v * cos(w); all += v * v;
	}
	const double tone = 2 * (s * s + c * c) / RATE;
	return 10 * log10((all - tone) / tone);
}
static double limited(int i) { return out[i][0]; }
static double cut(int i) { return in[i][0] > 32767 ? 32767 : in[i][0] < -32768 ? -32768 : in[i][0]; }

int main(void)
{
	char what[200];
	srand(1);
	/* a program's own sound, full scale and its very ends included, with no MIDI */
	for (int i = 0; i < N; i++) for (int c = 0; c < 2; c++) in[i][c] = (float)(rand() % 65536 - 32768);
	in[5][0] = -32768; in[6][1] = 32767;
	run();
	const int d = (int)l.ahead;
	int same = 1;
	for (int i = d; i < N; i++) for (int c = 0; c < 2; c++) if (out[i][c] != (int)in[i - d][c]) same = 0;
	snprintf(what, sizeof what, "sound that fits comes out bit for bit, %d frames later", d);
	check(what, same && d == 96 && !l.limited && !l.cut);

	/* bursts, single loud samples and steps, up to four times full scale, on one side or both */
	int over = 0;
	for (int round = 0; round < 8; round++) {
		for (int i = 0; i < N; i++) {
			const float a = (i / 700) % 5 == round % 5 ? 131000 : 20000;
			in[i][0] = noise() * a;
			in[i][1] = round & 1 ? noise() * 20000 : in[i][0];
			if (rand() % 3000 == 0) in[i][round & 1] = rand() & 1 ? 131000 : -131000;
			if (round == 7) in[i][0] = (i / 200) & 1 ? 90000 : -90000;
		}
		run();
		over += l.cut != 0;
	}
	check("nothing is cut off: bursts, single samples and steps to four times full scale", !over && l.limited);

	/* the balance of the two sides holds */
	for (int i = 0; i < N; i++) { in[i][0] = 60000 * sinf(2 * M_PI * 440 * i / RATE); in[i][1] = in[i][0] / 4; }
	run();
	int even = 1;
	for (int i = 0; i < N; i++) if (abs(out[i][0] - 4 * out[i][1]) > 4) even = 0;
	check("both sides are turned down alike", even && l.limited);

	/* one loud moment, then it lets go and is exact again */
	for (int i = 0; i < N; i++) in[i][0] = in[i][1] = i >= 9600 && i < 9700 ? 60000 : (float)((i * 37) % 20001 - 10000);
	run();
	int last = 0;
	for (int i = d; i < N; i++) if (out[i][0] != (int)in[i - d][0]) last = i;
	snprintf(what, sizeof what, "after one loud moment it is exact again, %.2f s later", (last - 9700) / (double)RATE);
	check(what, last > 9600 && last < 9700 + 2 * RATE);

	/* a held note half as loud again as full scale */
	const double hz[] = { 50, 100, 440, 2000 };
	for (int k = 0; k < 4; k++) {
		for (int i = 0; i < N; i++) in[i][0] = in[i][1] = (float)(49150 * sin(2 * M_PI * hz[k] * i / RATE));
		run();
		const double a = distortion(hz[k], limited), b = distortion(hz[k], cut);
		snprintf(what, sizeof what, "%4.0f Hz at 1.5 of full scale: distortion %.0f dB, cut off it is %.0f dB", hz[k], a, b);
		check(what, a < b - 15);
	}
	for (int loud = 0; loud < 2; loud++) {
		for (int i = 0; i < N; i++) in[i][0] = in[i][1] = noise() * (loud ? 60000 : 20000);
		const clock_t t = clock();
		for (int r = 0; r < 20; r++) run();
		printf("     cost %s: %.3f %% of one core\n", loud ? "while it works" : "at rest", (clock() - t) / (double)CLOCKS_PER_SEC / (20.0 * N / RATE) * 100);
	}
	return failed;
}
