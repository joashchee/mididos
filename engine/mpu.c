#include "mpu.h"
#include <stdlib.h>
#include <string.h>
#include "message.h"

enum { ACK = 0xFE, OVERFLOW_ = 0xF8, MEASURE = 0xF9, END = 0xFC, CLOCK = 0xFD, SYSEX = 0xFF };
typedef struct { bool on, asked, over; int left; uint8_t event[4]; int have; uint8_t running; } Track;
struct Mpu {
    MpuWires w;
    uint8_t queue[8192]; unsigned head, tail; bool up;
    bool uart;
    int command, timebase, tempo, ratio;                        // command: waits for its one byte; -1: none
    int sending, want; uint8_t running[8];                      // D0h..D7h: a message for now, 0..7; DFh: 8; -1: none
    Track track[8]; uint8_t active; int answering;              // the track whose event is being written; -1: none
    int part; uint8_t event[4]; int have, need;                 // part 0: the time, 1: the event
    bool playing, recording, to_host, clocks, stopped_in, thru;
    uint64_t due; double fraction; int beats;                   // the next tick
    int since; Messages in;                                     // ticks since the last thing recorded
};
static int length(uint8_t s) { return s >= 0xF0 ? (s == 0xF2 ? 3 : s == 0xF1 || s == 0xF3 ? 2 : 1) : (s & 0xE0) == 0xC0 ? 2 : 3; }
// The line goes up for a byte that waits and down when one is read; for the next it goes up at the next poll, not at once: a handler that reads
// all there is in one go would otherwise be called again for nothing.
static void line(Mpu *m, bool up) { if (up != m->up) { m->up = up; m->w.irq(m->w.user, up); } }
static void tell(Mpu *m) { line(m, m->head != m->tail); }
static void give(Mpu *m, uint8_t b) { if (m->head - m->tail < sizeof m->queue) m->queue[m->head++ % sizeof m->queue] = b; tell(m); }
static void send(Mpu *m, const uint8_t *b, int n) { for (int i = 0; i < n; i++) m->w.out(m->w.user, b[i]); }
static double tick_us(const Mpu *m) { return 60e6 / ((double)m->tempo * m->timebase); }

