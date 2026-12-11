/* MIDI out (midi.h).
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef MIDIDOS_ALSA
#include <alsa/asoundlib.h>
#endif
#include "midi.h"

/* ---- the queue ---- */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;
static pthread_t sender;
static uint8_t queue[MM_MIDI_QUEUE];
static size_t head, held;
static unsigned long lost;
static int running, stopping;
static mm_midi_send send_to_device;
static void *device_handle;

static void *send_queued(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&lock);
	for (;;) {
		while (!held && !stopping) pthread_cond_wait(&more, &lock);
		if (!held) break;
		uint8_t chunk[256];
		size_t n = held < sizeof chunk ? held : sizeof chunk;
		for (size_t i = 0; i < n; i++) chunk[i] = queue[(head + i) % MM_MIDI_QUEUE];
		head = (head + n) % MM_MIDI_QUEUE;
		held -= n;
		pthread_mutex_unlock(&lock);
		size_t sent = 0;
		while (sent < n) {
			long took = send_to_device(device_handle, chunk + sent, n - sent);
			if (took <= 0) break;
			sent += (size_t)took;
		}
		pthread_mutex_lock(&lock);
		lost += n - sent;
	}
	pthread_mutex_unlock(&lock);
	return NULL;
}

int mm_midi_start(mm_midi_send send, void *to)
{
	if (running) return 0;
	send_to_device = send;
	device_handle = to;
	head = held = 0;
	lost = 0;
	stopping = 0;
	if (pthread_create(&sender, NULL, send_queued, NULL)) return 0;
	running = 1;
	return 1;
}

int mm_midi_put(uint8_t byte)
{
	if (!running) return 0;
	pthread_mutex_lock(&lock);
	int room = held < MM_MIDI_QUEUE;
	if (room) {
		queue[(head + held++) % MM_MIDI_QUEUE] = byte;
		pthread_cond_signal(&more);
	} else lost++;
	pthread_mutex_unlock(&lock);
	return room;
}

unsigned long mm_midi_stop(void)
{
	if (!running) return 0;
	pthread_mutex_lock(&lock);
	stopping = 1;
	pthread_cond_signal(&more);
	pthread_mutex_unlock(&lock);
	pthread_join(sender, NULL);
	running = 0;
	return lost;
}

/* ---- the device ---- */
static int file_out = -1;

static long send_file(void *unused, const uint8_t *data, size_t n)
{
	(void)unused;
	return (long)write(file_out, data, n);
}

#ifdef MIDIDOS_ALSA
static snd_rawmidi_t *raw_out;

static long send_raw(void *to, const uint8_t *data, size_t n)
{
	return (long)snd_rawmidi_write(to, data, n);
}

/* the first USB sound or MIDI device that has a MIDI output (the kernel's driver for class-compliant ones is "USB-Audio") */
static int find_usb(char *name, size_t size)
{
	int card = -1, found = 0;
	while (!found && !snd_card_next(&card) && card >= 0) {
		char ctl_name[16];
		snprintf(ctl_name, sizeof ctl_name, "hw:%d", card);
		snd_ctl_t *ctl;
		if (snd_ctl_open(&ctl, ctl_name, 0) < 0) continue;
		snd_ctl_card_info_t *about;
		snd_ctl_card_info_alloca(&about);
		int usb = !snd_ctl_card_info(ctl, about) && !strcmp(snd_ctl_card_info_get_driver(about), "USB-Audio");
		int dev = -1;
		while (usb && !found && !snd_ctl_rawmidi_next_device(ctl, &dev) && dev >= 0) {
			snd_rawmidi_info_t *info;
			snd_rawmidi_info_alloca(&info);
			snd_rawmidi_info_set_device(info, (unsigned)dev);
			snd_rawmidi_info_set_subdevice(info, 0);
			snd_rawmidi_info_set_stream(info, SND_RAWMIDI_STREAM_OUTPUT);
			if (!snd_ctl_rawmidi_info(ctl, info)) {
				snprintf(name, size, "hw:%d,%d,0", card, dev);
				found = 1;
			}
		}
		snd_ctl_close(ctl);
	}
	return found;
}
#endif

int mm_midi_open(const char *device, char *opened, size_t size)
{
	*opened = 0;
	if (device && !strcmp(device, "none")) return 0;
	const char *file = getenv("MIDIDOS_MIDI_FILE");
	if (file && *file) {
		file_out = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (file_out < 0 || !mm_midi_start(send_file, NULL)) {
			snprintf(opened, size, "cannot write %s: %s", file, strerror(errno));
			if (file_out >= 0) close(file_out);
			file_out = -1;
			return 0;
		}
		snprintf(opened, size, "%s", file);
		return 1;
	}
#ifdef MIDIDOS_ALSA
	char found[32];
	if (!device) {
		if (!find_usb(found, sizeof found)) return 0;
		device = found;
	}
	/* not waiting to open, so that a device another program holds is refused at once; sending may wait, on its own thread */
	int r = snd_rawmidi_open(NULL, &raw_out, device, SND_RAWMIDI_NONBLOCK);
	if (r >= 0) r = snd_rawmidi_nonblock(raw_out, 0);
	if (r >= 0 && !mm_midi_start(send_raw, raw_out)) r = -EAGAIN;
	if (r < 0) {
		snprintf(opened, size, "cannot open MIDI device %s: %s", device, snd_strerror(r));
		if (raw_out) snd_rawmidi_close(raw_out);
		raw_out = NULL;
		return 0;
	}
	snprintf(opened, size, "%s", device);
	return 1;
#else
	if (device) snprintf(opened, size, "this build has no MIDI");
	return 0;
#endif
}

unsigned long mm_midi_close(void)
{
	unsigned long n = mm_midi_stop();
#ifdef MIDIDOS_ALSA
	if (raw_out) {
		snd_rawmidi_drain(raw_out);
		snd_rawmidi_close(raw_out);
		raw_out = NULL;
	}
#endif
	if (file_out >= 0) close(file_out);
	file_out = -1;
	return n;
}
