/* mididos: the Linux host (R36S) for the DOSBox Pure core or the MIDIDOS engine, a small libretro frontend.
 * SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
 *
 *   mididos [--midi ALSA_DEVICE|none] [--sound-queue MS] [--sound-buffer FRAMES] [--sound with-pictures] [--stats FOLDER] [--cores off] [--core FILE] [--option KEY=VALUE]... FILE.conf
 *   mididos --version
 *
 * FILE.conf is a DOSBox configuration, [autoexec] included: DOSBox Pure then behaves like plain DOSBox (no start menu, no save
 * overlay; the program writes where it is). When the autoexec reaches `exit`, MIDIDOS ends.
 *
 * Picture: SDL2 (KMSDRM and OpenGL ES on the R36S), only the rows that changed are uploaded.
 * Sound: SDL2's queue on the ALSA default device, which on the R36S goes through the system's mono mix to the speaker.
 * MIDI: between the DOS program's MPU-401 and a USB MIDI device, found by itself or named by --midi, plugged in before or
 * while the program runs (midi.c).
 * Report: what the machine is and offers, as environment variables the DOS program can read (report.c). The same is written to
 * ANSIHOST.TXT in the temporary folder, or where MIDIDOS_HOST_REPORT says, for a person to read.
 * Stats: --stats FOLDER (or MIDIDOS_STATS_DIR) writes run.txt (the figures and what to change), timeline.tsv (a row a second) and
 * underruns.tsv (each one), for tuning the sound on a unit (perf.c).
 * Pad: the R36S's buttons as keys and a mouse, with an on-screen keyboard and a keymap for each program (pad.cpp); Select and
 * Start held two seconds leave.
 */
#define _GNU_SOURCE
#include <SDL.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <dirent.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#endif
#include "libretro.h"
#include "midi.h"
#include "synth.h"
#include "pad.h"
#include "perf.h"
#include "report.h"

#ifndef MIDIDOS_VERSION
#define MIDIDOS_VERSION "dev"
#endif
#ifndef MIDIDOS_CORE_NAME
#define MIDIDOS_CORE_NAME "a core"
#endif
#define DEFAULT_CORE "/usr/lib/mididos/dosbox_pure_libretro.so"
#define ENGINE_CORE "mididos_libretro.so"            /* made for the MIDIDOS engine (make ENGINE=1): beside the program */
#define DEFAULT_BANK_DIR "/usr/share/mididos"          /* make install puts the built-in synthesizer's bank here */
#define AUDIO_TARGET_MS 40   /* sound queued ahead: the host steers its frame rate to keep about this much (--sound-queue) */
#define AUDIO_BUFFER 1024    /* frames the sound device takes at a time (--sound-buffer) */

static volatile sig_atomic_t quit_asked;
static bool core_ended;
static double at_s(void);   /* seconds since mididos started, for the log */
static void splash(bool force);

static void say(const char *fmt, ...)
{
	va_list a;
	va_start(a, fmt);
	fputs("mididos: ", stderr);
	vfprintf(stderr, fmt, a);
	fputc('\n', stderr);
	va_end(a);
}

/* ---- the core ---- */
static struct {
	void *so;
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
	void (*get_system_info)(struct retro_system_info *);
	void (*get_system_av_info)(struct retro_system_av_info *);
	void (*set_controller_port_device)(unsigned, unsigned);
} core;

static bool core_open(const char *path)
{
	core.so = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!core.so) { say("cannot load the core: %s", dlerror()); return false; }
#define SYM(field, name) do { *(void **)&core.field = dlsym(core.so, name); if (!core.field) { say("the core has no %s", name); return false; } } while (0)
	SYM(set_environment, "retro_set_environment");
	SYM(set_video_refresh, "retro_set_video_refresh");
	SYM(set_audio_sample, "retro_set_audio_sample");
	SYM(set_audio_sample_batch, "retro_set_audio_sample_batch");
	SYM(set_input_poll, "retro_set_input_poll");
	SYM(set_input_state, "retro_set_input_state");
	SYM(init, "retro_init");
	SYM(deinit, "retro_deinit");
	SYM(load_game, "retro_load_game");
	SYM(unload_game, "retro_unload_game");
	SYM(run, "retro_run");
	SYM(get_system_info, "retro_get_system_info");
	SYM(get_system_av_info, "retro_get_system_av_info");
	SYM(set_controller_port_device, "retro_set_controller_port_device");
#undef SYM
	return true;
}

/* ---- video ---- */
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint8_t *shadow;              /* what the texture holds, to upload only what changed */
static int tex_w, tex_h;
static float aspect = 4.0f / 3.0f;
static double core_fps = 70.0;
static unsigned long frames_in, frames_shown, rows_sent;

static bool video_open(void)
{
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
	window = SDL_CreateWindow("mididos", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
	if (!window) { say("no window: %s", SDL_GetError()); return false; }
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
	if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
	if (!renderer) { say("no renderer: %s", SDL_GetError()); return false; }
	SDL_RendererInfo ri;
	if (!SDL_GetRendererInfo(renderer, &ri)) say("renderer %s (SDL video driver %s)", ri.name, SDL_GetCurrentVideoDriver());
	SDL_ShowCursor(SDL_DISABLE);
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderPresent(renderer);
	return true;
}

static int shot_wanted = -1;

static void save_shot(void)
{
	const char *dir = getenv("MIDIDOS_SHOT_DIR");
	int w, h;
	if (!dir || SDL_GetRendererOutputSize(renderer, &w, &h)) return;
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return;
	char path[600];
	snprintf(path, sizeof path, "%s/shot-%d.bmp", dir, shot_wanted);
	if (SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) || SDL_SaveBMP(s, path)) say("no screenshot: %s", SDL_GetError());
	SDL_FreeSurface(s);
}

