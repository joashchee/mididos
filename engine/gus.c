// Written from the registers the UltraSound SDK documents.
#include "gus.h"
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "i8257.h"

#define RAM 0x100000u
#define RING 16384u
typedef struct {
    int ctrl, ramp, rate, from, to, pan, fc;        // as written
    uint32_t start, end, pos;                       // 20 bits and 9 of fraction
    int32_t vol;                                    // 12 bits and 9 of fraction
} Voice;
struct Gus {
    pthread_mutex_t lock;
    uint8_t *ram; Voice v[32];
    int voice, reg, active, reset, mix, latch, dma_ctrl, dma_addr, sampling;
    uint32_t dram; int dram_lo;
    int timer_ctrl, timer_count[2], timer_mask; bool timer_on[2]; uint64_t timer_due[2]; int timer_hit; // hit: bits 0 and 1
    bool tc;                                        // a DMA transfer ended
    uint64_t seen, tc_due;                          // the last moment told; when the transfer that is on ends, 0 for none
    int32_t left[RING], right[RING]; uint32_t made, taken; double phase; int32_t was[2], is[2];
    uint64_t began; uint64_t clock;                 // frames due since `began`
    float gain[4096], side[16];
    void *dma[2]; int channel; void (*irq)(void *, int); void *user; int level;
};
static uint32_t place(const Voice *v, uint32_t a) { return v->ctrl & 4 ? (a & 0xC0000) | (a & 0x1FFFF) << 1 : a; }
static int sample(const Gus *g, const Voice *v, uint32_t a) {
    a = place(v, a & 0xFFFFF);
    return v->ctrl & 4 ? (int16_t)(g->ram[a & ~1u] | g->ram[a | 1] << 8) : (int8_t)g->ram[a] * 256;
}
static void step(Gus *g) {                          // one of the card's own frames
    float l = 0, r = 0;
    for (int i = 0; i < g->active; i++) {
        Voice *v = &g->v[i];
        if (!(v->ctrl & 3)) {
            uint32_t a = v->pos >> 9; int f = (int)(v->pos & 511), s = sample(g, v, a);
            s += (sample(g, v, a + 1) - s) * f / 512;
            float x = (float)s * g->gain[v->vol >> 9 & 4095];
            l += x * g->side[15 - v->pan]; r += x * g->side[v->pan];
            int32_t inc = v->fc >> 1; bool back = v->ctrl & 0x40, over; int64_t p = (int64_t)v->pos + (back ? -inc : inc), past;
            over = back ? p <= (int64_t)v->start : p >= (int64_t)v->end;
            if (over) {
                past = back ? (int64_t)v->start - p : p - (int64_t)v->end;
                if (v->ctrl & 0x20) v->ctrl |= 0x80;
                if (v->ctrl & 8) {
                    if (v->ctrl & 0x10) { v->ctrl ^= 0x40; p = back ? (int64_t)v->start + past : (int64_t)v->end - past; }
                    else p = back ? (int64_t)v->end - past : (int64_t)v->start + past;
                    if (p < (int64_t)v->start || p > (int64_t)v->end) p = v->start;
                } else if (!(v->ramp & 4)) { v->ctrl |= 1; p = back ? v->start : v->end; }      // but rolling over: it plays on
            }
            v->pos = (uint32_t)p & 0x1FFFFFFF;
        }
        if (!(v->ramp & 3)) {
            static const int scale[4] = {512, 64, 8, 1};
            bool down = v->ramp & 0x40; int32_t lo = v->from << 13, hi = v->to << 13;       // 8 bits each, of the 12
            v->vol += (down ? -1 : 1) * (v->rate & 63) * scale[v->rate >> 6 & 3];
            if (down ? v->vol <= lo : v->vol >= hi) {
                if (v->ramp & 0x20) v->ramp |= 0x80;
                if (v->ramp & 8) { if (v->ramp & 0x10) { v->ramp ^= 0x40; v->vol = down ? lo : hi; } else v->vol = down ? hi : lo; }
                else { v->ramp |= 1; v->vol = down ? lo : hi; }
            }
        }
    }
    bool on = (g->reset & 3) == 3 && !(g->mix & 2);
    g->was[0] = g->is[0]; g->was[1] = g->is[1];
    g->is[0] = on ? (int32_t)l : 0; g->is[1] = on ? (int32_t)r : 0;
}
static bool still(const Gus *g) {                    // no voice moves and none is heard
    for (int i = 0; i < g->active; i++) if (!(g->v[i].ctrl & 3) || !(g->v[i].ramp & 3)) return false;
    return !(g->was[0] | g->was[1] | g->is[0] | g->is[1]);
}
static void make(Gus *g, uint32_t frames) {
    if (still(g)) { while (frames--) { uint32_t k = g->made++ % RING; g->left[k] = g->right[k] = 0; } return; }
    const double rate = 14.0 / (g->active < 14 ? 14 : g->active);      // 44100 Hz up to 14 voices, slower with more
    while (frames--) {
        for (g->phase += rate; g->phase >= 1; g->phase -= 1) step(g);
        uint32_t k = g->made++ % RING;
        g->left[k] = g->was[0] + (int32_t)((g->is[0] - g->was[0]) * g->phase); g->right[k] = g->was[1] + (int32_t)((g->is[1] - g->was[1]) * g->phase);
    }
}
static void catch_up(Gus *g, uint64_t now) {        // the voices move with the clock, so a program that watches them sees them move
    g->seen = now;
    if (g->tc_due && now >= g->tc_due) { g->tc_due = 0; g->tc = true; g->dma_ctrl &= ~1; }
    if (!g->began) g->began = now;
    uint64_t due = (now - g->began) * 441 / 10000;
    if (due > g->clock) {
        uint64_t n = due - g->clock; if (n > RING / 2) n = RING / 2;
        make(g, (uint32_t)n); g->clock = due;
        if (g->made - g->taken > RING / 2) g->taken = g->made - RING / 4;            // nobody listens
    }
    for (int t = 0; t < 2; t++) while (g->timer_on[t] && now >= g->timer_due[t]) {
        g->timer_hit |= 1 << t; g->timer_due[t] += (uint64_t)(256 - g->timer_count[t]) * (t ? 320 : 80);
        if (g->timer_due[t] + 100000 < now) g->timer_due[t] = now + 80;
    }
}
static int status(const Gus *g) {                   // port 2X6
    int s = 0;
    if (g->timer_ctrl & 4 && g->timer_hit & 1) s |= 4;
    if (g->timer_ctrl & 8 && g->timer_hit & 2) s |= 8;
    for (int i = 0; i < g->active; i++) { if (g->v[i].ctrl & 0x80) s |= 0x20; if (g->v[i].ramp & 0x80) s |= 0x40; }
    if (g->tc && g->dma_ctrl & 0x20) s |= 0x80;
    return s;
}
static void tell(Gus *g) {
    int now = status(g) && g->reset & 4 && g->mix & 8;
    if (now != g->level) { g->level = now; g->irq(g->user, now); }
}
static int moved(void *o, int channel, int pos, int size) {         // the DMA controller offers bytes: all are taken at once
    Gus *g = o; void *d = g->dma[channel > 3]; uint8_t b[512]; int at = pos;
    if (!(g->dma_ctrl & 1) || g->tc_due) return pos;
    while (at < size) {
        int n = size - at < (int)sizeof b ? size - at : (int)sizeof b;
        if (g->dma_ctrl & 2) {                                      // from the card into memory: a player that draws what it plays (Inertia Player)
            for (int i = 0; i < n; i++) b[i] = (uint8_t)(g->ram[((uint32_t)(g->dma_addr << 4) + (uint32_t)(at - pos + i)) % RAM] ^ (g->dma_ctrl & 0x80 && (!(g->dma_ctrl & 0x40) || (at - pos + i) & 1) ? 0x80 : 0));
            n = i8257_dma_write_memory(d, channel & 3, b, at, n); if (n <= 0) break;
            at += n; continue;
        }
        n = i8257_dma_read_memory(d, channel & 3, b, at, n);
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
            uint32_t a = (uint32_t)(g->dma_addr << 4) + (uint32_t)(at - pos + i);
            bool top = g->dma_ctrl & 0x40 ? (at - pos + i) & 1 : true;
            g->ram[a % RAM] = (uint8_t)(b[i] ^ (g->dma_ctrl & 0x80 && top ? 0x80 : 0));
        }
        at += n;
    }
    // the bytes are there at once, but the end is told when the card would be done: 650,000 transfers a second, or a half, a third or a quarter of that. A program that
    // begins the next one at each end (Inertia Player) had no time for anything else
    int transfers = (at - pos) >> (channel > 3); g->tc_due = g->seen + 1 + (uint64_t)transfers * (unsigned)((g->dma_ctrl >> 3 & 3) + 1) * 100 / 65;
    i8257_dma_release_DREQ(d, channel & 3);
    return at;
}
static int reg_read(Gus *g) {
    Voice *v = &g->v[g->voice]; int x;
    switch (g->reg) {
    case 0x41: x = (g->dma_ctrl & ~0x40) | (g->tc ? 0x40 : 0); g->tc = false; return x << 8;
    case 0x45: return g->timer_ctrl << 8;
    case 0x49: return g->sampling << 8;
    case 0x4C: return g->reset << 8;
    case 0x80: return v->ctrl << 8;
    case 0x81: return v->fc;
    case 0x82: return (int)(v->start >> 16 & 0x1FFF); case 0x83: return (int)(v->start & 0xFFFF);
    case 0x84: return (int)(v->end >> 16 & 0x1FFF); case 0x85: return (int)(v->end & 0xFFFF);
    case 0x86: return v->rate << 8; case 0x87: return v->from << 8; case 0x88: return v->to << 8;
    case 0x89: return (v->vol >> 9 & 4095) << 4;
    case 0x8A: return (int)(v->pos >> 16 & 0x1FFF); case 0x8B: return (int)(v->pos & 0xFFFF);
    case 0x8C: return v->pan << 8; case 0x8D: return v->ramp << 8;
    case 0x8E: return (g->active - 1) << 8 | 0xC000;
    case 0x8F:                                      // the first voice that asks, and it is answered
        for (int i = 0; i < g->active; i++) if ((g->v[i].ctrl | g->v[i].ramp) & 0x80) {
            x = i | 0x20 | (g->v[i].ctrl & 0x80 ? 0 : 0x80) | (g->v[i].ramp & 0x80 ? 0 : 0x40);
            g->v[i].ctrl &= 0x7F; g->v[i].ramp &= 0x7F; return x << 8;
        }
        return 0xE000;
    }
    return 0;
}
static void reg_write(Gus *g, int x, uint64_t now) {                // 16 bits; the 8-bit registers use the high byte
    Voice *v = &g->v[g->voice]; int h = x >> 8 & 255;
    switch (g->reg) {
    case 0x00: v->ctrl = h & 0x7F; if (h & 2) v->ctrl |= 1; break;
    case 0x01: v->fc = x; break;
    case 0x02: v->start = (v->start & 0xFFFF) | (uint32_t)(x & 0x1FFF) << 16; break;
    case 0x03: v->start = (v->start & ~0xFFFFu) | (uint32_t)(x & 0xFFE0); break;
    case 0x04: v->end = (v->end & 0xFFFF) | (uint32_t)(x & 0x1FFF) << 16; break;
    case 0x05: v->end = (v->end & ~0xFFFFu) | (uint32_t)(x & 0xFFE0); break;
    case 0x06: v->rate = h; break;
    case 0x07: v->from = h; break;
    case 0x08: v->to = h; break;
    case 0x09: v->vol = (x >> 4 & 4095) << 9; break;
    case 0x0A: v->pos = (v->pos & 0xFFFF) | (uint32_t)(x & 0x1FFF) << 16; break;
    case 0x0B: v->pos = (v->pos & ~0xFFFFu) | (uint32_t)(x & 0xFFFF); break;
    case 0x0C: v->pan = h & 15; break;
    case 0x0D: v->ramp = h & 0x7F; if (h & 2) v->ramp |= 1; break;
    case 0x0E: g->active = (h & 31) + 1; if (g->active < 14) g->active = 14; break;
    case 0x41: g->dma_ctrl = h; g->tc_due = 0;
        if (h & 1) { void *d = g->dma[g->channel > 3]; i8257_dma_hold_DREQ(d, g->channel & 3); } break;
    case 0x42: g->dma_addr = x; break;
    case 0x43: g->dram = (g->dram & 0xF0000) | (uint32_t)x; break;
    case 0x44: g->dram = (g->dram & 0x0FFFF) | (uint32_t)(h & 15) << 16; break;
    case 0x45: g->timer_ctrl = h; if (!(h & 4)) g->timer_hit &= ~1; if (!(h & 8)) g->timer_hit &= ~2; break;
    case 0x46: g->timer_count[0] = h; break;
    case 0x47: g->timer_count[1] = h; break;
    case 0x49: g->sampling = h; break;
    case 0x4C:
        if (!(h & 1)) { for (int i = 0; i < 32; i++) { g->v[i] = (Voice){ .ctrl = 1, .ramp = 1, .pan = 7 }; } g->tc = false; g->tc_due = 0; g->timer_hit = 0; g->timer_ctrl = 0; g->dma_ctrl = 0; }
        g->reset = h & 7; break;
    }
    (void)now;
}
static int port_read(Gus *g, int p, bool wide) {
    switch (p) {
    case 0x246: return status(g);
    case 0x248: return (g->timer_hit & 1 ? 0xC0 : 0) | (g->timer_hit & 2 ? 0xA0 : 0) | (g->timer_ctrl & 4 && g->timer_hit & 1 ? 4 : 0) | (g->timer_ctrl & 8 && g->timer_hit & 2 ? 2 : 0);
    case 0x342: return g->voice;
    case 0x343: return g->reg;
    case 0x344: { int x = reg_read(g); return wide ? x : x & 255; }
    case 0x345: return reg_read(g) >> 8 & 255;
    case 0x347: return g->ram[g->dram % RAM];
    }
    return 0xFF;
}
int gus_read(Gus *g, int p, uint64_t now) { pthread_mutex_lock(&g->lock); catch_up(g, now); int x = port_read(g, p, false); tell(g); pthread_mutex_unlock(&g->lock); return x & 255; }
int gus_read16(Gus *g, int p, uint64_t now) {
    if (p != 0x344) return gus_read(g, p, now) | gus_read(g, p + 1, now) << 8;
    pthread_mutex_lock(&g->lock); catch_up(g, now); int x = port_read(g, p, true); tell(g); pthread_mutex_unlock(&g->lock); return x & 0xFFFF;
}
void gus_write(Gus *g, int p, int x, uint64_t now) {
    pthread_mutex_lock(&g->lock); catch_up(g, now);
    switch (p) {
    case 0x240: g->mix = x; break;
    case 0x249:
        if (x & 0x80) { g->timer_hit = 0; break; }
        for (int t = 0; t < 2; t++) {
            bool on = x >> t & 1 && !(x & (t ? 0x20 : 0x40));
            if (on && !g->timer_on[t]) g->timer_due[t] = now + (uint64_t)(256 - g->timer_count[t]) * (t ? 320 : 80);
            g->timer_on[t] = on;
        }
        break;
    case 0x24B: g->latch = x; break;
    case 0x342: g->voice = x & 31; break;
    case 0x343: g->reg = x; break;
    case 0x344: g->dram_lo = x; break;
    case 0x345: reg_write(g, x << 8 | g->dram_lo, now); break;
    case 0x347: g->ram[g->dram % RAM] = (uint8_t)x; break;
    }
    tell(g); pthread_mutex_unlock(&g->lock);
}
void gus_write16(Gus *g, int p, int x, uint64_t now) {
    if (p == 0x344) { pthread_mutex_lock(&g->lock); catch_up(g, now); g->dram_lo = x & 255; reg_write(g, x & 0xFFFF, now); tell(g); pthread_mutex_unlock(&g->lock); }
    else { gus_write(g, p, x & 255, now); gus_write(g, p + 1, x >> 8 & 255, now); }
}
void gus_add(Gus *g, int16_t *out, int frames, uint64_t now) {
    pthread_mutex_lock(&g->lock);
    catch_up(g, now);
    uint32_t have = g->made - g->taken;
    if (have < (uint32_t)frames) { make(g, (uint32_t)frames - have); g->clock += (uint32_t)frames - have; }     // a little ahead: the clock waits for it
    else if (have > (uint32_t)frames * 4) g->taken = g->made - (uint32_t)frames * 2;
    for (int i = 0; i < frames; i++, g->taken++) {
        int l = out[i * 2] + g->left[g->taken % RING], r = out[i * 2 + 1] + g->right[g->taken % RING];
        out[i * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l); out[i * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
    pthread_mutex_unlock(&g->lock);
}
void gus_poll(Gus *g, uint64_t now) { pthread_mutex_lock(&g->lock); catch_up(g, now); tell(g); pthread_mutex_unlock(&g->lock); }
Gus *gus_new(void *dma, void *hdma, int channel, void (*irq)(void *, int), void *user) {
    Gus *g = calloc(1, sizeof *g);
    pthread_mutex_init(&g->lock, NULL);
    g->ram = calloc(1, RAM); g->active = 14; g->mix = 0x0B; g->channel = channel; g->dma[0] = dma; g->dma[1] = hdma; g->irq = irq; g->user = user;
    for (int i = 0; i < 32; i++) g->v[i] = (Voice){ .ctrl = 1, .ramp = 1, .pan = 7 };
    for (int i = 0; i < 4096; i++) g->gain[i] = i < 256 ? 0 : (float)ldexp(256 + (i & 255), (i >> 8) - 25);        // half: many voices sum here, and the mix must not reach full scale
    for (int i = 0; i < 16; i++) g->side[i] = sqrtf((float)i / 15);
    i8257_dma_register_channel(channel > 3 ? hdma : dma, channel & 3, moved, g);
    return g;
}
void gus_free(Gus *g) { if (g) { pthread_mutex_destroy(&g->lock); free(g->ram); free(g); } }
