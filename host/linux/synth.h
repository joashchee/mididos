/* The built-in General MIDI synthesizer (Neumetik MIDI, host/synth): what a DOS program sends to MIDI plays here while no MIDI
 * device takes it. Its own thread renders a little ahead into a ring, and the sound path adds the ring to what the core makes,
 * so the emulation thread only adds samples. Built with MIDIDOS_SYNTH (make SYNTH=1); without it every call does nothing.
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#ifndef MIDIDOS_SYNTH_H
#define MIDIDOS_SYNTH_H

#include <stddef.h>
#include <stdint.h>

/* 1 when this build has the synthesizer */
int mm_synth_built(void);

/* Starts the thread at `rate` frames a second. `bank` (NULL for none) is a SoundFont or DLS file read on a thread of its own at
 * low priority: the synthesizer's own instruments play until it is in, then the bank's from the next note. `say` hears how the
 * reading went, from that thread. 0 when not built in or it could not start. */
int mm_synth_start(unsigned rate, const char *bank, void (*say)(const char *));

/* Before mm_synth_start: the threads beside its own that render voices (0, the usual: none). The sound is the same. */
void mm_synth_cores(unsigned workers);

/* MIDI bytes, from any thread; a message may come over many calls. Bytes taken before mm_synth_start are kept for it. */
void mm_synth_take(const uint8_t *data, size_t n);

/* A MIDI device took over: every note stops (the reverb fades). */
void mm_synth_quiet(void);

/* The sound path: adds the next `frames` stereo frames (interleaved, 16-bit) to `pcm`, and a limiter (limiter.h) turns the sum down where
 * it would pass full scale. What comes out is 2 ms late, the core's sound with it. */
void mm_synth_mix(int16_t *pcm, size_t frames);

/* Ends the thread. */
void mm_synth_stop(void);

/* The bank this build looks for when none is named: FluidR3_GM.sf2 */
#define MM_SYNTH_BANK "FluidR3_GM.sf2"

struct mm_synth_stats {
	unsigned long bytes;          /* MIDI bytes taken */
	unsigned long frames;         /* frames mixed */
	unsigned long short_frames;   /* frames the ring did not have when asked: the thread was late */
	unsigned long limited;        /* frames the limiter turned down */
	unsigned long cut;            /* samples cut off all the same: always 0, or the limiter is wrong */
	float least;                  /* its lowest gain, 1 when it had nothing to do */
	int loudest;                  /* the synthesizer's loudest sample before the limiter; 32767 is full scale */
	unsigned ahead;               /* the frames it renders ahead */
	int bank;                     /* 1 the bank is in, 0 none asked or still reading, -1 it could not be read */
	double bank_s;                /* how long reading it took */
	size_t bank_bytes;            /* what it holds in memory */
	double cpu_s;                 /* its thread's processor time */
};
void mm_synth_stats_get(struct mm_synth_stats *out);

#endif
