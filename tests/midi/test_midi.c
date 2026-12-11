/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "midi.h"

static int failed;
static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed = 1;
}

/* a device that takes nothing until let go, then a few bytes at a time */
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static uint8_t got[MM_MIDI_QUEUE * 2];
static size_t n_got;
static long slow(void *unused, const uint8_t *d, size_t n)
{
	(void)unused;
	pthread_mutex_lock(&gate);
	if (n > 7) n = 7;
	memcpy(got + n_got, d, n);
	n_got += n;
	pthread_mutex_unlock(&gate);
	return (long)n;
}
static long gone(void *unused, const uint8_t *d, size_t n) { (void)unused; (void)d; (void)n; return -1; }

int main(void)
{
	alarm(10);     /* a queue that waits for the device would hang here */
	check("nothing is taken before it is open", !mm_midi_put(0x90));

	pthread_mutex_lock(&gate);
	mm_midi_start(slow, NULL);
	size_t taken = 0;
	for (size_t i = 0; i < MM_MIDI_QUEUE + 1000; i++) taken += (size_t)mm_midi_put((uint8_t)(i % 251));
	check("a device that takes nothing does not make the program wait", 1);
	check("a full queue refuses", taken >= MM_MIDI_QUEUE && taken < MM_MIDI_QUEUE + 1000);
	pthread_mutex_unlock(&gate);
	unsigned long lost = mm_midi_stop();
	int in_order = n_got == taken;
	for (size_t i = 0; in_order && i < n_got; i++) in_order = got[i] == i % 251;
	check("closing sends everything queued, in order", in_order);
	check("and says how much did not fit", lost == MM_MIDI_QUEUE + 1000 - taken);

	mm_midi_start(gone, NULL);
	for (int i = 0; i < 100; i++) mm_midi_put(0xfe);
	check("a device that has gone loses its bytes and does not hang", mm_midi_stop() == 100);
	return failed;
}
