// SPDX-License-Identifier: GPL-2.0-or-later
// A libretro frontend as small as a speed test needs. It paces itself to the sound as the Linux host does.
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

static void on_input_poll(void) {}
static int16_t on_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
	(void)port; (void)device; (void)index; (void)id;
	return 0;
}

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
	case RETRO_ENVIRONMENT_SHUTDOWN:
		atomic_store(&ended, true);
		return true;
	default:
		return false;
	}
}

bool mm_start(const char *core_path, const char *conf_path, const char *scratch_dir, char *why, size_t why_size)
{
	void *so = dlopen(core_path, RTLD_NOW | RTLD_LOCAL);
	if (!so) { snprintf(why, why_size, "The emulator could not be loaded: %s", dlerror()); return false; }
#define SYM(name) do { *(void **)&core.name = dlsym(so, "retro_" #name); \
	if (!core.name) { snprintf(why, why_size, "The emulator has no retro_" #name "."); return false; } } while (0)
	SYM(set_environment); SYM(set_video_refresh); SYM(set_audio_sample); SYM(set_audio_sample_batch);
	SYM(set_input_poll); SYM(set_input_state); SYM(init); SYM(deinit); SYM(load_game); SYM(unload_game);
	SYM(run); SYM(get_system_av_info); SYM(set_controller_port_device);
#undef SYM
	picture = malloc(MM_PICTURE_MAX);
	if (!picture) { snprintf(why, why_size, "Not enough memory."); return false; }
	snprintf(scratch, sizeof scratch, "%s", scratch_dir);
	core.set_environment(on_environment);
	core.set_video_refresh(on_video);
	core.set_audio_sample(on_audio_sample);
	core.set_audio_sample_batch(on_audio_batch);
	core.set_input_poll(on_input_poll);
	core.set_input_state(on_input_state);
	core.init();
	const struct retro_game_info game = { conf_path, NULL, 0, NULL };
	if (!core.load_game(&game)) { snprintf(why, why_size, "The emulator refused the settings file."); return false; }
	core.set_controller_port_device(0, RETRO_DEVICE_NONE);
	struct retro_system_av_info av;
	core.get_system_av_info(&av);
	// a program that ends before the first picture leaves no frame rate; running on would ask for gigabytes of silence
	if (!(av.timing.fps > 10)) { snprintf(why, why_size, "The program ended at once."); return false; }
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
}
