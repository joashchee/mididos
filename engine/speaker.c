#include "speaker.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define EVENTS 65536u
#define FINE 4                                          // looks at the line in a frame
typedef struct { uint8_t bits, mode; uint32_t count; bool fresh; } State;       // bits: port 61h's 0 the gate, 1 the line; fresh: the count was written anew
struct Speaker {
    int rate; State now; int access; bool second; uint8_t low;                 // the writer's
    struct { uint64_t at; State s; } ring[EVENTS]; _Atomic uint32_t head, tail;
    double clock, least; int looked; bool going;                               // the reader's: where it is in the writer's time, and the least it was behind lately
    State on; double t; float was, out; int quiet;                             // the reader's; t: the timer's ticks since the count began
};
static void tell(Speaker *s, uint64_t now) {
    uint32_t h = atomic_load_explicit(&s->head, memory_order_relaxed);
    if (h - atomic_load_explicit(&s->tail, memory_order_acquire) < EVENTS) { s->ring[h % EVENTS].at = now; s->ring[h % EVENTS].s = s->now; atomic_store_explicit(&s->head, h + 1, memory_order_release); }
    s->now.fresh = false;
}
void speaker_port(Speaker *s, uint8_t v, uint64_t now) { v &= 3; if (v == s->now.bits) return; if (v & 1 && !(s->now.bits & 1)) s->now.fresh = true; s->now.bits = v; tell(s, now); }
void speaker_timer(Speaker *s, int port, uint8_t v, uint64_t now) {
    if (port == 0x43) {
        if (v >> 6 != 2 || !(v >> 4 & 3)) return;
        s->access = v >> 4 & 3; s->second = false; s->now.mode = v >> 1 & 7; if (s->now.mode > 5) s->now.mode &= 3;
        s->now.count = 0; tell(s, now); return;                                // the output waits for its count
    }
    if (s->access == 3 && !s->second) { s->low = v; s->second = true; return; }
    uint32_t c = s->access == 3 ? (uint32_t)(s->low | v << 8) : s->access == 2 ? (uint32_t)v << 8 : v; s->second = false;
    s->now.count = c ? c : 65536; s->now.fresh = s->now.mode != 3 && s->now.mode != 2; tell(s, now);      // a tone goes on through a new count
}
static float line(const Speaker *s) {                   // what the cone is given: 0 or 1
    const State *o = &s->on;
    if (!(o->bits & 2)) return 0;
    if (!(o->bits & 1)) return o->mode == 0 ? (o->count && s->t >= o->count ? 1 : 0) : 1;                   // the gate shut: the line alone moves it
    if (!o->count) return o->mode == 0 ? 0 : 1;
    if (o->mode == 3) { double p = s->t / o->count; return p - (double)(long long)p < 0.5; }
    if (o->mode == 2) return 1;
    return s->t >= o->count;                            // once: high when the count has run out
}
// The time a block begins at. The sound thread is called late, early, or for two blocks at once, so the hour of the call is no measure: the
// blocks follow on each other, as far behind the clock as the earliest call needs, and a longer distance is made up slowly.
static double begins(Speaker *s, int frames, uint64_t now, bool silent, double *speed) {
    double length = frames * 1e6 / s->rate, behind = (double)now - (s->clock + length);
    *speed = 1;
    if (!s->going || behind > 150000 || behind < -150000) { s->clock = (double)now - length - 1000; s->going = true; s->least = 1e9; s->looked = 0; return s->clock; }
    if (behind < 0) { s->clock += behind - 500; behind = 500; s->least = behind; }      // what comes next is not known yet
    if (behind < s->least) s->least = behind;
    if (s->least > 3000 && s->looked >= s->rate) { if (silent) s->clock += s->least - 1000; else *speed = 1.004; }
    if ((s->looked += frames) >= s->rate * 2) { s->looked = s->rate; s->least = behind; }
    return s->clock;
}
void speaker_add(Speaker *s, int16_t *out, int frames, uint64_t now) {
    uint32_t t = atomic_load_explicit(&s->tail, memory_order_relaxed), h = atomic_load_explicit(&s->head, memory_order_acquire);
    bool silent = t == h && s->quiet > s->rate / 2;
    double speed, at = begins(s, frames, now, silent, &speed), step = speed * 1e6 / s->rate / FINE;
    s->clock = at + frames * step * FINE;
    if (silent) return;
    double ticks = 1193181.67 / s->rate / FINE;
    for (int i = 0; i < frames; i++) {
        float sum = 0;
        for (int k = 0; k < FINE; k++, at += step) {
            for (; t != h && (double)s->ring[t % EVENTS].at <= at; t++) { bool fresh = s->ring[t % EVENTS].s.fresh; s->on = s->ring[t % EVENTS].s; if (fresh) s->t = 0; }
            if (s->on.mode == 3 && s->on.count && s->on.count < 60) sum += s->on.bits == 3 ? 0.5f : line(s);        // above hearing: its middle
            else sum += line(s);
            if (s->on.bits & 1) s->t += ticks;
        }
        float x = sum / FINE; s->out = 0.996f * (s->out + x - s->was); s->was = x;                                // a speaker gives no steady push
        int v = (int)(s->out * 9000);
        s->quiet = v > 8 || v < -8 ? 0 : s->quiet + 1;
        for (int c = 0; c < 2; c++) { int y = out[i * 2 + c] + v; out[i * 2 + c] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); }
    }
    atomic_store_explicit(&s->tail, t, memory_order_release);
}
Speaker *speaker_new(int rate) { Speaker *s = calloc(1, sizeof *s); s->rate = rate; s->quiet = rate; s->access = 3; s->now.mode = s->on.mode = 3; return s; }
void speaker_free(Speaker *s) { free(s); }
