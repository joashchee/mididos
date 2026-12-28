// SPDX-License-Identifier: GPL-2.0-or-later
// A small libretro frontend for the Apple apps. It paces itself to the sound as the Linux host does.
#include "runner.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include "libretro.h"

#define AUDIO_TARGET_MS 40
#define RING_FRAMES 32768u   // a power of two, 0.68 s at 48000 Hz

static struct {
	void (*set_environment)(retro_environment_t);
	void (*set_video_refresh)(retro_video_refresh_t);
	void (*set_audio_sample)(retro_audio_sample_t);
	void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
	void (*set_input_poll)(retro_input_poll_t);
	void (*set_input_state)(retro_input_state_t);
	void (*init)(void);
	void (*deinit)(void);
	bool (*load_game)(const struct retro_game_info *);
	void (*unload_game)(void);
	void (*run)(void);
	void (*get_system_av_info)(struct retro_system_av_info *);
	void (*set_controller_port_device)(unsigned, unsigned);
} core;

static void *loaded;   // the core's library, unloaded after each run: it does not start twice in the same load
static char scratch[1024];
static double core_fps = 70.0;
static unsigned rate = 48000;
static atomic_bool stop_asked, ended;
static atomic_ulong frames_made, underruns;
static double began, cpu_began, finished, cpu_finished;

// sound: one writer (the emulation thread), one reader (the audio thread)
static int16_t ring[RING_FRAMES * 2];
static atomic_uint ring_in, ring_out;
static atomic_bool sound_started;

static pthread_mutex_t picture_lock = PTHREAD_MUTEX_INITIALIZER;
static uint8_t *picture;
static unsigned picture_w, picture_h;
static bool picture_new;

static double now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static double cpu_s(void)
{
	struct rusage u;
	getrusage(RUSAGE_SELF, &u);
	return u.ru_utime.tv_sec + u.ru_stime.tv_sec + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}

static void on_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	atomic_fetch_add(&frames_made, 1);
	if (!data || data == RETRO_HW_FRAME_BUFFER_VALID || !w || !h || (size_t)w * h * 4 > MM_PICTURE_MAX) return;
	pthread_mutex_lock(&picture_lock);
	for (unsigned y = 0; y < h; y++) memcpy(picture + (size_t)y * w * 4, (const uint8_t *)data + y * pitch, (size_t)w * 4);
	picture_w = w;
	picture_h = h;
	picture_new = true;
	pthread_mutex_unlock(&picture_lock);
}

bool mm_read_picture(void *out, unsigned *width, unsigned *height)
{
	pthread_mutex_lock(&picture_lock);
	const bool fresh = picture_new;
	if (fresh) {
		memcpy(out, picture, (size_t)picture_w * picture_h * 4);
		*width = picture_w;
		*height = picture_h;
		picture_new = false;
	}
	pthread_mutex_unlock(&picture_lock);
	return fresh;
}

static unsigned queued(void) { return atomic_load(&ring_in) - atomic_load(&ring_out); }

static size_t on_audio_batch(const int16_t *data, size_t frames)
{
	const unsigned in = atomic_load(&ring_in);
	const unsigned room = RING_FRAMES - queued();
	const unsigned n = frames < room ? (unsigned)frames : room;
	for (unsigned i = 0; i < n; i++) memcpy(&ring[((in + i) % RING_FRAMES) * 2], data + i * 2, 4);
	atomic_store(&ring_in, in + n);
	if (queued() >= rate * AUDIO_TARGET_MS / 1000) atomic_store(&sound_started, true);
	return frames;
}

static void on_audio_sample(int16_t l, int16_t r)
{
	const int16_t s[2] = { l, r };
	on_audio_batch(s, 1);
}

void mm_read_audio(int16_t *out, unsigned frames)
{
	unsigned n = 0;
	if (atomic_load(&sound_started)) {
		const unsigned at = atomic_load(&ring_out), have = queued();
		n = frames < have ? frames : have;
		for (unsigned i = 0; i < n; i++) memcpy(out + i * 2, &ring[((at + i) % RING_FRAMES) * 2], 4);
		atomic_store(&ring_out, at + n);
		if (n < frames && !atomic_load(&ended)) atomic_fetch_add(&underruns, 1);
	}
	memset(out + n * 2, 0, (size_t)(frames - n) * 4);
}

