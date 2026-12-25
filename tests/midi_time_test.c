// The time between notes, with the sound asked for late, in bunches and by a slightly wrong clock, as devices do. A stand-in for the synthesizer
// notes the frame each byte reaches it at.
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midi.h"
enum { RATE = 44100, BLOCK = 512, SECONDS = 12, APART = 37000 };                // a note each 37 ms: it falls anywhere in a block
static long made, came[1000]; static int heard, muddled;
void *midi_new(uint32_t rate) { (void)rate; return &made; }
void midi_free(void *m) { (void)m; }
bool midi_bank(const void *m, const char *path) { (void)m; (void)path; return true; }
void midi_voices(void *m, uint32_t most) { (void)m; (void)most; }
void midi_take(void *m, uint8_t b) { (void)m; if (b != (heard & 127)) muddled++; if (heard < 1000) came[heard++] = made; }
void midi_render(void *m, float *l, float *r, size_t n) { (void)m; memset(l, 0, n * sizeof *l); memset(r, 0, n * sizeof *r); made += (long)n; }
static uint64_t on_time(int n) { (void)n; return 0; }
static uint64_t uneven(int n) { return (uint64_t)(n * 7919 % 13) * 600; }                          // 0 to 7 ms
static uint64_t in_pairs(int n) { return n % 2 ? 0 : BLOCK * 1000000ull / RATE; }                  // two blocks at one instant: 1024 frames asked for
static uint64_t held_up(int n) { int k = n % 40; return k < 8 ? (uint64_t)(8 - k) * 11000 : 0; }   // stopped for 88 ms, then catching up
static uint64_t slow(int n) { return (uint64_t)n * 2; }                                            // the device's clock is 170 millionths slow
static int late(const char *name, uint64_t (*by)(int)) {
    static int16_t out[BLOCK * 2]; Player *p = player_new(RATE, NULL, 0); uint64_t next = 2000000; int sent = 0; double worst = 0;
    made = heard = muddled = 0;
    for (int n = 0; n * BLOCK < RATE * SECONDS; n++) {      // a second of silence, then the notes
        uint64_t now = 1000000 + (uint64_t)(n + 1) * BLOCK * 1000000 / RATE + by(n);
        for (; next <= now && next < 12000000; next += APART) player_byte(p, (uint8_t)(sent++ & 127), next);
        memset(out, 0, sizeof out); player_add(p, out, BLOCK, now);
    }
    player_free(p);
    for (int i = 1; i < heard; i++) worst = fmax(worst, fabs((double)(came[i] - came[i - 1]) * 1000 / RATE - APART / 1000.0));
    if (heard == sent && sent > 250 && !muddled && worst < 2) return 0;          // the synthesizer takes bytes every 64 frames: 1.5 ms
    printf("FAIL notes, sound asked for %s: %d of %d came, %d out of order, up to %.1f ms from their time\n", name, heard, sent, muddled, worst); return 1;
}
int main(void) { return late("on time", on_time) | late("unevenly", uneven) | late("in pairs", in_pairs) | late("after a hold-up", held_up) | late("by a slow clock", slow); }
