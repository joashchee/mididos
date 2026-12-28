// SPDX-License-Identifier: GPL-2.0-or-later
// Runs a DOSBox .conf with the core for the Apple apps: picture, sound, keyboard, mouse, MIDI and figures. One at a time.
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

// Loads the core and the configuration. On failure returns false with the reason in `why`. False with mm_ended() true: the program
// ran and ended before its first picture, so there is nothing to run and nothing went wrong.
bool mm_start(const char *core_path, const char *conf_path, const char *scratch_dir, char *why, size_t why_size);
// Runs until the program ends or mm_stop(). Call on a thread of its own. After it returns, mm_start may be called again.
void mm_run(void);
void mm_stop(void);
bool mm_ended(void);
unsigned mm_sample_rate(void);
// Interleaved stereo for the sound output; what is not there yet is silence. Safe on the audio thread.
void mm_read_audio(int16_t *out, unsigned frames);
// Copies the newest picture (XRGB8888, no padding) into `out`, which holds MM_PICTURE_MAX bytes. False if none is newer.
bool mm_read_picture(void *out, unsigned *width, unsigned *height);
struct mm_figures mm_figures_now(void);

// Input, from any thread. `key` is a libretro RETROK_ code. Buttons: 0 left, 1 right, 2 middle.
void mm_send_key(unsigned key, bool down);
void mm_send_mouse_move(int dx, int dy);
void mm_send_mouse_button(int button, bool down);
// Direct mouse (the Mac): the DOS pointer goes where this computer's pointer is over the picture, given by mm_send_mouse_at as
// fractions of the picture from its top left. Set before mm_start; off, mm_send_mouse_move moves it (a drag on iPad and iPhone).
void mm_set_direct_mouse(bool direct);
void mm_send_mouse_at(double x, double y);
// Releases every key and button that is down (the window lost the keyboard).
void mm_release_all(void);

// MIDI. Set before mm_start; with no `out`, the program has no MIDI. `out` is called on the emulation thread.
typedef void (*mm_midi_out)(void *context, const uint8_t *data, size_t length);
void mm_set_midi(mm_midi_out out, void *context);
// Bytes that arrived from a MIDI device, from any thread.
void mm_midi_received(const uint8_t *data, size_t length);