static void present(void)
{
	int sw, sh;
	SDL_GetRendererOutputSize(renderer, &sw, &sh);
	SDL_Rect d = { 0, 0, sw, (int)(sw / aspect + 0.5f) };
	if (d.h > sh) { d.h = sh; d.w = (int)(sh * aspect + 0.5f); }
	/* a 640x480 picture only at whole multiples, so that no line of pixels is doubled unevenly */
	const int times = sw / 640 < sh / 480 ? sw / 640 : sh / 480;
	if (tex_w == 640 && tex_h == 480 && times > 0) { d.w = 640 * times; d.h = 480 * times; }
	d.x = (sw - d.w) / 2;
	d.y = (sh - d.h) / 2;
	SDL_RenderClear(renderer);
	SDL_RenderCopy(renderer, texture, NULL, &d);
	mm_pad_draw(renderer);
	if (shot_wanted >= 0) { save_shot(); shot_wanted = -1; }
	SDL_RenderPresent(renderer);
	frames_shown++;
}

static void on_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	frames_in++;
	if (!data || data == RETRO_HW_FRAME_BUFFER_VALID || !w || !h) return;
	bool fresh = false;
	if ((int)w != tex_w || (int)h != tex_h) {
		if (texture) SDL_DestroyTexture(texture);
		texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
		uint8_t *s = realloc(shadow, (size_t)w * h * 4);
		if (!texture || !s) { say("no %ux%u picture: %s", w, h, SDL_GetError()); quit_asked = 1; return; }
		shadow = s;
		tex_w = (int)w;
		tex_h = (int)h;
		fresh = true;
		say("picture %ux%u at %.1f s", w, h, at_s());
	}
	/* upload each run of rows that differ from what the texture holds */
	const uint8_t *src = data;
	const size_t row = (size_t)w * 4;
	bool changed = false;
	unsigned y = 0;
	while (y < h) {
		while (y < h && !fresh && !memcmp(src + y * pitch, shadow + y * row, row)) y++;
		if (y >= h) break;
		unsigned first = y;
		while (y < h && (fresh || memcmp(src + y * pitch, shadow + y * row, row))) {
			memcpy(shadow + y * row, src + y * pitch, row);
			y++;
		}
		SDL_Rect r = { 0, (int)first, (int)w, (int)(y - first) };
		SDL_UpdateTexture(texture, &r, shadow + first * row, (int)row);
		rows_sent += y - first;
		changed = true;
	}
	if (changed) present();
}

void mm_repaint(void) { if (texture) present(); }
void mm_screenshot(int n) { shot_wanted = n; mm_repaint(); if (!texture) splash(true); }

/* ---- sound ---- */
static SDL_AudioDeviceID audio;
static unsigned audio_rate = 48000;
static unsigned long underruns, dropped;
static atomic_bool audio_started;
static bool synth_on, synth_wanted = true;                     /* the built-in synthesizer plays while no device takes MIDI */
static int audio_target_ms = AUDIO_TARGET_MS, audio_buffer = AUDIO_BUFFER;

static double now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* Why the sound ran out, kept so that a run on a handheld can say: while starting, because the emulator took longer over a
 * frame than the frame lasts, or with the emulator on time (the queue is too short for how the device takes it, or this
 * thread was woken late). */
static double sound_began, last_sound, slow_frame_at = -1e9, worst_frame;
static unsigned long ran_dry_start, ran_dry_slow, ran_dry_on_time, frames_run, frames_slow;
static double frame_ms_total;

/* ---- the run's figures, for tuning (perf.c) ---- */
static struct mm_run run;
static const char *stats_dir;
static FILE *timeline, *dry_file;
static double run_t0;
static double at_s(void) { return run_t0 > 0 ? now_s() - run_t0 : 0.0; }

/* The window from the moment it opens until the program's first picture: a name and the seconds so far (and the system's notices),
 * not black. At most four a second; the core calls this while it loads, through the input poll. */
static void splash(bool force)
{
	if (texture || !renderer) return;
	static double last = -1;
	const double now = now_s();
	if (!force && last >= 0 && now - last < 0.25) return;
	last = now;
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	mm_splash_draw(renderer, at_s());
	mm_pad_draw(renderer);
	if (shot_wanted >= 0) { save_shot(); shot_wanted = -1; }
	SDL_RenderPresent(renderer);
}

static clockid_t emu_clock = CLOCK_THREAD_CPUTIME_ID;      /* of the thread that emulates: this one, or the MIDIDOS engine's own */
static double sec_t0, sec_slept, sec_over_max, sec_q_sum, sec_q_min = 1e9, sec_q_max, sec_frame_sum, sec_worst;
static double sec_emu_cpu0, sec_proc_cpu0;
static int sec_loudest;
static pthread_mutex_t figures = PTHREAD_MUTEX_INITIALIZER;    /* the figures of a second, which the loop reads and the sound's thread adds to */
static unsigned long sec_q_n, sec_frames, sec_slow, sec_unders0, sec_drop0, sec_rep0, sec_in0, sec_out0;
static unsigned long *rep_counter;      /* the core's own count (core/rep-count.patch), or NULL */

static double cpu_s(clockid_t c)
{
	struct timespec t;
	return clock_gettime(c, &t) ? 0 : t.tv_sec + t.tv_nsec / 1e9;
}

