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

static void told(const char *line) { printf("     %s\n", line); }

/* test_synth [BANK 1|-1]: with a bank to read, and whether it should be read */
int main(int argc, char **argv)
{
	const char *bank = argc > 2 ? argv[1] : NULL;
	const int expect = argc > 2 ? atoi(argv[2]) : 0;
	check("built in", mm_synth_built());
	const uint8_t early[] = { 0x91, 64, 100 }, early_off[] = { 0x81, 64, 0 };
	mm_synth_take(early, 3);                                                /* the core runs DOS before the rate is known */
	check("starts", mm_synth_start(48000, bank, told));
	usleep(20000);
	check("a note sent before the start is kept and sounds", play(9600, 0) > 300);
	mm_synth_take(early_off, 3);
	play(96000, 0);
	check("silent once it is let go", play(9600, 0) < 3);
	const uint8_t note[] = { 0x90, 60, 100 };
	for (size_t i = 0; i < sizeof note; i++) mm_synth_take(note + i, 1);   /* a byte at a time, as a DOS program sends */
	usleep(20000);
	check("a note sent a byte at a time sounds", play(9600, 0) > 300);
	play(800, 32000);                                                       /* the limiter's 2 ms of the quiet before */
	check("and is added to the core's sound, held under full scale rather than wrapped", play(4800, 32000) > 0 && lowest > 0);
	mm_synth_quiet();
	play(96000, 0);                                                         /* the reverb fades */
	check("quiet when a device takes over", play(4800, 0) < 3);
	struct mm_synth_stats s;
	if (bank) {
		for (int i = 0; i < 300; i++) {                                     /* up to 30 s */
			mm_synth_stats_get(&s);
			if (s.bank) break;
			play(4800, 0);
		}
		check(expect > 0 ? "the bank is read, and held in memory" : "a bank that cannot be read is said so",
		      expect > 0 ? s.bank == 1 && s.bank_bytes > 100000000 : s.bank == -1);
		const uint8_t strings[] = { 0xc2, 48, 0x92, 55, 100 };
		mm_synth_take(strings, sizeof strings);
		check(expect > 0 ? "a note after it plays the bank's instrument" : "and the synthesizer's own instruments still play",
		      play(9600, 0) > 300);
	}
	uint8_t many[1 + 40 * 2] = { 0x93 };                                    /* far more than fits: 40 keys as hard as they go */
	for (int k = 0; k < 40; k++) { many[1 + 2 * k] = (uint8_t)(36 + k); many[2 + 2 * k] = 127; }
	mm_synth_stats_get(&s);
	const unsigned long before = s.limited;
	mm_synth_take(many, sizeof many);
	const int peak = play(48000, 0);
	mm_synth_stop();
	mm_synth_stats_get(&s);
	check("40 keys at once pass full scale and are turned down, nothing cut off", s.loudest > 32767 && s.limited > before && peak <= 32768 && peak > 30000 && !s.cut);
	check("the figures: bytes taken, frames mixed, how far ahead", s.bytes >= 9 && s.frames > 100000 && s.ahead == 1792 && s.loudest > 300);
	printf("     %lu of %lu frames late, %lu turned down (to %.2f), loudest %d, %.3f s of processor time\n", s.short_frames, s.frames, s.limited,
	       s.least, s.loudest, s.cpu_s);
	return failed;
}
