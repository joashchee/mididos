#include "midi.h"
#include "steady.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct Midi Midi;                                   // synth/src/lib.rs
Midi *midi_new(uint32_t rate);
void midi_free(Midi *m);
bool midi_bank(const Midi *m, const char *path);
void midi_voices(Midi *m, uint32_t most);
void midi_take(Midi *m, uint8_t b);
void midi_render(Midi *m, float *left, float *right, size_t frames);

#define RING 65536u
#define STEP 64
struct Player {
    Midi *midi; int rate; char *bank; pthread_t reader; bool reading;
    struct { uint64_t at; uint8_t b; } ring[RING]; _Atomic uint32_t head, tail;
    int heard; float gain;                                  // frames until the synthesizer may rest; the limiter's
    float level; Steady clock;
};
static void *read_bank(void *o) { Player *p = o; midi_bank(p->midi, p->bank); return NULL; }
Player *player_new(int rate, const char *bank, int voices) {
    Player *p = calloc(1, sizeof *p);
    p->midi = midi_new((uint32_t)rate); p->rate = rate; p->gain = 1;
    if (voices > 0) midi_voices(p->midi, (uint32_t)voices);
    p->level = bank ? 0.874f : 0.866f;                      // the loudest reference song then peaks just below full scale
    if (bank) { p->bank = strdup(bank); p->reading = !pthread_create(&p->reader, NULL, read_bank, p); }
    return p;
}
void player_free(Player *p) {
    if (!p) return;
    if (p->reading) pthread_join(p->reader, NULL);
    midi_free(p->midi); free(p->bank); free(p);
}
void player_byte(Player *p, uint8_t b, uint64_t now) {
    uint32_t h = atomic_load_explicit(&p->head, memory_order_relaxed);
    if (h - atomic_load_explicit(&p->tail, memory_order_acquire) == RING) return;           // nobody listens
    p->ring[h % RING].at = now; p->ring[h % RING].b = b;
    atomic_store_explicit(&p->head, h + 1, memory_order_release);
}
void player_add(Player *p, int16_t *out, int frames, uint64_t now) {
    float l[512], r[512], want[512 / STEP + 1];
    uint32_t t = atomic_load_explicit(&p->tail, memory_order_relaxed), h = atomic_load_explicit(&p->head, memory_order_acquire);
    if (frames > 512) frames = 512;
    if (t != h) p->heard = p->rate * 12;                    // the longest release and the reverb after it
    bool silent = !p->heard && p->gain == 1;
    double length, start = steady(&p->clock, p->rate, frames, now, silent, &length);
    if (silent) return;
    // a little over a block late, each byte at its own place in the block: the distance between two notes is as the program played them
    for (int at = 0; at < frames; at += STEP) {
        int n = frames - at < STEP ? frames - at : STEP;
        double until = start + length * (at + n) / frames;
        for (; t != h && (double)p->ring[t % RING].at < until; t++) midi_take(p->midi, p->ring[t % RING].b);
        midi_render(p->midi, l + at, r + at, (size_t)n);
        float peak = 0;
        for (int i = at; i < at + n; i++) {
            l[i] = l[i] * p->level + out[i * 2] / 32768.0f; r[i] = r[i] * p->level + out[i * 2 + 1] / 32768.0f;
            peak = fmaxf(peak, fmaxf(fabsf(l[i]), fabsf(r[i])));
        }
        want[at / STEP] = peak > 0.98f ? 0.98f / peak : 1;
    }
    atomic_store_explicit(&p->tail, t, memory_order_release);
    p->heard = p->heard > frames ? p->heard - frames : 0;
    // turned down before what is too loud comes, and slowly up again (about 150 ms)
    for (int at = 0, k = 0; at < frames; at += STEP, k++) {
        int n = frames - at < STEP ? frames - at : STEP;
        float next = at + STEP < frames ? want[k + 1] : want[k], goal = fminf(want[k], next), from = p->gain, up = from + (1 - from) * 0.01f;
        if (up > 0.9999f) up = 1;
        float to = fminf(goal, up);
        for (int i = 0; i < n; i++) {
            float g = fminf(from + (to - from) * (float)(i + 1) / (float)n, want[k]), x = l[at + i] * g * 32767, y = r[at + i] * g * 32767;
            out[(at + i) * 2] = (int16_t)fmaxf(-32768, fminf(32767, x)); out[(at + i) * 2 + 1] = (int16_t)fmaxf(-32768, fminf(32767, y));
        }
        p->gain = to;
    }
}