static void second_row(void)
{
	const double now = now_s(), span = now - sec_t0;
	if (span <= 0) return;
	struct mm_sys sys;
	mm_sys_read(&sys);
	if (sys.khz > 0) {
		if (run.khz_min <= 0 || sys.khz < run.khz_min) run.khz_min = sys.khz;
		if (sys.khz > run.khz_max) run.khz_max = sys.khz;
	}
	if (sys.temp_c > run.temp_max) run.temp_max = sys.temp_c;
	const double emu = cpu_s(emu_clock);
	if (emu > run.emu_cpu_s) run.emu_cpu_s = emu;      /* the engine's thread is gone, and its clock with it, once the program has ended */
	pthread_mutex_lock(&figures);
	if (timeline) {
		const double proc = cpu_s(CLOCK_PROCESS_CPUTIME_ID);
		struct mm_midi_stats m;
		mm_midi_stats_get(&m);
		const unsigned long rep = rep_counter ? *rep_counter : 0;
		fprintf(timeline, "%.1f\t%lu\t%lu\t%.2f\t%.2f\t%.1f\t%.1f\t%.1f\t%lu\t%lu\t%.0f\t%.0f\t%.0f\t%.2f\t%ld\t%.0f\t%lu\t%lu\t%lu\t%d\n",
		        now - run_t0, sec_frames, sec_slow, sec_frames ? sec_frame_sum / sec_frames : 0.0, sec_worst,
		        sec_q_n ? sec_q_min : 0.0, sec_q_n ? sec_q_sum / sec_q_n : 0.0, sec_q_max, underruns - sec_unders0, dropped - sec_drop0,
		        100 * (emu - sec_emu_cpu0) / span, 100 * (proc - sec_proc_cpu0) / span, 100 * sec_slept / span, sec_over_max,
		        sys.khz > 0 ? sys.khz / 1000 : -1L, sys.temp_c, rep - sec_rep0, m.in_bytes - sec_in0, m.out_bytes - sec_out0, sec_loudest);
		sec_emu_cpu0 = emu;
		sec_proc_cpu0 = proc;
		sec_rep0 = rep;
		sec_in0 = m.in_bytes;
		sec_out0 = m.out_bytes;
		static int rows;
		if (++rows % 30 == 0) { fflush(timeline); if (dry_file) fflush(dry_file); }   /* a crash keeps all but the last half minute */
	}
	sec_t0 = now;
	sec_loudest = 0;
	sec_slept = sec_over_max = sec_q_sum = sec_worst = sec_frame_sum = sec_q_max = 0;
	sec_q_min = 1e9;
	sec_q_n = sec_frames = sec_slow = 0;
	sec_unders0 = underruns;
	sec_drop0 = dropped;
	pthread_mutex_unlock(&figures);
}

static void frame_took(double seconds)
{
	frames_run++;
	frame_ms_total += seconds * 1000;
	mm_hist_add(&run.frame_ms, seconds * 1000);
	sec_frames++;
	sec_frame_sum += seconds * 1000;
	if (seconds * 1000 > sec_worst) sec_worst = seconds * 1000;
	if (seconds > worst_frame) worst_frame = seconds;
	if (seconds > 1.0 / core_fps) { frames_slow++; sec_slow++; slow_frame_at = now_s(); }
}

static void ran_dry(void)
{
	const double now = now_s(), at = now - sound_began;
	const bool slow = now - slow_frame_at < 0.1;
	if (at < 5) ran_dry_start++;
	else if (slow) ran_dry_slow++;
	else ran_dry_on_time++;
	underruns++;
	if (dry_file)
		fprintf(dry_file, "%.2f\t%.1f\t%s\t%.1f\n", now - run_t0, (now - last_sound) * 1000, at < 5 ? "start" : slow ? "emulator behind" : "on time",
		        worst_frame * 1000);
	if (underruns <= 200)
		say("sound underrun %lu at %.1f s, %.0f ms after the sound before%s", underruns, at, (now - last_sound) * 1000,
		    slow ? ", the emulator behind" : "");
}

static void (*fetch_sound)(int16_t *out, int frames);          /* the engine's, when it lets its sound be fetched */
static void take_sound(void *u, Uint8 *out, int bytes);
static void audio_open(unsigned rate)
{
	SDL_AudioSpec want = { 0 }, got;
	want.freq = (int)rate;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = (Uint16)audio_buffer;
	if (fetch_sound) want.callback = take_sound;
	audio = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
	if (!audio) { say("no sound: %s", SDL_GetError()); return; }
	audio_rate = (unsigned)got.freq;
	say("sound %d Hz, %d frames a buffer, %d ms queued: about %.0f ms behind the program (SDL audio driver %s)", got.freq,
	    got.samples, audio_target_ms, audio_target_ms + got.samples * 1000.0 / got.freq, SDL_GetCurrentAudioDriver());
}

static double queued_ms(void)
{
	return audio ? SDL_GetQueuedAudioSize(audio) / 4.0 * 1000.0 / audio_rate : 0.0;
}

/* What is given to the device: a program that is silent is told from one that is not without an ear. */
static void listen(const int16_t *s, size_t frames)
{
	int most = 0;
	for (size_t i = 0; i < frames * 2; i++) {
		const int v = s[i] < 0 ? -s[i] : s[i];
		if (v > most) most = v;
	}
	if (most > sec_loudest) sec_loudest = most;
	if (most > run.loudest) run.loudest = most > 32767 ? 32767 : most;
	if (most > 60) run.heard_s += (double)frames / audio_rate;
}

/* Sound apart from the pictures, with an engine that lets it be fetched (the MIDIDOS engine). A frame's sound comes with the frame otherwise, so whatever
 * holds a picture up (the screen, a screenshot) empties the queue. Here a thread of its own fetches it and keeps a store filled; SDL's thread, which
 * may be a real-time one, only copies from it and never waits for anybody: one writes `put`, the other `got`, and a semaphore says that there is room. */
#define STORE 32768                                            /* frames; a power of two */
static bool sound_apart = true;
static int16_t store[STORE * 2];
static atomic_uint store_put, store_got, store_dry;            /* counted on and on; dry: how often the device wanted more than there was */
static atomic_bool store_stop;
static sem_t store_room;
static pthread_t store_thread;
static bool store_running;

static void take_sound(void *u, Uint8 *out, int bytes)
{
	(void)u;
	const unsigned want = (unsigned)bytes / 4, got = atomic_load(&store_got), there = atomic_load(&store_put) - got, n = there < want ? there : want;
	int16_t *to = (int16_t *)out;
	for (unsigned i = 0; i < n; i++) { const unsigned k = (got + i) % STORE; to[2 * i] = store[2 * k]; to[2 * i + 1] = store[2 * k + 1]; }
	memset(to + 2 * n, 0, (want - n) * 4);
	atomic_store(&store_got, got + n);
	if (n < want) atomic_fetch_add(&store_dry, 1);
	sem_post(&store_room);
}

