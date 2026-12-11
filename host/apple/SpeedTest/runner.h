// SPDX-License-Identifier: GPL-2.0-or-later
// Runs one DOSBox .conf with the core, for measuring speed: picture, sound and figures, no input. One run in a process.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// an enum, not a #define: Swift does not see a macro that multiplies
enum { MM_PICTURE_MAX = 1600 * 1200 * 4 };

struct mm_figures {
	double seconds;         // since the run started
	double cpu_seconds;     // processor time the whole process used in that time, all threads
	unsigned long frames;   // pictures the core made
	unsigned long underruns;// times the sound ran out
};

// Loads the core and the configuration. On failure returns false with the reason in `why`.
bool mm_start(const char *core_path, const char *conf_path, const char *scratch_dir, char *why, size_t why_size);
// Runs until the program ends or mm_stop(). Call on a thread of its own.
void mm_run(void);
void mm_stop(void);
bool mm_ended(void);
unsigned mm_sample_rate(void);
// Interleaved stereo for the sound output; what is not there yet is silence. Safe on the audio thread.
void mm_read_audio(int16_t *out, unsigned frames);
// Copies the newest picture (XRGB8888, no padding) into `out`, which holds MM_PICTURE_MAX bytes. False if none is newer.
bool mm_read_picture(void *out, unsigned *width, unsigned *height);
struct mm_figures mm_figures_now(void);
