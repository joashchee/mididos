// Written from Creative's Sound Blaster Series Hardware Programming Guide: 20h one sample, 24h, 2Ch, 98h, 99h 8 bits by DMA, B8h and C8h 16 and 8 bits of the
// SB16, 40h to 42h the rate, 48h the block, D0h to DAh stop, go on, end after this block.
#include "record.h"
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "i8257.h"
#define RING 65536u
#define ZEROS 16                                    // of the filter, to each side
#define FINE 256                                    // steps between two of them
struct Record {
    RecordWires w; I8257State *dma[2]; IsaDmaTransferHandler other[2]; void *card;
    int16_t ring[RING]; _Atomic uint32_t head; _Atomic uint64_t came; _Atomic int source, piece;      // the giver's: when the last came, its rate, how many
    float filter[ZEROS * FINE + 2];
    // the command being read
    uint8_t command, argument[3]; int have, need; bool ours;
    int rate, constant, block; bool two;            // constant: 40h's, -1: none; two: A8h, stereo on the older card
    // what runs
    bool on, paused, again, stereo, sign; int wide, size, left;       // wide: 1 for 16 bits; size and left: bytes to the interrupt
    double speed; bool live; uint32_t base; double at; uint64_t clock; int from;       // at: frames after base in the ring; clock: silence is made up to here
    int waiting, answer; bool asked; uint64_t used;
};
static int transfer(void *o, int channel, int pos, int size);
Record *record_new(RecordWires w) {
    Record *r = calloc(1, sizeof *r); r->w = w; r->dma[0] = w.dma; r->dma[1] = w.hdma;
    for (int i = 0; i < 2; i++) { r->other[i] = r->dma[i]->regs[1].transfer_handler; r->card = r->dma[i]->regs[1].opaque; i8257_dma_register_channel(r->dma[i], 1, transfer, r); }
    for (int i = 0; i <= ZEROS * FINE; i++) {        // a sinc under Blackman's window
        double x = (double)i / FINE, p = M_PI * x, u = x / ZEROS;
        r->filter[i] = (float)((i ? sin(p) / p : 1) * (0.42 + 0.5 * cos(M_PI * u) + 0.08 * cos(2 * M_PI * u)));
    }
    r->rate = 11025; r->constant = r->answer = -1;
    return r;
}
void record_free(Record *r) { if (r && r->asked && r->w.wanted) r->w.wanted(r->w.user, false); free(r); }
void record_give(Record *r, const int16_t *s, int n, int rate) {
    uint32_t h = atomic_load_explicit(&r->head, memory_order_relaxed); struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    if (n <= 0 || rate < 4000) return;
    for (int i = 0; i < n; i++) r->ring[(h + (uint32_t)i) % RING] = s[i];
    atomic_store(&r->source, rate); atomic_store(&r->piece, n);
    atomic_store(&r->came, (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000);
    atomic_store_explicit(&r->head, h + (uint32_t)n, memory_order_release);
}
static void ask(Record *r, uint64_t now) { r->used = now; if (!r->asked) { r->asked = true; if (r->w.wanted) r->w.wanted(r->w.user, true); } }
static bool given(Record *r, uint64_t now) { uint64_t c = atomic_load(&r->came); return c && now < c + 200000; }
static int16_t sample(const Record *r) {             // at r->at, for one of the program's
    double ratio = r->speed / r->from; long i = (long)r->at;
    if (r->speed == r->from) return r->ring[(r->base + (uint32_t)i) % RING];              // as it came, bit for bit
    double cut = ratio < 1 ? ratio * 0.94 : 0.94, reach = ZEROS / cut, sum = 0;
    for (long k = (long)ceil(r->at - reach), e = (long)floor(r->at + reach); k <= e; k++) {
        double x = fabs(k - r->at) * cut * FINE; int j = (int)x; if (j >= ZEROS * FINE) continue;
        sum += r->ring[(r->base + (uint32_t)k) % RING] * (r->filter[j] + (r->filter[j + 1] - r->filter[j]) * (x - j));
    }
    long v = lrint(sum * cut);
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}
// How many of the program's frames can be had now. Without sound from the host there is silence, by the clock: a program that records goes on.
static int ready(Record *r, uint64_t now) {
    uint32_t h = atomic_load_explicit(&r->head, memory_order_acquire); int source = atomic_load(&r->source);
    if (given(r, now)) {
        if (!r->live || source != r->from || h - r->base - (uint32_t)r->at > RING / 2) { r->live = true; r->from = source; r->base = h; r->at = 0; }      // from now on
        r->clock = now;
        double cut = r->speed < r->from ? r->speed / r->from * 0.94 : 0.94, last = (double)(int32_t)(h - r->base) - 1 - (r->speed == r->from ? 0 : ZEROS / cut + 1);
        if (r->at > 1 << 20) { uint32_t whole = (uint32_t)r->at; r->base += whole; r->at -= whole; last -= whole; }
        return last < r->at ? 0 : (int)((last - r->at) * r->speed / r->from) + 1;
    }
    r->live = false;
    if (now < r->clock || now - r->clock > 1000000) r->clock = now;
    return (int)((double)(now - r->clock) * r->speed / 1e6);
}
static void hold(Record *r, bool on) { if (on) i8257_dma_hold_DREQ(r->dma[r->wide], 1); else i8257_dma_release_DREQ(r->dma[r->wide], 1); }
static void stop(Record *r) { if (r->on) hold(r, false); r->on = false; }
static uint64_t micros(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000; }
static int transfer(void *o, int channel, int pos, int size) {
    Record *r = o; int wide = channel > 3;
    if (!r->on || r->wide != wide) return r->other[wide](r->card, channel, pos, size);
    if (r->paused || size <= 0) return pos;
    I8257State *d = r->dma[wide]; bool round = d->regs[1].mode & 0x10;           // the controller starts over at its end, or is done there
    if (pos >= size) { if (!round) return pos; pos = 0; }
    int each = 1 << (r->wide + r->stereo), n = ready(r, micros());
    if (r->left < each) r->left = each;
    if (n > r->left / each) n = r->left / each;                               // one interrupt at a time
    if (!round && n > (size - pos) / each) n = (size - pos) / each;
    for (int i = 0; i < n; i++) {
        int v = 0; uint8_t b[4];
        if (r->live) { v = sample(r); r->at += r->from / r->speed; }
        if (r->wide) { unsigned u = (unsigned)(r->sign ? v : v + 32768) & 0xFFFF; b[0] = b[2] = (uint8_t)u; b[1] = b[3] = (uint8_t)(u >> 8); if (!r->stereo) b[2] = 0; }
        else { int e = v + 128 > 32767 ? 127 : (v + 128) >> 8; b[0] = b[1] = (uint8_t)(r->sign ? e : e + 128); }
        for (int k = 0; k < each; k++) { i8257_dma_write_memory(d, 1, b + k, pos, 1); if (++pos == size) { d->status |= 2; if (round) pos = 0; } }
    }
    if (!r->live) r->clock += (uint64_t)(n * 1e6 / r->speed);
    r->left -= n * each;
    if (r->left <= 0) {
        r->left = r->size;
        if (!r->again) stop(r);
        r->waiting |= r->wide ? 2 : 1; r->w.irq(r->w.user);
    }
    return pos;
}
static void begin(Record *r, int wide, bool again, bool stereo, bool sign, int bytes, double rate, uint64_t now) {
    stop(r);
    r->speed = rate < 4000 ? 4000 : rate > 48000 ? 48000 : rate;
    r->on = true; r->paused = r->live = false; r->wide = wide; r->again = again; r->stereo = stereo; r->sign = sign; r->size = r->left = bytes; r->clock = now;
    ask(r, now); hold(r, true);
}
static void old(Record *r, bool again, int bytes, uint64_t now) {
    double rate = r->constant >= 0 ? 1e6 / (256 - r->constant) : r->rate;
    begin(r, 0, again, r->two, false, bytes, r->two && r->constant >= 0 ? rate / 2 : rate, now);
}
static bool is_ours(const Record *r, uint8_t c) {
    switch (c) {
    case 0x20: case 0x24: case 0x2C: case 0x98: case 0x99: case 0xA0: case 0xA8: return true;
    case 0xD0: case 0xD4: case 0xDA: return r->on && !r->wide;
    case 0xD5: case 0xD6: case 0xD9: return r->on && r->wide;
    }
    return c >= 0xB0 && c <= 0xCF && c & 8;
}
static void whole(Record *r, uint64_t now) {         // a command with all its bytes; the card gets those that are not ours too
    uint8_t c = r->command, *a = r->argument; int n = a[0] | a[1] << 8;
    switch (c) {
    case 0x20: {
        ask(r, now); r->answer = 128;
        if (given(r, now)) {                         // they come in pieces: the one whose turn it is, a piece late
            uint32_t h = atomic_load_explicit(&r->head, memory_order_acquire); long back = atomic_load(&r->piece) - (long)((double)(now - atomic_load(&r->came)) * atomic_load(&r->source) / 1e6);
            int v = r->ring[(h - (uint32_t)(back < 1 ? 1 : back)) % RING]; r->answer = (v >> 8) + 128;
        }
        break; }
    case 0x24: old(r, false, n + 1, now); break;
    case 0x2C: case 0x98: old(r, true, r->block, now); break;
    case 0x99: old(r, false, r->block, now); break;
    case 0xA0: r->two = false; break; case 0xA8: r->two = true; break;
    case 0x40: r->constant = a[0]; break;
    case 0x41: case 0x42: r->rate = a[0] << 8 | a[1]; r->constant = -1; break;
    case 0x48: r->block = n + 1; break;
    case 0xD0: case 0xD5: if (is_ours(r, c)) { r->paused = true; hold(r, false); } break;
    case 0xD4: case 0xD6: if (is_ours(r, c) && r->paused) { r->paused = r->live = false; r->clock = now; hold(r, true); } break;
    case 0xDA: case 0xD9: if (is_ours(r, c)) r->again = false; break;
    case 0x14: case 0x16: case 0x17: case 0x1C: case 0x74: case 0x75: case 0x76: case 0x77: case 0x90: case 0x91: if (!r->wide) stop(r); break;      // the channel plays now
    default:
        if (c < 0xB0 || c > 0xCF) break;
        if (!(c & 8)) { if (r->wide == (c < 0xC0)) stop(r); break; }
        begin(r, c < 0xC0, c & 4, a[0] & 0x20, a[0] & 0x10, ((a[1] | a[2] << 8) + 1) << (c < 0xC0), r->constant >= 0 ? 1e6 / (256 - r->constant) : r->rate, now);
    }
}
bool record_byte(Record *r, uint8_t v, int arguments, uint64_t now) {
    if (!r->need) { r->command = v; r->need = arguments; r->have = 0; r->ours = is_ours(r, v); memset(r->argument, 0, sizeof r->argument); if (r->need) return r->ours; }
    else { if (r->have < 3) r->argument[r->have++] = v; if (--r->need) return r->ours; }
    bool ours = r->ours; whole(r, now);
    return ours;
}
void record_reset(Record *r) { stop(r); r->paused = false; r->waiting = r->need = 0; r->answer = r->constant = -1; r->rate = 11025; r->block = 0; r->two = false; }
int record_answer(Record *r, bool take) { int a = r->answer; if (take) r->answer = -1; return a; }
int record_waiting(const Record *r) { return r->waiting; }
void record_acknowledge(Record *r, int which) { r->waiting &= ~which; }
void record_poll(Record *r, uint64_t now) {
    if (r->on && !r->paused) { r->used = now; hold(r, true); }         // the card lets go of its channel when the other one stops
    if (r->asked && !r->on && now > r->used + 5000000) { r->asked = false; if (r->w.wanted) r->w.wanted(r->w.user, false); }
}