static void *keep_sound(void *u)
{
	(void)u;
	prctl(PR_SET_NAME, "mididos-sound", 0, 0, 0);
	const unsigned full = (unsigned)(audio_target_ms * (double)audio_rate / 1000);
	while (!atomic_load(&store_stop)) {
		unsigned there = atomic_load(&store_put) - atomic_load(&store_got);
		const double at = now_s(), q = there * 1000.0 / audio_rate;
		pthread_mutex_lock(&figures);
		if (last_sound > 0) mm_hist_add(&run.gap_ms, (at - last_sound) * 1000);
		if (audio_started) {
			mm_hist_add(&run.queue_ms_at, q);
			if (q < sec_q_min) sec_q_min = q;
			if (q > sec_q_max) sec_q_max = q;
			sec_q_sum += q;
			sec_q_n++;
		}
		last_sound = at;
		pthread_mutex_unlock(&figures);
		while (there < full && !atomic_load(&store_stop)) {
			int16_t some[256 * 2];
			fetch_sound(some, 256);
			if (synth_on) mm_synth_mix(some, 256);
			pthread_mutex_lock(&figures);
			listen(some, 256);
			run.batches++;
			run.batch_min = run.batch_max = 256;
			pthread_mutex_unlock(&figures);
			const unsigned put = atomic_load(&store_put);
			for (unsigned i = 0; i < 256; i++) { const unsigned k = (put + i) % STORE; store[2 * k] = some[2 * i]; store[2 * k + 1] = some[2 * i + 1]; }
			atomic_store(&store_put, put + 256);
			there += 256;
		}
		if (!audio_started) {
			sound_began = now_s();
			audio_started = true;
			SDL_PauseAudioDevice(audio, 0);
		}
		while (sem_wait(&store_room) && errno == EINTR) { }
		while (!sem_trywait(&store_room)) { }              /* what came together is filled in one go */
	}
	return NULL;
}

static void sound_apart_end(void)                              /* before the engine goes, which is asked for sound until then */
{
	if (!store_running) return;
	SDL_PauseAudioDevice(audio, 1);
	atomic_store(&store_stop, true);
	sem_post(&store_room);
	pthread_join(store_thread, NULL);
	store_running = false;
}

static size_t on_audio_batch(const int16_t *data, size_t frames)
{
	if (store_running) return frames;
	if (!audio) return frames;
	if (audio_started && SDL_GetQueuedAudioSize(audio) == 0) ran_dry();
	const double at = now_s(), q = queued_ms();
	if (last_sound > 0) mm_hist_add(&run.gap_ms, (at - last_sound) * 1000);
	if (audio_started) {
		mm_hist_add(&run.queue_ms_at, q);
		if (q < sec_q_min) sec_q_min = q;
		if (q > sec_q_max) sec_q_max = q;
		sec_q_sum += q;
		sec_q_n++;
	}
	run.batches++;
	if (!run.batch_min || frames < run.batch_min) run.batch_min = frames;
	if (frames > run.batch_max) run.batch_max = frames;
	last_sound = at;
	if (q > audio_target_ms * 5) { dropped += frames; return frames; }
	if (synth_on) {                   /* the built-in synthesizer's frames are added to a copy of the core's */
		static int16_t mixed[4096 * 2];
		for (size_t done = 0; done < frames;) {
			const size_t n = frames - done < 4096 ? frames - done : 4096;
			memcpy(mixed, data + 2 * done, n * 4);
			mm_synth_mix(mixed, n);
			listen(mixed, n);
			SDL_QueueAudio(audio, mixed, (Uint32)(n * 4));
			done += n;
		}
	} else {
		listen(data, frames);
		SDL_QueueAudio(audio, data, (Uint32)(frames * 4));
	}
	if (!audio_started && queued_ms() >= audio_target_ms) {
		SDL_PauseAudioDevice(audio, 0);
		audio_started = true;
		sound_began = now_s();
	}
	return frames;
}

static void on_audio_sample(int16_t l, int16_t r)
{
	int16_t s[2] = { l, r };
	on_audio_batch(s, 1);
}

/* ---- MIDI ---- */
static bool midi_on;                                           /* the MPU-401 has a port behind it, with or without a device */
static bool midi_in_on(void) { return midi_on; }
static bool midi_out_on(void) { return midi_on; }
static bool midi_read(uint8_t *byte) { return mm_midi_get(byte); }
static bool midi_write(uint8_t byte, uint32_t delta) { (void)delta; return mm_midi_put(byte); }
static bool midi_flush(void) { return midi_on; }                /* the sending thread has it already */
static struct retro_midi_interface midi_if = { midi_in_on, midi_out_on, midi_read, midi_write, midi_flush };
static const char *midi_device;
static void midi_news(const char *what) { say("%s", what); }

/* The built-in synthesizer's bank: --soundfont or MIDIDOS_SOUNDFONT, else FluidR3 beside the core (a build folder), else where
 * make install puts it. NULL: none ("none", or not there). */
static const char *find_bank(const char *named, const char *core_path)
{
	static char path[1024];
	if (!named || !*named) named = getenv("MIDIDOS_SOUNDFONT");
	if (named && *named) return strcmp(named, "none") ? named : NULL;
	const char *slash = strrchr(core_path, '/');
	snprintf(path, sizeof path, "%.*s/%s", slash ? (int)(slash - core_path) : 1, slash ? core_path : ".", MM_SYNTH_BANK);
	if (!access(path, R_OK)) return path;
	snprintf(path, sizeof path, "%s/%s", DEFAULT_BANK_DIR, MM_SYNTH_BANK);
	if (!access(path, R_OK)) return path;
	say("no sound bank (%s): the built-in synthesizer plays its own instruments", MM_SYNTH_BANK);
	return NULL;
}

/* ---- input ---- */
static retro_keyboard_event_t key_event;
static uint8_t keys_held[RETROK_LAST];
static int mouse_dx, mouse_dy;
static bool mouse_left, mouse_right, mouse_middle;

static void send_key(unsigned k, bool down)
{
	if (k >= RETROK_LAST || keys_held[k] == (down ? 1 : 0)) return;
	keys_held[k] = down;
	if (key_event) key_event(down, k, 0, 0);
}

/* what the pad (pad.cpp) asks for */
void mm_key(unsigned k, int down) { send_key(k, down != 0); }
void mm_mouse_button(int which, int down)
{
	if (which == 1) mouse_right = down;
	else if (which == 2) mouse_middle = down;
	else mouse_left = down;
}
void mm_mouse_move(int dx, int dy) { mouse_dx += dx; mouse_dy += dy; }
void mm_quit(void) { quit_asked = 1; }

