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

/* a device that can be plugged and pulled: it takes what is sent and gives what the test puts in it */
static pthread_mutex_t usb = PTHREAD_MUTEX_INITIALIZER;
static int plugged, opens, closes, send_fails;
static uint8_t sent[64], to_play[64];
static size_t n_sent, n_to_play;

static int usb_open(void *c, char *name, size_t size)
{
	(void)c;
	pthread_mutex_lock(&usb);
	int got = plugged ? MM_MIDI_OUT | MM_MIDI_IN : 0;
	if (got) { opens++; snprintf(name, size, "pretend"); }
	pthread_mutex_unlock(&usb);
	return got;
}
static int usb_there(void *c) { (void)c; pthread_mutex_lock(&usb); int p = plugged; pthread_mutex_unlock(&usb); return p; }
static long usb_send(void *c, const uint8_t *d, size_t n)
{
	(void)c;
	pthread_mutex_lock(&usb);
	long took = send_fails || !plugged ? -1 : (long)n;
	if (took > 0 && n_sent + n <= sizeof sent) { memcpy(sent + n_sent, d, n); n_sent += n; }
	pthread_mutex_unlock(&usb);
	return took;
}
static long usb_receive(void *c, uint8_t *d, size_t n, int ms)
{
	(void)c; (void)n;
	pthread_mutex_lock(&usb);
	long got = plugged ? (long)n_to_play : -1;
	if (got > 0) { memcpy(d, to_play, n_to_play); n_to_play = 0; }
	pthread_mutex_unlock(&usb);
	if (!got) usleep((useconds_t)ms * 1000);
	return got;
}
static void usb_close(void *c) { (void)c; pthread_mutex_lock(&usb); closes++; pthread_mutex_unlock(&usb); }
static const struct mm_midi_device pretend = { usb_open, usb_there, usb_send, usb_receive, usb_close };

static char news[400];
static void hear(const char *s) { pthread_mutex_lock(&usb); strncat(news, s, sizeof news - strlen(news) - 2); strcat(news, ";"); pthread_mutex_unlock(&usb); }
static void plug(int in) { pthread_mutex_lock(&usb); plugged = in; pthread_mutex_unlock(&usb); }
static int count(const int *what) { pthread_mutex_lock(&usb); int n = *what; pthread_mutex_unlock(&usb); return n; }
static int wait_for(const int *what, int n) { for (int i = 0; i < 200 && count(what) < n; i++) usleep(10000); return count(what) >= n; }
static size_t sent_now(void) { pthread_mutex_lock(&usb); size_t n = n_sent; pthread_mutex_unlock(&usb); return n; }

static void test_plugging(void)
{
	char name[64];
	int there = mm_midi_watch(&pretend, NULL, 50, name, sizeof name, hear);
	check("with nothing plugged in it starts, and says so", there == 0);
	check("what is sent then is taken and goes nowhere", mm_midi_put(0x90));
	usleep(100000);

	plug(1);
	check("a device plugged in later is opened", wait_for(&opens, 1));
	mm_midi_put(0x91);
	for (int i = 0; i < 200 && !sent_now(); i++) usleep(10000);
	check("and gets what is sent from then on", sent_now() == 1 && sent[0] == 0x91);
	pthread_mutex_lock(&usb);
	memcpy(to_play, "\x90\x3c\x40", 3);
	n_to_play = 3;
	pthread_mutex_unlock(&usb);
	uint8_t in[8];
	int n = 0;
	for (int i = 0; i < 200 && n < 3; i++) { while (n < 8 && mm_midi_get(&in[n])) n++; usleep(10000); }
	check("what it plays arrives, in order", n == 3 && in[0] == 0x90 && in[1] == 0x3c && in[2] == 0x40);

	plug(0);
	check("a device pulled out is closed", wait_for(&closes, 1));
	check("sending then does not fail or wait", mm_midi_put(0x92));
	plug(1);
	check("and it is opened again when it comes back", wait_for(&opens, 2));
	check("each change was said", strstr(news, "plugged in: pretend;MIDI device pulled out;MIDI device plugged in") != NULL);
	mm_midi_close();
	check("closing closes the device", count(&closes) == 2);
}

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
	test_plugging();
	return failed;
}