// input: what the app sent waits here until the emulation thread asks
#define KEY_EVENTS 256
static pthread_mutex_t input_lock = PTHREAD_MUTEX_INITIALIZER;
static struct { uint16_t key; bool down; } key_queue[KEY_EVENTS];
static unsigned key_first, key_count;
static uint8_t keys_held[RETROK_LAST];
static int mouse_dx, mouse_dy;
static bool mouse_buttons[3];
static retro_keyboard_event_t key_event;

static void queue_key(unsigned key, bool down)   // with input_lock held
{
	if (keys_held[key] == (down ? 1 : 0) || key_count == KEY_EVENTS) return;
	keys_held[key] = down;
	const unsigned at = (key_first + key_count++) % KEY_EVENTS;
	key_queue[at].key = (uint16_t)key;
	key_queue[at].down = down;
}

void mm_send_key(unsigned key, bool down)
{
	if (!key || key >= RETROK_LAST) return;
	pthread_mutex_lock(&input_lock);
	queue_key(key, down);
	pthread_mutex_unlock(&input_lock);
}

void mm_send_mouse_move(int dx, int dy)
{
	pthread_mutex_lock(&input_lock);
	mouse_dx += dx;
	mouse_dy += dy;
	pthread_mutex_unlock(&input_lock);
}

static bool direct_mouse;
static int point_x, point_y, point_px = -1, point_py = -1;   // libretro's pointer (-7FFF..7FFF), and the picture pixel it is on

void mm_set_direct_mouse(bool direct) { direct_mouse = direct; }

void mm_send_mouse_at(double x, double y)
{
	x = x < 0 ? 0 : x > 1 ? 1 : x;
	y = y < 0 ? 0 : y > 1 ? 1 : y;
	pthread_mutex_lock(&input_lock);
	const int w = picture_w ? (int)picture_w : 640, h = picture_h ? (int)picture_h : 480;
	const int px = (int)(x * (w - 1) + 0.5), py = (int)(y * (h - 1) + 0.5);
	// only when the pixel changes, and then always with the motion: a DOS program takes a pointer that moved without any for a
	// finger put down on a touch screen
	if (px != point_px || py != point_py) {
		if (point_px >= 0) { mouse_dx += px - point_px; mouse_dy += py - point_py; }
		else { mouse_dx += 1; mouse_dy += 1; }
		point_px = px;
		point_py = py;
		point_x = (int)(x * 0xFFFE) - 0x7FFF;
		point_y = (int)(y * 0xFFFE) - 0x7FFF;
	}
	pthread_mutex_unlock(&input_lock);
}

void mm_send_mouse_button(int button, bool down)
{
	if (button < 0 || button > 2) return;
	pthread_mutex_lock(&input_lock);
	mouse_buttons[button] = down;
	pthread_mutex_unlock(&input_lock);
}

void mm_release_all(void)
{
	pthread_mutex_lock(&input_lock);
	for (unsigned k = 1; k < RETROK_LAST; k++) if (keys_held[k]) queue_key(k, false);
	memset(mouse_buttons, 0, sizeof mouse_buttons);
	pthread_mutex_unlock(&input_lock);
}

// one event at a time, and the lock let go while the core handles it
static void on_input_poll(void)
{
	for (;;) {
		pthread_mutex_lock(&input_lock);
		if (!key_count) { pthread_mutex_unlock(&input_lock); return; }
		const unsigned key = key_queue[key_first].key;
		const bool down = key_queue[key_first].down;
		key_first = (key_first + 1) % KEY_EVENTS;
		key_count--;
		pthread_mutex_unlock(&input_lock);
		if (key_event) key_event(down, key, 0, 0);
	}
}

static int16_t on_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
	(void)index;
	if (port) return 0;
	int v = 0;
	pthread_mutex_lock(&input_lock);
	if (device == RETRO_DEVICE_KEYBOARD) v = id < RETROK_LAST ? keys_held[id] : 0;
	else if (device == RETRO_DEVICE_MOUSE) {
		if (id == RETRO_DEVICE_ID_MOUSE_X) { v = mouse_dx; mouse_dx = 0; }
		else if (id == RETRO_DEVICE_ID_MOUSE_Y) { v = mouse_dy; mouse_dy = 0; }
		else if (id == RETRO_DEVICE_ID_MOUSE_LEFT) v = mouse_buttons[0];
		else if (id == RETRO_DEVICE_ID_MOUSE_RIGHT) v = mouse_buttons[1];
		else if (id == RETRO_DEVICE_ID_MOUSE_MIDDLE) v = mouse_buttons[2];
	}
	else if (device == RETRO_DEVICE_POINTER && direct_mouse) {
		if (id == RETRO_DEVICE_ID_POINTER_X) v = point_x;
		else if (id == RETRO_DEVICE_ID_POINTER_Y) v = point_y;
	}
	pthread_mutex_unlock(&input_lock);
	return (int16_t)v;
}