static unsigned sdl_to_retro(SDL_Keycode k)
{
	if (k < 128) return (unsigned)k;     /* ASCII keys have the same numbers in both */
	if (k >= SDLK_F1 && k <= SDLK_F12) return RETROK_F1 + (unsigned)(k - SDLK_F1);
	switch (k) {
	case SDLK_UP: return RETROK_UP;
	case SDLK_DOWN: return RETROK_DOWN;
	case SDLK_LEFT: return RETROK_LEFT;
	case SDLK_RIGHT: return RETROK_RIGHT;
	case SDLK_HOME: return RETROK_HOME;
	case SDLK_END: return RETROK_END;
	case SDLK_PAGEUP: return RETROK_PAGEUP;
	case SDLK_PAGEDOWN: return RETROK_PAGEDOWN;
	case SDLK_INSERT: return RETROK_INSERT;
	case SDLK_LSHIFT: return RETROK_LSHIFT;
	case SDLK_RSHIFT: return RETROK_RSHIFT;
	case SDLK_LCTRL: return RETROK_LCTRL;
	case SDLK_RCTRL: return RETROK_RCTRL;
	case SDLK_LALT: return RETROK_LALT;
	case SDLK_RALT: return RETROK_RALT;
	case SDLK_CAPSLOCK: return RETROK_CAPSLOCK;
	default: return 0;
	}
}

static void on_input_poll(void)
{
	SDL_Event e;
	mm_pad_tick();
	splash(false);
	while (SDL_PollEvent(&e)) {
		if (mm_pad_event(&e)) continue;
		switch (e.type) {
		case SDL_QUIT: quit_asked = 1; break;
		case SDL_KEYDOWN:
		case SDL_KEYUP: { unsigned k = sdl_to_retro(e.key.keysym.sym); if (k) send_key(k, e.type == SDL_KEYDOWN); break; }
		case SDL_MOUSEMOTION: mm_mouse_move(e.motion.xrel, e.motion.yrel); break;
		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP:
			if (e.button.button == SDL_BUTTON_LEFT) mouse_left = e.type == SDL_MOUSEBUTTONDOWN;
			if (e.button.button == SDL_BUTTON_RIGHT) mouse_right = e.type == SDL_MOUSEBUTTONDOWN;
			if (e.button.button == SDL_BUTTON_MIDDLE) mouse_middle = e.type == SDL_MOUSEBUTTONDOWN;
			break;
		}
	}
}

static int16_t on_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
	(void)index;
	if (port) return 0;
	if (device == RETRO_DEVICE_KEYBOARD) return id < RETROK_LAST ? keys_held[id] : 0;
	if (device == RETRO_DEVICE_MOUSE) {
		int v;
		switch (id) {
		case RETRO_DEVICE_ID_MOUSE_X: v = mouse_dx; mouse_dx = 0; return (int16_t)v;
		case RETRO_DEVICE_ID_MOUSE_Y: v = mouse_dy; mouse_dy = 0; return (int16_t)v;
		case RETRO_DEVICE_ID_MOUSE_LEFT: return mouse_left;
		case RETRO_DEVICE_ID_MOUSE_RIGHT: return mouse_right;
		case RETRO_DEVICE_ID_MOUSE_MIDDLE: return mouse_middle;
		}
	}
	return 0;
}

/* ---- the environment ---- */
static char scratch_dir[512];
static const char *options[32];      /* --option: the core's own settings, "key=value" */
static int n_options;

static void core_log(enum retro_log_level level, const char *fmt, ...)
{
	if (level == RETRO_LOG_DEBUG) return;
	va_list a;
	va_start(a, fmt);
	fprintf(stderr, "core: %.1f s ", at_s());
	vfprintf(stderr, fmt, a);
	va_end(a);
}

static unsigned cell_cols = 80, cell_rows = 30;   /* the cell screen of this machine (core/cells.cpp) */

static bool on_environment(unsigned cmd, void *data)
{
	switch (cmd) {
	case MIDIDOS_ENVIRONMENT_PROGRAM:
		if (data && run.n_programs < MM_MAX_PROGRAMS) {
			snprintf(run.programs[run.n_programs], sizeof run.programs[0], "%s", (const char *)data);
			run.program_at[run.n_programs++] = now_s() - run_t0;
		}
		mm_pad_program(data);
		return true;
	case RETRO_ENVIRONMENT_PRIVATE | 3:                  /* the engine's sound can be fetched at any time, by one thread */
		if (!sound_apart || !data) return false;
		fetch_sound = *(void (**)(int16_t *, int))data;
		return fetch_sound != NULL;
	case RETRO_ENVIRONMENT_PRIVATE | 2:                  /* which cell screen */
		((unsigned *)data)[0] = cell_cols;
		((unsigned *)data)[1] = cell_rows;
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **)data = scratch_dir;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;
		v->value = NULL;
		if (!v->key) return false;
		for (int i = 0; i < n_options; i++) {
			size_t n = strlen(v->key);
			if (!strncmp(options[i], v->key, n) && options[i][n] == '=') v->value = options[i] + n + 1;
		}
#ifndef MIDIDOS_ENGINE_BUILD
		/* end when the program does, instead of going back to the core's start menu */
		if (!v->value && !strcmp(v->key, "dosbox_pure_menu_time")) v->value = "0";
#endif
		return v->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
		return true;
	case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
		key_event = ((const struct retro_keyboard_callback *)data)->callback;
		return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
		const struct retro_system_av_info *av = data;
		if (av->timing.fps > 1) core_fps = av->timing.fps;
		if (av->geometry.aspect_ratio > 0) aspect = av->geometry.aspect_ratio;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_GEOMETRY: {
		const struct retro_game_geometry *g = data;
		if (g->aspect_ratio > 0) aspect = g->aspect_ratio;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
		say("%s", ((const struct retro_message_ext *)data)->msg);
		return true;
	case RETRO_ENVIRONMENT_SHUTDOWN:
		core_ended = true;
		return true;
	case RETRO_ENVIRONMENT_GET_MIDI_INTERFACE:
		if (!midi_on) return false;
		*(struct retro_midi_interface *)data = midi_if;     /* DOSBox Pure passes the struct to fill */
		return true;
	default:
		return false;
	}
}

/* ---- main ---- */
static void on_signal(int s) { (void)s; quit_asked = 1; }

