/* MIDI in and out (midi.h).
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef MIDIDOS_ALSA
#include <alsa/asoundlib.h>
#endif
#include <time.h>
#include "midi.h"

static struct mm_midi_stats st;        /* guarded by `lock`, like the queues */

static unsigned long now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long)(t.tv_sec * 1000000UL + t.tv_nsec / 1000);
}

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
			const unsigned long began = now_us();
			long took = send_to_device(device_handle, chunk + sent, n - sent);
			const unsigned long spent = now_us() - began;
			pthread_mutex_lock(&lock);
			st.out_writes++;
			st.out_total_us += spent;
			if (spent > st.out_worst_us) st.out_worst_us = spent;
			if (took > 0) st.out_bytes += (unsigned long)took;
			pthread_mutex_unlock(&lock);
			if (took <= 0) break;
			sent += (size_t)took;
		}
		pthread_mutex_lock(&lock);
		lost += n - sent;
		st.out_lost += n - sent;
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
	memset(&st, 0, sizeof st);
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
		if (held > st.out_queue_max) st.out_queue_max = held;
		pthread_cond_signal(&more);
	} else { lost++; st.out_lost++; }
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

/* ---- a device that comes and goes ---- */
static const struct mm_midi_device *dev;
static void *dev_ctx;
static pthread_mutex_t dev_lock = PTHREAD_MUTEX_INITIALIZER;   /* held to open, close and send; only the watcher opens and closes */
static int dev_open;               /* the directions that are open, 0 when there is no device */
static int dev_failed;             /* a send failed: the watcher closes it and looks again */
static pthread_t watcher;
static int watching, watch_stop, look_every_ms;
static void (*tell)(const char *);

static uint8_t in_queue[MM_MIDI_IN_QUEUE];
static unsigned long in_stamp[MM_MIDI_IN_QUEUE];     /* when each byte arrived */
static size_t in_head, in_held;

static void (*fallback)(const uint8_t *data, size_t n);
static void (*fallback_quiet)(void);
static int fell_back;              /* the fallback had bytes since a device last took them; only the sending thread uses it */

void mm_midi_set_fallback(void (*take)(const uint8_t *data, size_t n), void (*quiet)(void))
{
	fallback = take;
	fallback_quiet = quiet;
}

static long send_to_open_device(void *unused, const uint8_t *data, size_t n)
{
	(void)unused;
	pthread_mutex_lock(&dev_lock);
	long took = (long)n;           /* with nothing plugged in, what is sent goes to the fallback, or nowhere */
	const int to_device = (dev_open & MM_MIDI_OUT) && !dev_failed;
	if (to_device) {
		took = dev->send(dev_ctx, data, n);
		if (took <= 0) dev_failed = 1;
	}
	pthread_mutex_unlock(&dev_lock);
	if (to_device && fell_back) {
		if (fallback_quiet) fallback_quiet();
		fell_back = 0;
	} else if (!to_device && fallback) {
		fallback(data, n);
		fell_back = 1;
	}
	return took;
}

static void keep(const uint8_t *data, size_t n)
{
	pthread_mutex_lock(&lock);
	const unsigned long at = now_us();
	for (size_t i = 0; i < n; i++) {
		if (in_held >= MM_MIDI_IN_QUEUE) { st.in_dropped += n - i; break; }
		in_stamp[(in_head + in_held) % MM_MIDI_IN_QUEUE] = at;
		in_queue[(in_head + in_held++) % MM_MIDI_IN_QUEUE] = data[i];
		st.in_bytes++;
	}
	pthread_mutex_unlock(&lock);
}

int mm_midi_get(uint8_t *byte)
{
	pthread_mutex_lock(&lock);
	int any = in_held > 0;
	if (any) {
		*byte = in_queue[in_head];
		const unsigned long waited = now_us() - in_stamp[in_head];
		st.in_taken++;
		st.in_wait_total_us += waited;
		if (waited > st.in_wait_worst_us) st.in_wait_worst_us = waited;
		in_head = (in_head + 1) % MM_MIDI_IN_QUEUE;
		in_held--;
	}
	pthread_mutex_unlock(&lock);
	return any;
}

static int stop_asked(void)
{
	pthread_mutex_lock(&lock);
	int stop = watch_stop;
	pthread_mutex_unlock(&lock);
	return stop;
}

static void nap(int ms)
{
	usleep((useconds_t)ms * 1000);
}

