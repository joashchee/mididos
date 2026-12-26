#include "bench.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bench_com.h"
#include "machine.h"
#include "midi.h"
#include "parts_com.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static double cpu(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static Machine *with(const char *folder, char path[1200], const unsigned char *com, size_t size) {
    snprintf(path, 1200, "%s/BENCH.COM", folder);
    FILE *f = fopen(path, "wb"); bool ok = f && fwrite(com, 1, size, f) == size;
    if (f) fclose(f);
    MachineSetup s = { .drive_c = folder };
    return ok ? machine_new(&s) : NULL;
}
const char *const bench_part_names[BENCH_PARTS] = { "words", "copies", "maths", "planes", "ports", "calls" };
double bench_part(const char *folder, int part) {
    char path[1200], which[2] = { (char)('1' + part), 0 }; double best = -1;
    for (int i = 0; i < 3; i++) {
        Machine *m = with(folder, path, PARTS_COM, sizeof PARTS_COM);
        if (m && machine_start(m, "C:\\BENCH.COM", which)) {
            double c = cpu(), t = now(); bool more;
            while ((more = machine_run(m)) && now() - t < 20) ;
            double took = (cpu() - c) * 1000;
            if (!more && !machine_crashed(m) && !machine_exit_code(m) && (best < 0 || took < best)) best = took;
        }
        machine_free(m); unlink(path);
    }
    return best;
}
bool bench_long(const char *folder, int seconds, bool (*each)(void *user, int second, double mips, double real), void *user) {
    char path[1200]; Machine *m = with(folder, path, BENCH_COM, sizeof BENCH_COM); bool good = m && machine_start(m, "C:\\BENCH.COM", "");
    for (int i = 1; good && i <= seconds; i++) {
        long long n = machine_counts(m).instructions; double t = now(), c = cpu();
        while (now() - t < 1 && (good = machine_run(m))) ;
        double did = (double)(machine_counts(m).instructions - n) / 1e6;
        if (!each(user, i, did / (cpu() - c), did / (now() - t))) break;
    }
    machine_free(m); unlink(path); return good;
}
bool bench_run(const char *folder, Bench *b) {
    char path[1200]; Machine *m = with(folder, path, BENCH_COM, sizeof BENCH_COM);
    b->mips = b->synth = 0;
    if (m && machine_start(m, "C:\\BENCH.COM", "")) {
        double t = now();                                           // the device takes a moment to give its full speed
        while (now() - t < 0.4 && machine_run(m)) ;
        for (int i = 0; i < 4; i++) {                               // the best of four: something else may be running
            long long n = machine_counts(m).instructions; t = now(); double c = cpu();
            while (now() - t < 0.2 && machine_run(m)) ;
            double mips = (double)(machine_counts(m).instructions - n) / 1e6 / (cpu() - c);
            if (mips > b->mips) b->mips = mips;
        }
    }
    machine_free(m); unlink(path);
    Player *p = player_new(MACHINE_RATE, NULL, 0);
    for (int i = 0; i < 32; i++) { uint8_t c = (uint8_t)(i % 8), n[5] = {0xC0 | c, (uint8_t)(c * 8 + 40), 0x90 | c, (uint8_t)(48 + i), 90}; for (int k = 0; k < 5; k++) player_byte(p, n[k], 1); }
    int16_t out[1024]; uint64_t at = 1000000;
    for (int k = 0; k < 4; k++) {
        double c = cpu();
        for (int i = 0; i < 43; i++, at += 11610) { memset(out, 0, sizeof out); player_add(p, out, 512, at); }                   // half a second
        double times = 43 * 512.0 / MACHINE_RATE / (cpu() - c);
        if (times > b->synth) b->synth = times;
    }
    player_free(p);
    return b->mips > 0 && b->synth > 0;
}
