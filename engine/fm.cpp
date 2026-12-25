#include "fm.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include "ymfm_opl.h"

struct Fm : ymfm::ymfm_interface {
    std::mutex lock;
    ymfm::ymf262 chip{*this};
    uint64_t now = 0, due[2] = {0, 0};
    int quiet = 1 << 20;                    // frames of silence since the last write; a chip that is silent is not worked out
    double at = 0; int32_t was[2] = {0, 0}, is[2] = {0, 0};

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
extern "C" {
Fm *fm_new(void) { Fm *f = new Fm; f->chip.reset(); return f; }
void fm_free(Fm *f) { delete f; }
void fm_write(Fm *f, int port, uint8_t v, uint64_t t) {
    std::lock_guard<std::mutex> hold(f->lock);
    f->run(t); f->chip.write((uint32_t)port, v);
    f->quiet = 0;
}
uint8_t fm_status(Fm *f, uint64_t t) {
    std::lock_guard<std::mutex> hold(f->lock);
    f->run(std::max(t, f->now + 1));             // a read takes a microsecond at least: programs count reads to wait for the timer
    return f->chip.read_status();
}
void fm_add(Fm *f, int16_t *out, int frames, int rate) {
    std::lock_guard<std::mutex> hold(f->lock);
    if (f->quiet > rate) return;            // a second of it: every note has died away
    const double step = f->chip.sample_rate(14318180) / (double)rate;
    for (int i = 0; i < frames; i++) {
        for (f->at += step; f->at >= 1; f->at -= 1) {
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
}
}