static void *watch(void *unused)
{
	(void)unused;
	int waited = 0;
	while (!stop_asked()) {
		pthread_mutex_lock(&dev_lock);
		const int open_now = dev_open;
		int failed = dev_failed;
		pthread_mutex_unlock(&dev_lock);
		if (!open_now) {
			if (waited < look_every_ms) { nap(20); waited += 20; continue; }
			waited = 0;
			char name[160] = "";
			pthread_mutex_lock(&dev_lock);
			dev_failed = 0;
			dev_open = dev->open(dev_ctx, name, sizeof name);
			const int got = dev_open;
			pthread_mutex_unlock(&dev_lock);
			if (got && tell) {
				char line[200];
				pthread_mutex_lock(&lock);
				st.plugs++;
				pthread_mutex_unlock(&lock);
				snprintf(line, sizeof line, "MIDI device plugged in: %s", name);
				tell(line);
			}
			continue;
		}
		if (!failed && (open_now & MM_MIDI_IN)) {
			uint8_t data[256];
			long n = dev->receive(dev_ctx, data, sizeof data, 20);
			if (n > 0) keep(data, (size_t)n);
			else if (n < 0) failed = 1;
		} else if (!failed) nap(20);
		/* an output-only device says nothing when pulled, so ask now and then */
		if (!failed && (waited += 20) >= look_every_ms) {
			waited = 0;
			failed = !dev->there(dev_ctx);
		}
		if (failed) {
			pthread_mutex_lock(&dev_lock);
			dev->close(dev_ctx);
			dev_open = dev_failed = 0;
			pthread_mutex_unlock(&dev_lock);
			waited = 0;
			pthread_mutex_lock(&lock);
			st.pulls++;
			pthread_mutex_unlock(&lock);
			if (tell) tell("MIDI device pulled out");
		}
	}
	return NULL;
}

int mm_midi_watch(const struct mm_midi_device *device, void *ctx, int look_ms, char *opened, size_t size, void (*say)(const char *))
{
	*opened = 0;
	if (watching || running) return 0;
	dev = device;
	dev_ctx = ctx;
	tell = say;
	look_every_ms = look_ms;
	watch_stop = dev_failed = 0;
	in_head = in_held = 0;
	dev_open = dev->open(dev_ctx, opened, size);
	const int there = dev_open;
	if (!mm_midi_start(send_to_open_device, NULL)) return 0;
	if (there) st.plugs++;
	if (pthread_create(&watcher, NULL, watch, NULL)) return there;
	watching = 1;
	return there;
}

/* ---- the testing files ---- */
static const char *file_to, *file_from;
static int file_out = -1, file_in = -1;

static int file_open(void *unused, char *name, size_t size)
{
	(void)unused;
	int got = 0;
	if (file_to) {
		file_out = open(file_to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (file_out >= 0) { got |= MM_MIDI_OUT; snprintf(name, size, "%s", file_to); }
		else snprintf(name, size, "cannot write %s: %s", file_to, strerror(errno));
	}
	if (file_from) {
		file_in = open(file_from, O_RDONLY | O_NONBLOCK);
		if (file_in >= 0) { got |= MM_MIDI_IN; if (!file_to) snprintf(name, size, "%s", file_from); }
	}
	return got;
}

static int file_there(void *unused) { (void)unused; return 1; }

static long file_send(void *unused, const uint8_t *data, size_t n)
{
	(void)unused;
	return (long)write(file_out, data, n);
}

/* a pipe gives what is written to it; a file gives its bytes once */
static long file_receive(void *unused, uint8_t *data, size_t n, int ms)
{
	(void)unused;
	long got = (long)read(file_in, data, n);
	if (got > 0) return got;
	nap(ms);
	return 0;
}

static void file_close(void *unused)
{
	(void)unused;
	if (file_out >= 0) close(file_out);
	if (file_in >= 0) close(file_in);
	file_out = file_in = -1;
}

static const struct mm_midi_device files = { file_open, file_there, file_send, file_receive, file_close };

#ifdef MIDIDOS_ALSA
/* ---- ALSA ---- */
static snd_rawmidi_t *raw_out, *raw_in;
static const char *wanted;         /* the name --midi gave, or NULL to look for one */
static char using_name[32];

static void quiet(const char *file, int line, const char *function, int err, const char *fmt, ...) {}

/* the first USB sound or MIDI device that has a MIDI port (the kernel's driver for class-compliant ones is "USB-Audio") */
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
		int d = -1;
		while (usb && !found && !snd_ctl_rawmidi_next_device(ctl, &d) && d >= 0) {
			snd_rawmidi_info_t *info;
			snd_rawmidi_info_alloca(&info);
			snd_rawmidi_info_set_device(info, (unsigned)d);
			snd_rawmidi_info_set_subdevice(info, 0);
			snd_rawmidi_info_set_stream(info, SND_RAWMIDI_STREAM_OUTPUT);
			int out = !snd_ctl_rawmidi_info(ctl, info);
			snd_rawmidi_info_set_stream(info, SND_RAWMIDI_STREAM_INPUT);
			if (out || !snd_ctl_rawmidi_info(ctl, info)) {
				snprintf(name, size, "hw:%d,%d,0", card, d);
				found = 1;
			}
		}
		snd_ctl_close(ctl);
	}
	return found;
}