static void name_thread(const char *n)
{
#ifdef __linux__
	prctl(PR_SET_NAME, n, 0, 0, 0);
#else
	(void)n;
#endif
}

#if defined(MIDIDOS_ENGINE_BUILD) && defined(__linux__)
/* The MIDIDOS engine emulates on a thread of its own ("mididos-cpu"), draws on another ("mididos-pic"), and this one makes the
 * sound and shows the picture. On a processor with three cores or more the first gets a core to itself, which every other
 * thread of this program keeps off, and goes before other programs; so do the threads with the sound's deadlines. None of them
 * at real-time priority: they can be busy without end. (The sound device's own thread cannot, and is given it by the launcher.)
 * Core 2 when it is there: Linux serves interrupts on core 0, and Pockette the USB sound's on core 3. */
static bool cores_wanted = true;
static int engine_tid;

static void place_threads(void)
{
	cpu_set_t all, one, rest;
	DIR *d = opendir("/proc/self/task");
	int core = -1, n = 0, moved = 0;
	for (struct dirent *e; d && (e = readdir(d));) {
		char path[320], name[32] = "";
		snprintf(path, sizeof path, "/proc/self/task/%s/comm", e->d_name);
		FILE *f = e->d_name[0] == '.' ? NULL : fopen(path, "r");
		if (!f) continue;
		if (fgets(name, sizeof name, f) && !strncmp(name, "mididos-cpu", 11)) engine_tid = atoi(e->d_name);
		fclose(f);
	}
	if (engine_tid) emu_clock = (~(clockid_t)engine_tid << 3) | 6;      /* the kernel's number for another thread's processor time */
	if (engine_tid && cores_wanted && !sched_getaffinity(0, sizeof all, &all) && (n = CPU_COUNT(&all)) >= 3) {
		for (int c = 0; c < CPU_SETSIZE; c++) if (CPU_ISSET(c, &all) && (core < 0 || c <= 2)) core = c;
		CPU_ZERO(&one);
		CPU_SET(core, &one);
		rest = all;
		CPU_CLR(core, &rest);
		/* a session's programs share a core as one with other sessions' (autogroup), so its own weight goes up first; refused: as it was */
		FILE *g = fopen("/proc/self/autogroup", "w");
		if (g) { fputs("-10", g); fclose(g); }
		rewinddir(d);
		for (struct dirent *e; (e = readdir(d));) {
			const int tid = atoi(e->d_name);
			if (tid > 0 && !sched_setaffinity(tid, sizeof rest, tid == engine_tid ? &one : &rest)) moved++;
		}
		/* those started from here on, the sound's, take this thread's cores and priority */
		setpriority(PRIO_PROCESS, (id_t)engine_tid, -10);
		setpriority(PRIO_PROCESS, 0, -11);
		mm_synth_cores(1);
		errno = 0;
		const int nice_now = getpriority(PRIO_PROCESS, 0);
		say("cores: the emulating thread alone on core %d of %d, %d threads placed, the sound's at nice %d", core, n, moved, nice_now);
	} else say("cores: left to the system");
	if (d) closedir(d);
}
#endif

