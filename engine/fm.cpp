#include "fm.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include "steady.h"
#include "ymfm_opl.h"

// Two chips are told the same. One has the timers and answers the program, at once, on the machine's thread. The other is heard: what is written waits
// for its own time in the sound, a little over a block later, so notes are as far apart as the program played them.
struct Timers : ymfm::ymfm_interface {
    ymfm::ymf262 chip{*this};
    uint64_t now = 0, due[2] = {0, 0};
    // the chip's timers count its clocks; a program that looks for the card waits for them in real time
    void ymfm_set_timer(uint32_t n, int32_t clocks) override {
        due[n] = clocks < 0 ? 0 : now + (uint64_t)std::llround(clocks * 1e6 / 14318180.0);
    }
    void run(uint64_t t) {
        if (t < now) t = now;
        for (int n = 0; n < 2; n++)
            for (int most = 64; due[n] && due[n] <= t && most; most--) {
                now = due[n]; due[n] = 0;
                m_engine->engine_timer_expired((uint32_t)n);
            }
        now = t;
    }
};
struct Fm {
    static constexpr uint32_t RING = 65536;
    struct Write { uint64_t at; uint8_t port, v; };
    Timers timers;                          // the machine's thread
    std::unique_ptr<Write[]> ring{new Write[RING]};
    std::atomic<uint32_t> head{0}, tail{0};
    std::mutex lock;                        // what follows, and the tail: the sound thread's, and the machine's when nobody listens and the ring is full
    ymfm::ymfm_interface plain;
    ymfm::ymf262 chip{plain};
    int address = 0; uint32_t keys = 0;     // the keys written since the chip's last sample
    int quiet = 1 << 20;                    // frames of silence since the last write; a chip that is silent is not worked out
    double at = 0; int32_t was[2] = {0, 0}, is[2] = {0, 0};
    Steady clock{};

    // the chip looks at its keys once a sample: a key let go and struck again must be seen to be up. True: this one waits for the next sample
    bool take(const Write &w, bool wait) {
        if (!(w.port & 1)) address = w.v | (w.port & 2) << 7;
        else {
            int r = address & 0xFF; uint32_t key = r >= 0xB0 && r <= 0xB8 ? 1u << (r - 0xB0 + (address >> 8) * 9) : address == 0xBD ? 1u << 18 : 0;
            if (wait && keys & key) return true;
            keys |= key;
        }
        chip.write(w.port, w.v); quiet = 0;
        return false;
    }
};
extern "C" {
Fm *fm_new(void) { Fm *f = new Fm; f->timers.chip.reset(); f->chip.reset(); return f; }
void fm_free(Fm *f) { delete f; }
void fm_write(Fm *f, int port, uint8_t v, uint64_t t) {
    f->timers.run(t); f->timers.chip.write((uint32_t)port, v);
    uint32_t h = f->head.load(std::memory_order_relaxed);
    if (h - f->tail.load(std::memory_order_acquire) == Fm::RING) {               // nobody listens: the older half is taken now, none is lost
        std::lock_guard<std::mutex> hold(f->lock);
        uint32_t k = f->tail.load(std::memory_order_relaxed);
        for (; h - k > Fm::RING / 2; k++) f->take(f->ring[k % Fm::RING], false);
        f->tail.store(k, std::memory_order_release);
    }
    f->ring[h % Fm::RING] = {t, (uint8_t)(port & 3), v};
    f->head.store(h + 1, std::memory_order_release);
}
uint8_t fm_status(Fm *f, uint64_t t) {
    f->timers.run(std::max(t, f->timers.now + 1));       // a read takes a microsecond at least: programs count reads to wait for the timer
    return f->timers.chip.read_status();
}
void fm_add(Fm *f, int16_t *out, int frames, int rate, uint64_t now) {
    std::lock_guard<std::mutex> hold(f->lock);
    uint32_t k = f->tail.load(std::memory_order_relaxed), h = f->head.load(std::memory_order_acquire);
    bool silent = k == h && f->quiet > rate;                // a second of it: every note has died away
    double length, start = steady(&f->clock, rate, frames, now, silent, &length);
    if (silent) return;
    const double step = f->chip.sample_rate(14318180) / (double)rate;
    for (int i = 0; i < frames; i++) {
        double until = start + length * (i + 1) / frames;
        for (f->at += step; f->at >= 1; f->at -= 1) {
            for (; k != h && (double)f->ring[k % Fm::RING].at < until; k++) if (f->take(f->ring[k % Fm::RING], true)) break;
            f->keys = 0;
            ymfm::ymf262::output_data o;
            f->chip.generate(&o);
            for (int c = 0; c < 2; c++) { f->was[c] = f->is[c]; f->is[c] = o.data[c] + o.data[c + 2]; }
        }
        f->quiet = f->was[0] | f->was[1] | f->is[0] | f->is[1] ? 0 : f->quiet + 1;
        for (int c = 0; c < 2; c++) {
            int v = out[i * 2 + c] + (int)(f->was[c] + (f->is[c] - f->was[c]) * f->at);
            out[i * 2 + c] = (int16_t)std::clamp(v, -32768, 32767);
        }
    }
    f->tail.store(k, std::memory_order_release);
}
}
