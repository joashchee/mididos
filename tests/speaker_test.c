// The speaker by itself, given exact times instead of a clock: 1000 Hz by the timer, 500 Hz by the line alone, silence after. Every wave is measured.
#include <stdio.h>
#include <stdint.h>
#include "speaker.h"
enum { RATE = 44100, BLOCK = 512 };
int main(void) {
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
