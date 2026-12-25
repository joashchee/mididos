#include "bench.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bench_com.h"
#include "machine.h"
#include "midi.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static double cpu(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
bool bench_run(const char *folder, Bench *b) {
    char path[1200]; snprintf(path, sizeof path, "%s/BENCH.COM", folder);
    FILE *f = fopen(path, "wb"); bool ok = f && fwrite(BENCH_COM, 1, sizeof BENCH_COM, f) == sizeof BENCH_COM;
    if (f) fclose(f);
    MachineSetup s = { .drive_c = folder };
    Machine *m = ok ? machine_new(&s) : NULL;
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
