/* The built-in synthesizer's thread and ring (host/linux/synth.c) with Neumetik MIDI behind it, on this computer.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "synth.h"

static int failed;
static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed = 1;
}

static int lowest;

/* mixes `frames` as the sound path would, in batches of 800, giving the thread a moment between them; the loudest sample */
static int play(size_t frames, int16_t base)
{
	static int16_t pcm[800 * 2];
	int loudest = 0;
	lowest = 32767;
	for (size_t done = 0; done < frames; done += 800) {
		for (int i = 0; i < 800 * 2; i++) pcm[i] = base;
		mm_synth_mix(pcm, 800);
		for (int i = 0; i < 800 * 2; i++) {
			const int a = abs(pcm[i] - base);
			if (a > loudest) loudest = a;
			if (pcm[i] < lowest) lowest = pcm[i];
		}
		usleep(2000);
	}
	return loudest;
}

int main(void)
{
	check("built in", mm_synth_built());
	const uint8_t early[] = { 0x91, 64, 100 }, early_off[] = { 0x81, 64, 0 };
	mm_synth_take(early, 3);                                                /* the core runs DOS before the rate is known */
	check("starts", mm_synth_start(48000));
	usleep(20000);
	check("a note sent before the start is kept and sounds", play(9600, 0) > 300);
	mm_synth_take(early_off, 3);
	play(96000, 0);
	check("silent once it is let go", play(9600, 0) < 3);
	const uint8_t note[] = { 0x90, 60, 100 };
	for (size_t i = 0; i < sizeof note; i++) mm_synth_take(note + i, 1);   /* a byte at a time, as a DOS program sends */
	usleep(20000);
	check("a note sent a byte at a time sounds", play(9600, 0) > 300);
	check("and is added to the core's sound, clipped at full scale rather than wrapped", play(4800, 32000) > 0 && lowest > 0);
	mm_synth_quiet();
	play(96000, 0);                                                         /* the reverb fades */
	check("quiet when a device takes over", play(4800, 0) < 3);
	mm_synth_stop();
	struct mm_synth_stats s;
	mm_synth_stats_get(&s);
	check("the figures: bytes taken, frames mixed, how far ahead", s.bytes == 9 && s.frames > 100000 && s.ahead == 1792 && s.loudest > 300);
	printf("     %lu of %lu frames late, %lu clipped, loudest %d, %.3f s of processor time\n", s.short_frames, s.frames, s.clipped,
	       s.loudest, s.cpu_s);
	return failed;
}
