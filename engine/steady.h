// Where a block of sound begins in the machine's time. The sound thread is called late, early, or for two blocks at once, so the hour of the call is
// no measure: the blocks follow on each other, as far behind the clock as the earliest call needs, and a longer distance is made up slowly.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { double at, least; int looked; bool going; } Steady;           // microseconds; least: the least it was behind lately. All zero to begin
// silent: nothing is heard, so it may move at once. length: how much of the machine's time the block covers
static inline double steady(Steady *s, int rate, int frames, uint64_t now, bool silent, double *length) {
    double plain = frames * 1e6 / rate, behind = (double)now - (s->at + plain);
    *length = plain;
    if (!s->going || behind > 150000 || behind < -150000) { s->at = (double)now - plain - 1000; s->going = true; s->least = 1e9; s->looked = 0; }
    else {
        if (behind < 0) { s->at += behind - 500; behind = 500; s->least = behind; }         // what comes next is not known yet
        if (behind < s->least) s->least = behind;
        if (s->least > 3000 && s->looked >= rate) { if (silent) s->at += s->least - 1000; else *length = plain * 1.004; }
        if ((s->looked += frames) >= rate * 2) { s->looked = rate; s->least = behind; }
    }
    double begins = s->at; s->at += *length;
    return begins;
}