// MIDI: out goes to the app in pieces, at least once a frame; in waits in a ring for the core to take
#define MIDI_IN 4096u
static mm_midi_out midi_out;
static void *midi_context;
static uint8_t midi_pending[256];
static size_t midi_held;
static uint8_t midi_in_ring[MIDI_IN];
static unsigned midi_in_first, midi_in_count;

void mm_set_midi(mm_midi_out out, void *context) { midi_out = out; midi_context = context; }

void mm_midi_received(const uint8_t *data, size_t length)
{
	pthread_mutex_lock(&input_lock);
	for (size_t i = 0; i < length && midi_in_count < MIDI_IN; i++) midi_in_ring[(midi_in_first + midi_in_count++) % MIDI_IN] = data[i];
	pthread_mutex_unlock(&input_lock);
}

static bool midi_flush(void)
{
	if (midi_out && midi_held) midi_out(midi_context, midi_pending, midi_held);
	midi_held = 0;
	return true;
}

static bool midi_write(uint8_t byte, uint32_t delta)
{
	(void)delta;
	midi_pending[midi_held++] = byte;
	if (midi_held == sizeof midi_pending) midi_flush();
	return true;
}

static bool midi_read(uint8_t *byte)
{
	pthread_mutex_lock(&input_lock);
	const bool any = midi_in_count > 0;
	if (any) {
		*byte = midi_in_ring[midi_in_first];
		midi_in_first = (midi_in_first + 1) % MIDI_IN;
		midi_in_count--;
	}
	pthread_mutex_unlock(&input_lock);
	return any;
}

static bool midi_enabled(void) { return midi_out != NULL; }

static void core_log(enum retro_log_level level, const char *fmt, ...)
{
	if (level == RETRO_LOG_DEBUG) return;
	va_list a;
	va_start(a, fmt);
	fputs("core: ", stderr);
	vfprintf(stderr, fmt, a);
	va_end(a);
}

static bool on_environment(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **)data = scratch;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;
		// end when the program does, instead of going back to the core's start menu
		v->value = v->key && !strcmp(v->key, "dosbox_pure_menu_time") ? "0" : NULL;
		// said, because the core's own choice on iOS is a touchpad mode that reads nothing the app sends
		if (v->key && !strcmp(v->key, "dosbox_pure_mouse_input")) v->value = direct_mouse ? "direct" : "true";
		return v->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
		return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
		const struct retro_system_av_info *av = data;
		if (av->timing.fps > 1) core_fps = av->timing.fps;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
		key_event = ((const struct retro_keyboard_callback *)data)->callback;
		return true;
	case RETRO_ENVIRONMENT_GET_MIDI_INTERFACE: {
		if (!midi_out) return false;
		const struct retro_midi_interface interface = { midi_enabled, midi_enabled, midi_read, midi_write, midi_flush };
		*(struct retro_midi_interface *)data = interface;
		return true;
	}
	case RETRO_ENVIRONMENT_SHUTDOWN:
		atomic_store(&ended, true);
		return true;
	default:
		return false;
	}
}

static void unload(void)
{
	dlclose(loaded);
	loaded = NULL;
	memset(&core, 0, sizeof core);
}

