// Runs one DOS program with no window: for tests and measuring.
// -l gives the load after so many seconds, as the app shows it: the machine's thread, its pictures taken 60 times a second.
// -i: MIDI that comes in after so many seconds. The keys may be written with a wait, as 1C,2.5 : half a second or what is said until the next.
// -n: no VESA, a plain VGA.
//   run bench FOLDER      how fast this computer is
//   run parts FOLDER      the same, one kind of work at a time, and three seconds on end
//   run [-t SECONDS] [-d FOLDER_D] [-w SOUND.raw] [-p PICTURE.ppm] [-e NAME=VALUE]... [-s SECONDS_BEFORE_KEYS] [-k KEYS] [-l SECONDS] [-m SOUNDFONT|own] [-x MIPS] [-n] [-o MIDI.txt] [-v VOICES] [-r SOUND_IN.raw] [-i "SECONDS HEX..."]... FOLDER_C PROGRAM [ARGUMENTS]
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include "bench.h"
#include "machine.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static double cpu(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static void text(void *u, const char *s) { (void)u; fprintf(stderr, "machine: %s\n", s); }
static long midi_bytes; static FILE *midi_file;              // a message a line
static void midi(void *u, const uint8_t *b, int n) { (void)u; midi_bytes += n; if (midi_file) for (int i = 0; i < n; i++) fprintf(midi_file, "%02X%c", b[i], i == n - 1 ? '\n' : ' '); }
// -r: a file of 16-bit samples, one channel at 48000, is the microphone: from a tenth of a second after a program asks, as a device would, until it is told to stop
static int16_t *heard; static long heard_n; static volatile double ear;
static void wanted(void *u, bool on) { (void)u; ear = on ? now() + 0.1 : 0; fprintf(stderr, "sound in %s\n", on ? "asked for" : "no longer needed"); }
static double sound_cpu; static volatile bool running = true; static FILE *sound;
static void *audio(void *p) {                               // in real time, as a device's sound thread
    int16_t b[1024]; double at = now();
    while (running) {
        machine_audio(p, b, 512); if (sound) fwrite(b, 1, sizeof b, sound);
        static long given; static double was; double e = ear;
        if (e != was) { was = e; given = 0; }                 // asked again: from its beginning
        if (heard && e && now() > e) for (long due = (long)((now() - e) * 48000); given < due && given < heard_n;) { long n = heard_n - given < 480 ? heard_n - given : 480; machine_sound_in(p, heard + given, (int)n, 48000); given += n; }
        at += 512.0 / MACHINE_RATE; double d = at - now();
        if (d > 0) usleep((useconds_t)(d * 1e6));
    }
    sound_cpu = cpu();
    return NULL;
}
static bool told(void *u, int second, double mips, double real) { (void)u; printf("second %d: %.0f million instructions, %.0f in real time\n", second, mips, real); return true; }
int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "parts")) { bool ok = true; for (int i = 0; i < BENCH_PARTS; i++) { double t = bench_part(argv[2], i); printf("%s %.1f ms\n", bench_part_names[i], t); ok = ok && t > 0; } return !bench_long(argv[2], 3, told, NULL) || !ok; }
    if (argc == 3 && !strcmp(argv[1], "bench")) { Bench b; bool ok = bench_run(argv[2], &b); printf("processor %.0f million instructions a second, synthesizer %.0f times real time\n", b.mips, b.synth); return !ok; }
    const char *env[40] = {"PATH=C:\\", "COMSPEC=C:\\COMMAND.COM", "BLASTER=A220 I7 D1 H5 T6", "ULTRASND=240,3,3,5,5", NULL}; const char *come[16]; int comes = 0; int envs = 4, o; double limit = 60, before = 0.5, from = 0; const char *picture = NULL, *keys = "";
    MachineSetup s = { .text = text, .midi_out = midi, .sound_in = wanted };
    while ((o = getopt(argc, argv, "t:d:w:p:e:k:s:l:m:x:o:v:i:r:n")) != -1) switch (o) {
        case 'r': { FILE *f = fopen(optarg, "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); heard_n = ftell(f) / 2; rewind(f); heard = malloc((size_t)heard_n * 2 + 2); heard_n = (long)fread(heard, 2, (size_t)heard_n, f); fclose(f); break; }
        case 'n': s.no_vesa = true; break;
        case 't': limit = atof(optarg); break; case 'd': s.drive_d = optarg; break; case 'w': sound = fopen(optarg, "wb"); break;
        case 'p': picture = optarg; break; case 'e': if (envs < 38) { env[envs++] = optarg; env[envs] = NULL; } break; case 'k': keys = optarg; break; case 'm': s.synth = true; s.bank = strcmp(optarg, "own") ? optarg : NULL; break; case 'o': midi_file = fopen(optarg, "w"); break; case 'i': if (comes < 16) come[comes++] = optarg; break; case 'v': s.voices = atoi(optarg); break; case 'x': s.mips = atof(optarg); break; case 'l': from = atof(optarg); break; case 's': before = atof(optarg); break; default: return 2; }
    if (argc - optind < 2) { fprintf(stderr, "run: a folder and a program are needed\n"); return 2; }
    s.drive_c = argv[optind]; s.env = env;
    Machine *m = machine_new(&s); pthread_t t;
    if (!machine_start(m, argv[optind + 1], argc - optind > 2 ? argv[optind + 2] : "")) return 3;
    pthread_create(&t, NULL, audio, m);
    double start = now(), key = start + before; bool more; int held = 0, with = 0;
    while ((more = limit <= 0 || machine_run(m)) && now() - start < limit) {
        if (from) {
            static double shown, wall, used; static int pictures; double t = now();
            if (t - shown >= 1.0 / 60 && machine_picture_changed(m)) { int w, h; machine_picture(m, &w, &h); shown = t; pictures++; }
            if (!wall && t - start >= from) { wall = t; used = cpu(); pictures = 0; }
            if (wall && t - wall >= 6) { fprintf(stderr, "load %.0f %%, %d pictures a second\n", (cpu() - used) / (t - wall) * 100, pictures / 6); from = 0; }
        }
        if (held && now() > key - 0.2) {                    // a key is down for a fifth of a second
            machine_key(m, held, false); if (with) machine_key(m, with, false);
            held = with = 0;
        } else if (*keys && now() > key) {
            int c = (int)strtol(keys, (char **)&keys, 16); machine_key(m, c, true);
            if (*keys == '+') { with = c; keys++; key = now() + 0.1; continue; }         // 1D+1C: Ctrl, and Enter a tenth of a second later, as a person does
            held = c; key = now() + 0.4;
            if (*keys == ',') key = now() + strtod(keys + 1, (char **)&keys);
            if (*keys) keys++;
        }
        for (int i = 0; i < comes; i++) if (come[i]) {
            char *e; double at = strtod(come[i], &e);
            if (now() - start < at) continue;
            uint8_t b[4096]; int n = 0;
            while (*e && n < 4096) { char *f; long v = strtol(e, &f, 16); if (f == e) break; b[n++] = (uint8_t)v; e = f; }
            machine_midi_in(m, b, n); come[i] = NULL;
        }
    }
    running = false; pthread_join(t, NULL);
    if (picture) { int w, h; machine_picture(m, &w, &h); usleep(140000);       // blinking letters come with the second one
        const uint32_t *p = machine_picture(m, &w, &h); FILE *f = fopen(picture, "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int y = 0; y < h; y++, p += MACHINE_W) for (int i = 0; i < w; i++) { fputc((int)(p[i] >> 16 & 255), f); fputc((int)(p[i] >> 8 & 255), f); fputc((int)(p[i] & 255), f); } fclose(f); }
    if (sound) fclose(sound);
    struct rusage u; getrusage(RUSAGE_SELF, &u);
    fprintf(stderr, "%s after %.1f s, exit code %d, processor %.1f s, MIDI bytes %ld\n", more ? "stopped" : "ended", now() - start, machine_exit_code(m), (double)u.ru_utime.tv_sec + u.ru_utime.tv_usec / 1e6, midi_bytes);
    if (more && getenv("MACHINE_WHERE")) for (int i = 0, n = atoi(getenv("MACHINE_WHERE")); i < (n > 1 ? n : 4); i++) { char t[300]; machine_where(m, t, sizeof t); fprintf(stderr, "at %s\n", t); if (n > 1) machine_one(m); else machine_run(m); }
    MachineCounts k = machine_counts(m);
    fprintf(stderr, "%lld M instructions, halted %.1f s, waited %.1f s in %ld rests, %ld interrupts, %ld DOS and BIOS calls, sound thread %.2f s, %ld rests of the speed limit\n", k.instructions / 1000000, k.halted_us / 1e6, k.waited_us / 1e6, k.waits, k.interrupts, k.traps, sound_cpu, k.paced);
    int code = more ? 124 : machine_exit_code(m);
    machine_free(m);
    if (midi_file) fclose(midi_file);
    return code;
}
