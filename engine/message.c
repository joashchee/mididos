#include "message.h"

static int length(uint8_t s) {
    if (s >= 0xF0) return s == 0xF2 ? 3 : s == 0xF1 || s == 0xF3 ? 2 : s == 0xF6 ? 1 : 0;       // F4 and F5 mean nothing
    return (s & 0xE0) == 0xC0 ? 2 : 3;
}
void messages_byte(Messages *m, uint8_t b, MessageOut *out, void *user) {
    if (b >= 0xF8) { if (b != 0xF9 && b != 0xFD) out(user, &b, 1); return; }                    // may come inside any other
    if (m->exclusive) {
        if (b < 0x80 || b == 0xF7) {
            if (m->have < (int)sizeof m->part) m->part[m->have++] = b; else m->lost = true;
            if (b == 0xF7) { if (!m->lost) out(user, m->part, m->have); m->exclusive = m->lost = false; m->have = 0; }
            return;
        }
        m->exclusive = m->lost = false; m->have = 0;                                             // cut short: not sent
    }
    if (b >= 0x80) {
        m->running = b < 0xF0 ? b : 0; m->have = 0; m->want = length(b);
        if (b == 0xF0) { m->exclusive = true; m->part[m->have++] = b; return; }
        if (!m->want) return;
        m->part[m->have++] = b;
    } else {
        if (!m->have) { if (!m->running) return; m->part[m->have++] = m->running; m->want = length(m->running); }
        m->part[m->have++] = b;
    }
    if (m->have == m->want) { out(user, m->part, m->have); m->have = 0; }
}