bool mm_start(const char *core_path, const char *conf_path, const char *scratch_dir, char *why, size_t why_size)
{
	// nothing left over from a run before this one
	atomic_store(&stop_asked, false);
	atomic_store(&ended, false);
	atomic_store(&frames_made, 0);
	atomic_store(&underruns, 0);
	atomic_store(&ring_in, 0);
	atomic_store(&ring_out, 0);
	atomic_store(&sound_started, false);
	began = cpu_began = finished = cpu_finished = 0;
	picture_new = false;
	pthread_mutex_lock(&input_lock);
	key_first = key_count = 0;
	memset(keys_held, 0, sizeof keys_held);
	memset(mouse_buttons, 0, sizeof mouse_buttons);
	mouse_dx = mouse_dy = 0;
	point_x = point_y = 0;
	point_px = point_py = -1;
	midi_in_first = midi_in_count = 0;
	pthread_mutex_unlock(&input_lock);
	midi_held = 0;
	key_event = NULL;

	void *so = loaded = dlopen(core_path, RTLD_NOW | RTLD_LOCAL);
	if (!so) { snprintf(why, why_size, "The emulator could not be loaded: %s", dlerror()); return false; }
#define SYM(name) do { *(void **)&core.name = dlsym(so, "retro_" #name); \
	if (!core.name) { snprintf(why, why_size, "The emulator has no retro_" #name "."); unload(); return false; } } while (0)
	SYM(set_environment); SYM(set_video_refresh); SYM(set_audio_sample); SYM(set_audio_sample_batch);
	SYM(set_input_poll); SYM(set_input_state); SYM(init); SYM(deinit); SYM(load_game); SYM(unload_game);
	SYM(run); SYM(get_system_av_info); SYM(set_controller_port_device);
#undef SYM
	if (!picture) picture = malloc(MM_PICTURE_MAX);
	if (!picture) { snprintf(why, why_size, "Not enough memory."); unload(); return false; }
	snprintf(scratch, sizeof scratch, "%s", scratch_dir);
	core.set_environment(on_environment);
	core.set_video_refresh(on_video);
	core.set_audio_sample(on_audio_sample);
	core.set_audio_sample_batch(on_audio_batch);
	core.set_input_poll(on_input_poll);
	core.set_input_state(on_input_state);
	core.init();
	const struct retro_game_info game = { conf_path, NULL, 0, NULL };
	if (!core.load_game(&game)) { snprintf(why, why_size, "The emulator refused the settings file."); core.deinit(); unload(); return false; }
	core.set_controller_port_device(0, RETRO_DEVICE_NONE);
	struct retro_system_av_info av;
	core.get_system_av_info(&av);
	// a program that ends before the first picture leaves no frame rate; running on would ask for gigabytes of silence
	if (!(av.timing.fps > 10)) {
		snprintf(why, why_size, "The program ended at once.");
		core.unload_game();
		core.deinit();
		unload();
		atomic_store(&ended, true);   // it ran: not a failure to start
		return false;
	}
	core_fps = av.timing.fps;
	if (av.timing.sample_rate > 0) rate = (unsigned)(av.timing.sample_rate + 0.5);
	return true;
}

unsigned mm_sample_rate(void) { return rate; }
void mm_stop(void) { atomic_store(&stop_asked, true); }
bool mm_ended(void) { return atomic_load(&ended); }

struct mm_figures mm_figures_now(void)
{
	const bool over = atomic_load(&ended);
	struct mm_figures f = {
		.seconds = began ? (over ? finished : now_s()) - began : 0,
		.cpu_seconds = began ? (over ? cpu_finished : cpu_s()) - cpu_began : 0,
		.frames = atomic_load(&frames_made),
		.underruns = atomic_load(&underruns),
	};
	return f;
}

void mm_run(void)
{
	cpu_began = cpu_s();
	began = now_s();
	double due = began;
	while (!atomic_load(&stop_asked) && !atomic_load(&ended)) {
		core.run();
		midi_flush();
		double frame = 1.0 / core_fps;
		if (atomic_load(&sound_started)) {   // keep about AUDIO_TARGET_MS queued: a hair slower when ahead, faster when behind
			double off = (queued() * 1000.0 / rate - AUDIO_TARGET_MS) / AUDIO_TARGET_MS;
			if (off > 1) off = 1;
			if (off < -1) off = -1;
			frame *= 1.0 + off * 0.01;
		}
		due += frame;
		const double wait = due - now_s();
		if (wait > 0) {
			struct timespec t = { (time_t)wait, (long)((wait - (time_t)wait) * 1e9) };
			nanosleep(&t, NULL);
		} else if (wait < -0.1) due = now_s();
	}
	finished = now_s();
	cpu_finished = cpu_s();
	atomic_store(&ended, true);
	core.unload_game();
	core.deinit();
	unload();
}
