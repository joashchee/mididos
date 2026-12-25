// The speaker by itself, given exact times instead of a clock: 1000 Hz by the timer, 500 Hz by the line alone, silence after. Every wave is measured.
// Then the same with the sound asked for late, in bunches and by a slightly wrong clock, as devices do: no wave is lost or bent.
#include <stdio.h>
#include <stdint.h>
#include "speaker.h"
enum { RATE = 44100, BLOCK = 512 };
static int exact(void) {
    static int16_t out[RATE * 2 * 2 + BLOCK * 2]; Speaker *s = speaker_new(RATE); int failed = 0; uint8_t bits = 0;
    speaker_timer(s, 0x43, 0xB6, 1000); speaker_timer(s, 0x42, 1193 & 255, 1000); speaker_timer(s, 0x42, 1193 >> 8, 1000);
    int moved = 0;
    for (int at = 0; at < RATE * 2; at += BLOCK) {          // what happens up to a block's end is told before it is asked for
        uint64_t end = (uint64_t)(at + BLOCK) * 1000000 / RATE;
        if (at == 0) speaker_port(s, bits = 3, 1000);
        for (; moved <= 500 && 500000 + (uint64_t)moved * 1000 <= end; moved++) speaker_port(s, bits = moved == 500 ? 0 : (uint8_t)(moved & 1 ? 0 : 2), 500000 + (uint64_t)moved * 1000);
        speaker_add(s, out + at * 2, BLOCK, end);
    }
    int last = 0, count[2] = {0}, wrong = 0;
    for (int i = 1; i < RATE * 2; i++) {
        if (out[i * 2] != out[i * 2 + 1]) wrong++;
        if (!(out[i * 2 - 2] <= 0 && out[i * 2] > 0)) continue;
        double hz = (double)RATE / (i - last), t = (double)i / RATE; last = i;
        if (t > 0.01 && t < 0.499) { count[0]++; if (hz < 970 || hz > 1030) wrong++; }
        if (t > 0.504 && t < 0.999) { count[1]++; if (hz < 490 || hz > 510) wrong++; }
    }
    int loud = 0; for (int i = RATE * 3 / 2 * 2; i < RATE * 2 * 2; i++) if (out[i] > 40 || out[i] < -40) loud++;
    if (count[0] < 487 || count[0] > 490 || count[1] < 246 || count[1] > 249 || wrong || loud) { printf("FAIL speaker by exact times: %d and %d waves, %d wrong, %d loud after it\n", count[0], count[1], wrong, loud); failed = 1; }
    speaker_free(s); return failed;
}
// how late the call for each block is, in microseconds
static uint64_t on_time(int n) { (void)n; return 0; }
static uint64_t uneven(int n) { return (uint64_t)(n * 7919 % 13) * 600; }                          // 0 to 7 ms
static uint64_t in_pairs(int n) { return n % 2 ? 0 : BLOCK * 1000000ull / RATE; }                  // two blocks at one instant: 1024 frames asked for
static uint64_t held_up(int n) { int k = n % 40; return k < 8 ? (uint64_t)(8 - k) * 11000 : 0; }   // stopped for 88 ms, then catching up
static uint64_t slow(int n) { return (uint64_t)n * 2; }                                            // the device's clock is 170 millionths slow
static int late(const char *name, uint64_t (*by)(int)) {
    enum { SECONDS = 8 }; static int16_t out[(RATE * SECONDS + BLOCK) * 2]; Speaker *s = speaker_new(RATE); uint8_t bits = 0; uint64_t next = 1000000;
    for (int n = 0; n * BLOCK < RATE * SECONDS; n++) {      // a second of silence, then 500 Hz by the line alone
        uint64_t now = 1000000 / 2 + (uint64_t)(n + 1) * BLOCK * 1000000 / RATE + by(n);
        for (; next <= now; next += 1000) speaker_port(s, bits ^= 2, next);
        speaker_add(s, out + n * BLOCK * 2, BLOCK, now);
    }
    int last = 0, waves = 0, wrong = 0;
    for (int i = RATE * 2; i < RATE * SECONDS; i++) if (out[i * 2 - 2] <= 0 && out[i * 2] > 0) {
        if (last) { double hz = (double)RATE / (i - last); waves++; if (hz < 488 || hz > 512) wrong++; }
        last = i;
    }
    speaker_free(s);
    if (waves > 2980 && waves < 3020 && !wrong) return 0;
    printf("FAIL speaker, sound asked for %s: %d waves of about 2999, %d wrong\n", name, waves, wrong); return 1;
}
int main(void) { return exact() | late("on time", on_time) | late("unevenly", uneven) | late("in pairs", in_pairs) | late("after a hold-up", held_up) | late("by a slow clock", slow); }