int main(int argc, char **argv)
{
	const char *core_path = getenv("MIDIDOS_CORE");
	const char *content = NULL, *soundfont = NULL;
#ifdef MIDIDOS_ENGINE_BUILD
	static char beside[1200];
	if (!core_path || !*core_path) {
		ssize_t n = readlink("/proc/self/exe", beside, sizeof beside - 64);
		beside[n > 0 ? n : 0] = 0;
		char *last = strrchr(beside, '/');
		strcpy(last ? last + 1 : beside, ENGINE_CORE);
		core_path = beside;
	}
#else
	if (!core_path || !*core_path) core_path = DEFAULT_CORE;
#endif
	for (int i = 1; i < argc; i++) {
		int n;
		if (!strcmp(argv[i], "--version")) { printf("mididos %s (%s)\n", MIDIDOS_VERSION, MIDIDOS_CORE_NAME); return 0; }
		else if (!strcmp(argv[i], "--core") && i + 1 < argc) core_path = argv[++i];
		else if (!strcmp(argv[i], "--midi") && i + 1 < argc) midi_device = argv[++i];
		else if (!strcmp(argv[i], "--synth") && i + 1 < argc && !strcmp(argv[i + 1], "none")) { synth_wanted = false; i++; }
		else if (!strcmp(argv[i], "--soundfont") && i + 1 < argc) soundfont = argv[++i];
		else if (!strcmp(argv[i], "--sound-queue") && i + 1 < argc && (n = atoi(argv[i + 1])) >= 10 && n <= 500) { audio_target_ms = n; i++; }
		else if (!strcmp(argv[i], "--sound-buffer") && i + 1 < argc && (n = atoi(argv[i + 1])) >= 128 && n <= 8192 && !(n & (n - 1))) { audio_buffer = n; i++; }
		else if (!strcmp(argv[i], "--stats") && i + 1 < argc) stats_dir = argv[++i];
#if defined(MIDIDOS_ENGINE_BUILD) && defined(__linux__)
		else if (!strcmp(argv[i], "--cores") && i + 1 < argc && !strcmp(argv[i + 1], "off")) { cores_wanted = false; i++; }
		else if (!strcmp(argv[i], "--sound") && i + 1 < argc && !strcmp(argv[i + 1], "with-pictures")) { sound_apart = false; i++; }
#endif
		else if (!strcmp(argv[i], "--option") && i + 1 < argc && n_options < 32) options[n_options++] = argv[++i];
		else if (argv[i][0] != '-' && !content) content = argv[i];
		else { content = NULL; break; }
	}
	size_t len = content ? strlen(content) : 0;
	if (len < 6 || strcasecmp(content + len - 5, ".conf")) {
		fprintf(stderr, "usage: mididos [--midi ALSA_DEVICE|none] [--synth none] [--soundfont FILE|none] [--sound-queue MS (10 to 500)] [--sound-buffer FRAMES (128 to 8192, a power of two)]\n"
		                "               [--stats FOLDER]\n"
		                "               [--core FILE] [--option KEY=VALUE]... FILE.conf | --version\n");
		return 2;
	}
	if (access(content, R_OK)) { say("cannot read %s", content); return 2; }
	say("%s (%s)", MIDIDOS_VERSION, MIDIDOS_CORE_NAME);
	run_t0 = now_s();
	if (!stats_dir) stats_dir = getenv("MIDIDOS_STATS_DIR");
	if (stats_dir && !*stats_dir) stats_dir = NULL;
	mm_hist_init(&run.frame_ms, 0.5);
	mm_hist_init(&run.gap_ms, 0.5);
	mm_hist_init(&run.queue_ms_at, 1.0);
	mm_hist_init(&run.oversleep_ms, 0.5);
	mm_sys_read(&run.start);
	if (stats_dir) {
		char path[700];
		if (mkdir(stats_dir, 0755) && access(stats_dir, W_OK)) { say("cannot write statistics to %s", stats_dir); stats_dir = NULL; }
		else {
			snprintf(path, sizeof path, "%s/timeline.tsv", stats_dir);
			timeline = fopen(path, "w");
			snprintf(path, sizeof path, "%s/underruns.tsv", stats_dir);
			dry_file = fopen(path, "w");
		}
	}
	if (timeline)
		fputs("t_s\tframes\tslow_frames\tframe_ms_mean\tframe_ms_worst\tqueue_ms_min\tqueue_ms_mean\tqueue_ms_max\tunderruns\tdropped\t"
		      "emu_cpu_pct\tproc_cpu_pct\tidle_pct\toversleep_ms_max\tcpu_mhz\ttemp_c\trep_elements\tmidi_in_bytes\tmidi_out_bytes\tloudest\n", timeline);
	if (dry_file) fputs("t_s\tms_since_sound\tcause\tworst_frame_ms_so_far\n", dry_file);

	const char *tmp = getenv("TMPDIR");
	snprintf(scratch_dir, sizeof scratch_dir, "%s/mididos.XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(scratch_dir)) { say("no temporary folder"); return 1; }

	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK)) { say("SDL: %s", SDL_GetError()); return 1; }
	if (SDL_InitSubSystem(SDL_INIT_AUDIO)) say("no sound: %s", SDL_GetError());
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	if (!video_open()) return 1;
	say("window open at %.1f s", at_s());
	splash(true);

	char midi_said[160];
	int midi_there;
	if (synth_wanted && mm_synth_built()) mm_midi_set_fallback(mm_synth_take, mm_synth_quiet);
	midi_on = mm_midi_open(midi_device, &midi_there, midi_said, sizeof midi_said, midi_news);
	if (midi_there) say("MIDI %s on %s", midi_there == MM_MIDI_OUT ? "out" : midi_there == MM_MIDI_IN ? "in" : "in and out", midi_said);
	else if (*midi_said) say("%s", midi_said);
	synth_on = midi_on && synth_wanted && mm_synth_built();

	/* tell DOS what it runs on: the core is given a copy of the configuration that sets it first thing */
	struct mm_machine machine = { .version = MIDIDOS_VERSION, .pad = SDL_NumJoysticks() > 0, .touch = SDL_GetNumTouchDevices() > 0,
	                              .midi = (midi_there & MM_MIDI_OUT) != 0 || synth_on,
	                              .midi_in = (midi_there & MM_MIDI_IN) != 0, .midi_port = midi_on };
	const char *model_file = getenv("MIDIDOS_MODEL_FILE");     /* for testing as another board (scripts/run-dos.sh) */
	mm_machine_look(&machine, model_file && *model_file ? model_file : "/proc/device-tree/model");
	mm_cells(&machine, &cell_cols, &cell_rows);
	const char *slash = strrchr(content, '/');
	static char told[800], report_text[600];
	snprintf(told, sizeof told, "%s/%s", scratch_dir, slash ? slash + 1 : content);
	const char *report_path = getenv("MIDIDOS_HOST_REPORT");
	if (!report_path || !*report_path) {
		snprintf(report_text, sizeof report_text, "%s/ANSIHOST.TXT", tmp && *tmp ? tmp : "/tmp");
		report_path = report_text;
	}
	const char *loaded = content;
	if (mm_report(&machine, content, told, report_path)) loaded = told;
	else say("the program will not be told about this machine: cannot write %s", told);

	if (!core_open(core_path)) return 1;
	say("core opened at %.1f s", at_s());
	core.set_environment(on_environment);
	core.set_video_refresh(on_video);
	core.set_audio_sample(on_audio_sample);
	core.set_audio_sample_batch(on_audio_batch);
	core.set_input_poll(on_input_poll);
	core.set_input_state(on_input_state);

	name_thread("mididos-emu");       /* the core's own threads take the name of the thread that makes them */
	rep_counter = dlsym(core.so, "mididos_rep_elements");
	core.init();
	splash(true);
	struct retro_game_info game = { loaded, NULL, 0, NULL };
	if (!core.load_game(&game)) { say("the core refused %s", content); return 1; }
	say("program loaded at %.1f s", at_s());
	core.set_controller_port_device(0, RETRO_DEVICE_NONE);   /* the pad is read here, not by the core's mapper */
	struct retro_system_av_info av;
	core.get_system_av_info(&av);
	if (av.timing.fps > 1) core_fps = av.timing.fps;
	if (av.geometry.aspect_ratio > 0) aspect = av.geometry.aspect_ratio;
	name_thread("mididos");
#if defined(MIDIDOS_ENGINE_BUILD) && defined(__linux__)
	const char *cores = getenv("MIDIDOS_CORES");
	if (cores && !strcmp(cores, "off")) cores_wanted = false;
	const char *how_sound = getenv("MIDIDOS_SOUND");          /* as --sound; for a launcher that cannot give options, and to compare */
	if (how_sound && !strcmp(how_sound, "with-pictures")) sound_apart = false;
	place_threads();
