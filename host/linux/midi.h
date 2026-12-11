/* MIDI out: finds a USB MIDI device and sends to it without ever making the emulator wait.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The DOS program's bytes go into a queue; a thread of its own sends them, and only that thread waits for the device. */
#ifndef MIDIDOS_MIDI_H
#define MIDIDOS_MIDI_H

#include <stddef.h>
#include <stdint.h>

#define MM_MIDI_QUEUE 65536     /* bytes: about 20 seconds at MIDI's own speed, enough for a large SysEx dump */

/* Opens the output and starts sending. `device` is an ALSA raw MIDI name; NULL looks for a USB MIDI device; "none" opens nothing.
 * MIDIDOS_MIDI_FILE in the environment names a file that takes the bytes instead, for testing without a device.
 * Fills `opened` with what was opened, or with why nothing was ("" when there was nothing to open). 1 when open. */
int mm_midi_open(const char *device, char *opened, size_t size);

/* Sends what is queued, then closes. Returns how many bytes were lost (queue full, or the device gone). */
unsigned long mm_midi_close(void);

/* Queues a byte. Never waits for the device. 0 when it is not open or the queue is full. */
int mm_midi_put(uint8_t byte);

/* The queue on its own, for the test: `send` may wait, and returns how many bytes it took, or 0 or less when it cannot. */
typedef long (*mm_midi_send)(void *to, const uint8_t *data, size_t n);
int mm_midi_start(mm_midi_send send, void *to);
unsigned long mm_midi_stop(void);

#endif