static void reset(Mpu *m) {
    m->uart = m->playing = m->recording = m->to_host = m->clocks = m->stopped_in = false; m->thru = true;
    m->command = m->sending = m->answering = -1; m->timebase = 120; m->tempo = 100; m->ratio = 60; m->active = 0; m->since = 0; m->beats = 0;
    memset(m->track, 0, sizeof m->track); memset(m->running, 0, sizeof m->running); m->in.have = 0; m->in.exclusive = false;
    m->head = m->tail;
}
static void ask(Mpu *m) {                                       // the next track that wants an event; one at a time
    if (!m->playing || m->answering >= 0) return;
    for (int t = 0; t < 8; t++) if (m->track[t].on && !m->track[t].asked) {
        m->track[t].asked = true; m->answering = t; m->part = 0; give(m, (uint8_t)(0xF0 | t)); return;
    }
}
static void play(Mpu *m) {
    for (int t = 0; t < 8; t++) { m->track[t] = (Track){ .on = m->active >> t & 1 }; }
    m->playing = true; m->answering = -1; ask(m);
}
static void start_stop(Mpu *m, uint8_t c, uint64_t now) {       // 00h..2Fh: MIDI's start and stop, playing, recording
    static const uint8_t real[4] = {0, 0xFC, 0xFA, 0xFB};
    if (c & 3) m->w.out(m->w.user, real[c & 3]);
    bool ran = m->playing || m->recording;
    if ((c >> 2 & 3) == 1) { m->playing = false; m->answering = -1; for (int i = 0; i < 16; i++) { uint8_t off[3] = {(uint8_t)(0xB0 | i), 123, 0}; send(m, off, 3); } }
    if ((c >> 4 & 3) == 1 && m->recording) { m->recording = false; give(m, (uint8_t)m->since); give(m, END); }
    if ((c >> 4 & 3) == 2) { m->recording = true; m->since = 0; }
    if (!ran) { m->due = now; m->fraction = 0; }
    if ((c >> 2 & 3) == 2) play(m);
}
static void command(Mpu *m, uint8_t c, uint64_t now) {
    if (c == 0xFF) { bool was = m->uart; reset(m); if (!was) give(m, ACK); tell(m); return; }
    if (m->uart) return;
    m->sending = m->command = -1;
    if (c < 0x30) { give(m, ACK); start_stop(m, c, now); return; }
    give(m, ACK);
    if (c == 0x3F) { m->uart = true; m->playing = m->recording = false; }
    else if (c >= 0xD0 && c <= 0xD7) { m->sending = c & 7; m->have = 0; }
    else if (c == 0xDF) { m->sending = 8; m->have = 0; }
    else if (c >= 0xE0 && c < 0xF0) m->command = c;
    else if (c >= 0xA0 && c <= 0xA7) give(m, (uint8_t)m->track[c & 7].left);
    else if (c >= 0xC2 && c <= 0xC8) m->timebase = 48 + (c - 0xC2) * 24;
    else switch (c) {
        case 0x88: m->thru = false; break; case 0x89: m->thru = true; break;
        case 0x8A: m->stopped_in = false; break; case 0x8B: m->stopped_in = true; break;
        case 0x94: m->clocks = false; break; case 0x95: m->clocks = true; m->beats = 0; if (!m->playing && !m->recording) { m->due = now; m->fraction = 0; } break;
        case 0x96: m->to_host = false; break; case 0x97: m->to_host = true; break;
        case 0xAB: give(m, (uint8_t)m->since); m->since = 0; break;
        case 0xAC: give(m, 0x15); break; case 0xAD: give(m, 0x01); break; case 0xAF: give(m, (uint8_t)m->tempo); break;
        case 0xB1: m->since = 0; break;
        case 0xB8: for (int t = 0; t < 8; t++) m->track[t] = (Track){ .on = m->track[t].on }; m->answering = -1; ask(m); break;
        case 0xB9: m->active = 0; for (int t = 0; t < 8; t++) m->track[t].on = false; m->answering = -1; break;
    }
}
static void data(Mpu *m, uint8_t b) {
    if (m->uart) { m->w.out(m->w.user, b); return; }
    if (m->command >= 0) {
        switch (m->command) {
        case 0xE0: m->tempo = b < 8 ? 8 : b; break;
        case 0xE7: m->ratio = b < 4 ? 4 : b; break;
        case 0xEC: m->active = b; for (int t = 0; t < 8; t++) if (!m->playing) m->track[t].on = b >> t & 1; break;
        }
        m->command = -1; return;
    }
    if (m->sending == 8) {                                      // a system message, for now
        if (!m->have) m->event[0] = b;
        m->have++; m->w.out(m->w.user, b);
        if (m->event[0] == 0xF0 ? b == 0xF7 : m->have >= length(m->event[0])) m->sending = -1;
        return;
    }
    if (m->sending >= 0) {                                      // a track's, for now
        uint8_t *run = &m->running[m->sending];
        if (!m->have && b < 0x80) m->event[m->have++] = *run ? *run : 0x90;
        m->event[m->have++] = b;
        if (m->event[0] < 0xF0) *run = m->event[0];
        if (m->have >= length(m->event[0])) { send(m, m->event, m->have); m->sending = -1; }
        return;
    }
    if (m->answering < 0) return;
    Track *t = &m->track[m->answering];
    if (!m->part) {
        t->have = 0;
        if (b >= 0xF0) {                                        // 240 ticks and nothing
            t->left = 240; t->over = true; m->answering = -1; ask(m); return;
        }
        t->left = b; t->over = false; m->part = 1; return;
    }
    if (!t->have && b < 0x80) t->event[t->have++] = t->running ? t->running : 0x90;
    t->event[t->have++] = b;
    if (t->event[0] < 0xF0) t->running = t->event[0];
    if (t->have >= length(t->event[0])) { m->answering = -1; ask(m); }
}
static void due(Mpu *m) {                                       // what has no more ticks to wait is played, and the next asked for
    for (int n = 0; n < 8; n++) {
        Track *t = &m->track[n];
        if (!t->on || !t->asked || t->left > 0 || m->answering == n) continue;
        if (!t->over) {
            if (t->event[0] == END) t->on = false;
            else if (t->event[0] < 0xF0) send(m, t->event, t->have);        // F9h, the measure's end, is only counted
        }
        t->asked = false;
    }
    bool any = false; for (int n = 0; n < 8; n++) any |= m->track[n].on;
    if (!any) { m->playing = false; m->answering = -1; give(m, END); return; }
    ask(m);
}
static void run(Mpu *m, uint64_t now) {
    if (m->uart || !(m->playing || m->recording || m->clocks)) return;
    if (now > m->due + 500000) m->due = now;                    // the app was stopped: no rush to catch up
    while (m->due <= now) {
        m->fraction += tick_us(m); m->due += (uint64_t)m->fraction; m->fraction -= (double)(uint64_t)m->fraction;
        if (m->clocks && (m->beats += 4) >= m->ratio * m->timebase / 120) { m->beats = 0; give(m, CLOCK); }
        if (m->recording && ++m->since >= 240) { m->since = 0; give(m, OVERFLOW_); }
        if (m->playing) { for (int t = 0; t < 8; t++) if (m->track[t].asked && m->answering != t && m->track[t].left > 0) m->track[t].left--; due(m); }
    }
}
void mpu_poll(Mpu *m, uint64_t now) { run(m, now); tell(m); }
uint8_t mpu_read(Mpu *m, int port, uint64_t now) {
    run(m, now);
    if (port) return m->head == m->tail ? 0x80 : 0x00;          // it can always be written to
    if (m->head == m->tail) return ACK;
    uint8_t b = m->queue[m->tail++ % sizeof m->queue]; line(m, false); return b;
}
void mpu_write(Mpu *m, int port, uint8_t v, uint64_t now) { run(m, now); if (port) command(m, v, now); else data(m, v); if (m->playing) due(m); }
static void played(void *o, const uint8_t *b, int n) {          // a whole message from the keyboard, in intelligent mode
    Mpu *m = o;
    if (b[0] == 0xF0) { if (m->to_host) { if (m->recording) { give(m, (uint8_t)m->since); m->since = 0; } give(m, SYSEX); for (int i = 0; i < n; i++) give(m, b[i]); } return; }
    if (b[0] >= 0xF0) return;
    if (m->thru) send(m, b, n);
    if (m->recording) { give(m, (uint8_t)m->since); m->since = 0; } else if (!m->stopped_in) return;
    for (int i = 0; i < n; i++) give(m, b[i]);
}
void mpu_in(Mpu *m, const uint8_t *b, int n, uint64_t now) {
    run(m, now);
    for (int i = 0; i < n; i++) if (m->uart) give(m, b[i]); else messages_byte(&m->in, b[i], played, m);
}
Mpu *mpu_new(MpuWires w) { Mpu *m = calloc(1, sizeof *m); m->w = w; reset(m); return m; }
void mpu_free(Mpu *m) { free(m); }
