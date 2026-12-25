// FM notes by what is heard: the time between them, with the sound asked for late, in bunches and by a slightly wrong clock, as devices do; a key let
// go and struck again in the same microsecond is a new note; nothing written is lost when nobody listens; and the timers answer at once.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "fm.h"
static const int RATE = 44100, BLOCK = 512, SECONDS = 8, APART = 37000;         // a note each 37 ms: it falls anywhere in a block
static void set(Fm *f, int r, int v, uint64_t t) { fm_write(f, 0, (uint8_t)r, t); fm_write(f, 1, (uint8_t)v, t); }
static void voice(Fm *f, uint64_t t, bool dies) {        // one operator heard, struck at full strength; it holds until let go, or dies away by itself
    set(f, 0x20, 0x21, t); set(f, 0x23, dies ? 0x01 : 0x21, t); set(f, 0x40, 0x3F, t); set(f, 0x43, 0, t); set(f, 0x60, 0xF0, t); set(f, 0x63, dies ? 0xFA : 0xF0, t);
    set(f, 0x80, 0x0F, t); set(f, 0x83, dies ? 0xFA : 0x0F, t); set(f, 0xC0, 0x31, t); set(f, 0xA0, 0x44, t); set(f, 0xB0, 0x12, t);
}
static uint64_t on_time(int) { return 0; }
static uint64_t uneven(int n) { return (uint64_t)(n * 7919 % 13) * 600; }                          // 0 to 7 ms
static uint64_t in_pairs(int n) { return n % 2 ? 0 : BLOCK * 1000000ull / RATE; }                  // two blocks at one instant: 1024 frames asked for
static uint64_t held_up(int n) { int k = n % 40; return k < 8 ? (uint64_t)(8 - k) * 11000 : 0; }   // stopped for 88 ms, then catching up
static uint64_t slow(int n) { return (uint64_t)n * 2; }                                            // the device's clock is 170 millionths slow
static int late(const char *name, uint64_t (*by)(int), bool again) {
    Fm *f = fm_new(); std::vector<int16_t> out((size_t)(RATE * SECONDS + BLOCK) * 2); uint64_t next = 2000000; int sent = 0; bool down = false;
    voice(f, 900000, again);
    for (int n = 0; n * BLOCK < RATE * SECONDS; n++) {
        uint64_t now = 1000000 + (uint64_t)(n + 1) * BLOCK * 1000000 / RATE + by(n);
        while (next <= now && next < 8500000) {
            if (again) { set(f, 0xB0, 0x12, next); set(f, 0xB0, 0x32, next); sent++; next += APART; }            // let go and struck at once
            else { down = !down; set(f, 0xB0, down ? 0x32 : 0x12, next); sent += down; next += down ? 15000 : APART - 15000; }
        }
        fm_add(f, &out[(size_t)n * BLOCK * 2], BLOCK, RATE, now);
    }
    fm_free(f);
    int heard = 0, still = RATE; double worst = 0, last = 0;
    for (int i = 0; i < RATE * SECONDS; i++) {
        if (abs(out[(size_t)i * 2]) < 400) { still++; continue; }
        if (still > RATE / 250) { if (heard++) worst = std::fmax(worst, std::fabs((i - last) * 1000 / RATE - APART / 1000.0)); last = i; }
        still = 0;
    }
    if (heard == sent && sent > 150 && worst < 0.5) return 0;
    printf("FAIL FM%s, sound asked for %s: %d of %d notes heard, up to %.1f ms from their time\n", again ? " struck again" : "", name, heard, sent, worst); return 1;
}
static int unheard() {                                   // far more than waits at most, then a note
    Fm *f = fm_new(); uint64_t t = 1000000; voice(f, t, false);
    for (int i = 0; i < 200000; i++) set(f, 0x40, 0x3F, ++t);
    set(f, 0xB0, 0x32, ++t); int loud = 0;
    for (int n = 0; n < 40; n++) { int16_t b[BLOCK * 2] = {0}; t += BLOCK * 1000000 / RATE; fm_add(f, b, BLOCK, RATE, t); for (int16_t v : b) loud += abs(v) > 400; }
    fm_free(f); if (loud > 1000) return 0;
    printf("FAIL FM: writes lost when nobody listens\n"); return 1;
}
static int timers() {                                    // as programs look for the card
    Fm *f = fm_new(); uint64_t t = 1000000; set(f, 4, 0x60, t); set(f, 4, 0x80, t); int a = fm_status(f, t) & 0xE0;
    set(f, 2, 0xFF, t); set(f, 4, 0x21, t); int b = fm_status(f, t + 40) & 0xE0, c = fm_status(f, t + 120) & 0xE0; fm_free(f);
    if (a == 0 && b == 0 && c == 0xC0) return 0;
    printf("FAIL FM timers: %02X %02X %02X\n", a, b, c); return 1;
}
int main() {
    int failed = unheard() | timers();
    for (bool again : {false, true}) failed |= late("on time", on_time, again) | late("unevenly", uneven, again) | late("in pairs", in_pairs, again) | late("after a hold-up", held_up, again) | late("by a slow clock", slow, again);
    return failed;
}