#endif
	audio_open((unsigned)(av.timing.sample_rate + 0.5));
	run.audio_rate = audio_rate;
	run.audio_driver = audio ? SDL_GetCurrentAudioDriver() : NULL;
	if (synth_on && !(audio && mm_synth_start(audio_rate, find_bank(soundfont, core_path), midi_news))) {
		synth_on = false;
		if (audio) say("the built-in synthesizer could not start");
	}
	if (synth_on) say("built-in synthesizer: plays MIDI while no device takes it");
	run.buffer_frames = audio_buffer;
	run.queue_ms = audio_target_ms;

	/* A program that ends before the first frame leaves the core without a video mode: no frame rate, and the next retro_run would
	 * ask for gigabytes of silence (DOSBox Pure at the pinned commit). It has ended, so do not run it again. */
	if (!(av.timing.fps > 10)) {
		say("the program ended at once");
		core_ended = true;
	}

	if (audio && fetch_sound && !core_ended) {          /* after the synthesizer, which it mixes in, and after place_threads, whose cores and priority it takes */
		sem_init(&store_room, 0, 0);
		if (audio_target_ms * (double)audio_rate / 1000 < audio_buffer * 1.25) audio_target_ms = (int)(audio_buffer * 1250.0 / audio_rate) + 1;      /* less than the device takes at once would never do */
		store_running = !pthread_create(&store_thread, NULL, keep_sound, NULL);
		if (store_running) say("sound: fetched by a thread of its own, apart from the pictures");
		else say("no sound: its thread could not start");
	}
	const double began = now_s();
	double due = began;
	sec_t0 = began;
	sec_emu_cpu0 = cpu_s(emu_clock);
	sec_proc_cpu0 = cpu_s(CLOCK_PROCESS_CPUTIME_ID);
	while (!quit_asked && !core_ended) {
		const double started = now_s();
		core.run();
		if (audio_started) frame_took(now_s() - started);
		double frame = 1.0 / core_fps;
		static unsigned dry;
		for (; dry != atomic_load(&store_dry); dry++) ran_dry();
		if (audio_started && !store_running) {          /* keep about that much queued: run a hair slower when ahead, faster when behind */
			double off = (queued_ms() - audio_target_ms) / audio_target_ms;
			if (off > 1) off = 1;
			if (off < -1) off = -1;
			frame *= 1.0 + off * 0.01;
		}
		due += frame;
		double wait = due - now_s();
		if (wait > 0) {
			struct timespec t = { (time_t)wait, (long)((wait - (time_t)wait) * 1e9) };
			const double slept_from = now_s();
			nanosleep(&t, NULL);
			const double slept = now_s() - slept_from, late = (slept - wait) * 1000;
			run.sleep_s += slept;
			sec_slept += slept;
			mm_hist_add(&run.oversleep_ms, late);
			if (late > sec_over_max) sec_over_max = late;
		} else if (wait < -0.1) due = now_s();   /* far behind: do not race to catch up */
		if (now_s() - sec_t0 >= 1.0) second_row();
	}

	const double ran = now_s() - began;
	say("ended after %.0f s: %lu frames (%.1f a second), %lu shown, %lu rows uploaded, %lu sound underruns, %lu samples dropped",
	    ran, frames_in, ran > 0 ? frames_in / ran : 0, frames_shown, rows_sent, underruns, dropped);
	if (frames_run)
		say("underruns: %lu in the first 5 s, %lu with the emulator behind, %lu with it on time; a frame took %.1f ms on average, "
		    "%.0f ms at worst, %lu of %lu longer than they last", ran_dry_start, ran_dry_slow, ran_dry_on_time,
		    frame_ms_total / frames_run, worst_frame * 1000, frames_slow, frames_run);

	/* the figures that need the threads and the core alive */
	run.ran_s = ran;
	const double emu_cpu = cpu_s(emu_clock);
	if (emu_cpu > run.emu_cpu_s) run.emu_cpu_s = emu_cpu;
	run.proc_cpu_s = cpu_s(CLOCK_PROCESS_CPUTIME_ID);
	run.n_threads = mm_threads(run.threads, MM_MAX_THREADS);
	mm_sys_read(&run.end);
	if (run.end.temp_c > run.temp_max) run.temp_max = run.end.temp_c;
	if (rep_counter) { run.rep_known = 1; run.rep_elems = *rep_counter; }

	sound_apart_end();
	alarm(10);                        /* a core that will not stop must not hold the screen */
	core.unload_game();
	core.deinit();
	if (audio) SDL_CloseAudioDevice(audio);
	unsigned long midi_lost = mm_midi_close();    /* after the core, which ends by silencing every channel */
	if (midi_lost) say("%lu MIDI bytes could not be sent", midi_lost);
	if (synth_on) {                   /* after MIDI, whose last bytes it may still take */
		struct mm_synth_stats ss;
		mm_synth_stop();
		mm_synth_stats_get(&ss);
		say("built-in synthesizer: %lu MIDI bytes, loudest %d (32767 is full scale), %lu of %lu frames late, %u frames "
		    "rendered ahead, %.1f s of processor time; sound bank %s", ss.bytes, ss.loudest, ss.short_frames, ss.frames,
		    ss.ahead, ss.cpu_s, ss.bank > 0 ? "in" : ss.bank < 0 ? "not read" : "none or still reading");
		say("limiter: %.2f s of the sound turned down, to %.0f %% at the least; %lu samples cut off", ss.limited / (double)audio_rate,
		    ss.least * 100, ss.cut);
	}
	if (stats_dir) {
		struct mm_midi_stats ms;
		mm_midi_stats_get(&ms);
		run.version = MIDIDOS_VERSION;
		run.core_pin = MIDIDOS_CORE_NAME;
		run.fps = core_fps;
		run.frames = frames_run;
		run.frames_slow = frames_slow;
		run.frames_shown = frames_shown;
		run.underruns = underruns;
		run.dry_start = ran_dry_start;
		run.dry_slow = ran_dry_slow;
		run.dry_on_time = ran_dry_on_time;
		run.dropped = dropped;
		run.midi = midi_on ? &ms : NULL;
		if (timeline) { fclose(timeline); timeline = NULL; }
		if (dry_file) { fclose(dry_file); dry_file = NULL; }
		char path[700];
		snprintf(path, sizeof path, "%s/run.txt", stats_dir);
		FILE *f = fopen(path, "w");
		if (f) { mm_run_report(f, &run); fclose(f); say("figures for tuning are in %s", stats_dir); }
		else say("cannot write %s", path);
	}
	SDL_Quit();
	unlink(told);                     /* the core reads it again when the machine restarts, so only now */
	rmdir(scratch_dir);
	return 0;
}
