/* MIDI in and out through a USB MIDI device, which may be plugged in or pulled out while a program runs.
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
 *
 * Out: the DOS program's bytes go into a queue; a thread of its own sends them, and only that thread waits for the device.
 * In: a second thread watches for the device, reads what it sends into a queue, and opens it again after it was pulled. */
#ifndef MIDIDOS_MIDI_H
#define MIDIDOS_MIDI_H

#include <stddef.h>
#include <stdint.h>

#define MM_MIDI_QUEUE 65536     /* bytes out: about 20 seconds at MIDI's own speed, enough for a large SysEx dump */
#define MM_MIDI_IN_QUEUE 4096   /* bytes in: over a second */

#define MM_MIDI_OUT 1
#define MM_MIDI_IN  2

/* What the MIDI threads saw, for the run report. Times are microseconds. */
struct mm_midi_stats {
	unsigned long out_bytes, out_writes, out_lost, out_queue_max, out_worst_us, out_total_us;
	unsigned long in_bytes, in_dropped, in_taken, in_wait_total_us, in_wait_worst_us;   /* the wait is from arriving to the core taking it */
	unsigned long plugs, pulls;
};
void mm_midi_stats_get(struct mm_midi_stats *out);

/* Starts MIDI. `device` is an ALSA raw MIDI name; NULL looks for a USB MIDI device; "none" opens nothing.
 * MIDIDOS_MIDI_FILE in the environment names a file that takes what is sent, and MIDIDOS_MIDI_IN_FILE one whose bytes arrive
 * as if played, for testing without a device. `say` hears of a device plugged in or pulled later (from another thread).
 * Returns 0 when there will never be MIDI ("none", or a build without it). Otherwise 1: `*there` says which directions have a
 * device now (MM_MIDI_OUT, MM_MIDI_IN; 0 is waiting for one), and `opened` names it, or says why a named one did not open. */
int mm_midi_open(const char *device, int *there, char *opened, size_t size, void (*say)(const char *));

/* What takes the bytes while no device does (the built-in synthesizer), from the sending thread; `quiet` is called once when a
 * device takes over again. Set before mm_midi_open. */
void mm_midi_set_fallback(void (*take)(const uint8_t *data, size_t n), void (*quiet)(void));

/* Sends what is queued, then closes. Returns how many bytes were lost (queue full, or the device failing). */
unsigned long mm_midi_close(void);

/* Queues a byte to send. Never waits for the device. 0 when MIDI is not running or the queue is full.
 * With no device plugged in the byte goes to the fallback, or nowhere. */
int mm_midi_put(uint8_t byte);

/* Takes the next byte that arrived. Never waits. 0 when there is none. */
int mm_midi_get(uint8_t *byte);

/* The queue on its own, for the test: `send` may wait, and returns how many bytes it took, or 0 or less when it cannot. */
typedef long (*mm_midi_send)(void *to, const uint8_t *data, size_t n);
int mm_midi_start(mm_midi_send send, void *to);
unsigned long mm_midi_stop(void);

/* A device that may come and go: ALSA, the testing files, or the test's own. */
struct mm_midi_device {
	int (*open)(void *ctx, char *name, size_t size);            /* MM_MIDI_OUT | MM_MIDI_IN of what opened; 0: none there */
	int (*there)(void *ctx);                                    /* the open one is still plugged in */
	long (*send)(void *ctx, const uint8_t *data, size_t n);     /* may wait; 0 or less: it failed */
	long (*receive)(void *ctx, uint8_t *data, size_t n, int ms);/* waits up to `ms` for input; below 0: it failed */
	void (*close)(void *ctx);
};
/* Opens `device` if it is there, and watches it from then on, looking again every `look_ms` while it is not. Returns what
 * opened, as `open` does. */
int mm_midi_watch(const struct mm_midi_device *device, void *ctx, int look_ms, char *opened, size_t size, void (*say)(const char *));

#endif