static int alsa_open(void *unused, char *name, size_t size)
{
	(void)unused;
	const char *device = wanted;
	if (!device) {
		if (!find_usb(using_name, sizeof using_name)) return 0;
		device = using_name;
	}
	/* not waiting to open, so that a device another program holds is refused at once; sending may wait, on its own thread */
	int out = snd_rawmidi_open(NULL, &raw_out, device, SND_RAWMIDI_NONBLOCK);
	if (out >= 0) snd_rawmidi_nonblock(raw_out, 0);
	else raw_out = NULL;
	if (snd_rawmidi_open(&raw_in, NULL, device, SND_RAWMIDI_NONBLOCK) < 0) raw_in = NULL;
	if (!raw_out && !raw_in) {
		snprintf(name, size, "cannot open MIDI device %s: %s", device, snd_strerror(out));
		return 0;
	}
	snprintf(name, size, "%s", device);
	return (raw_out ? MM_MIDI_OUT : 0) | (raw_in ? MM_MIDI_IN : 0);
}

static int alsa_there(void *unused)
{
	(void)unused;
	snd_rawmidi_info_t *info;
	snd_rawmidi_info_alloca(&info);
	return !snd_rawmidi_info(raw_out ? raw_out : raw_in, info);
}

static long alsa_send(void *unused, const uint8_t *data, size_t n)
{
	(void)unused;
	return (long)snd_rawmidi_write(raw_out, data, n);
}

static long alsa_receive(void *unused, uint8_t *data, size_t n, int ms)
{
	(void)unused;
	struct pollfd fds[4];
	int count = snd_rawmidi_poll_descriptors(raw_in, fds, 4);
	if (count <= 0) return -1;
	if (poll(fds, (nfds_t)count, ms) <= 0) return 0;
	unsigned short events = 0;
	snd_rawmidi_poll_descriptors_revents(raw_in, fds, (unsigned)count, &events);
	if (events & (POLLERR | POLLHUP | POLLNVAL)) return -1;
	long got = (long)snd_rawmidi_read(raw_in, data, n);
	return got == -EAGAIN ? 0 : got;
}

static void alsa_close(void *unused)
{
	(void)unused;
	if (raw_out) {
		snd_rawmidi_drain(raw_out);
		snd_rawmidi_close(raw_out);
	}
	if (raw_in) snd_rawmidi_close(raw_in);
	raw_out = raw_in = NULL;
}

static const struct mm_midi_device alsa = { alsa_open, alsa_there, alsa_send, alsa_receive, alsa_close };
#endif

int mm_midi_open(const char *device, int *there, char *opened, size_t size, void (*say)(const char *))
{
	*opened = 0;
	*there = 0;
	if (device && !strcmp(device, "none")) return 0;
	file_to = getenv("MIDIDOS_MIDI_FILE");
	file_from = getenv("MIDIDOS_MIDI_IN_FILE");
	if (file_to && !*file_to) file_to = NULL;
	if (file_from && !*file_from) file_from = NULL;
	if (file_to || file_from) {
		*there = mm_midi_watch(&files, NULL, 1000, opened, size, say);
		return running;
	}
#ifdef MIDIDOS_ALSA
	wanted = device;
	snd_lib_error_set_handler(quiet);      /* looking for a device that is not there must not fill the log */
	*there = mm_midi_watch(&alsa, NULL, 1000, opened, size, say);
	return running;
#else
	if (device) snprintf(opened, size, "this build has no MIDI");
	return 0;
#endif
}

void mm_midi_stats_get(struct mm_midi_stats *out)
{
	pthread_mutex_lock(&lock);
	*out = st;
	pthread_mutex_unlock(&lock);
}

unsigned long mm_midi_close(void)
{
	unsigned long n = mm_midi_stop();      /* sends what is queued, while the device is still open */
	if (watching) {
		pthread_mutex_lock(&lock);
		watch_stop = 1;
		pthread_mutex_unlock(&lock);
		pthread_join(watcher, NULL);
		watching = 0;
	}
	if (dev && dev_open) dev->close(dev_ctx);
	dev = NULL;
	dev_open = 0;
	return n;
}
