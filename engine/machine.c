#include "inside.h"
#include <stdarg.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <time.h>

// what tiny386 asks of its host
static uint64_t micros(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000; }
static _Thread_local bool still; static _Thread_local uint32_t still_at;
uint32_t get_uticks(void) { return still ? still_at : (uint32_t)micros(); }
// The timer's ports. A tick that is due is raised first, and the count is that of the same instant: a program that puts the BIOS's ticks and the
// count together must never see the count begun anew without its tick, or its clock goes back by 55 ms.
static void timer_begin(Machine *m) { still_at = (uint32_t)micros(); still = true; i8254_update_irq(m->pit); }
void *bigmalloc(size_t n) { void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); return p == MAP_FAILED ? NULL : p; }

// A halted processor rests here (the Makefile and project.yml name it in place of tiny386's usleep(1), which woke a thread tens of thousands of
// times a second). A quarter of the timer's period at most, so that no tick comes noticeably late, and never over half a millisecond.
static long rest_ns(Machine *m, long most) {
    long count = m ? pit_get_initial_count(m->pit, 0) : 0, ns = (count ? count : 65536) * 838L / 4;
    return ns > most ? most : ns < 20000 ? 20000 : ns;
}
static _Thread_local Machine *resting;
int machine_rest(unsigned ignored) {
    (void)ignored;
    struct timespec t = {0, rest_ns(resting, 500000)};
    uint64_t from = micros();
    int e = nanosleep(&t, NULL);
    if (resting) resting->counts.halted_us += (long long)(micros() - from);
    return e;
}
// A program that waits without halting asks the same thing again and again: is the screen's retrace on, is there a key, where is the mouse.
// When some forty such questions come with fewer than 3000 instructions between there is nothing between them but the loop, so the thread rests a moment:
// once a slice, and the slices are short meanwhile (machine_run), so that the clock, the interrupts and the screen go on in time.
static bool waiting(const Machine *m) { return m->looks >= 40; }
void machine_look(Machine *m, bool person) {
    // told by the instructions between two questions and not by the time: a slow device takes longer for the same few, and it needs the rest most
    long done = cpui386_get_cycle(m->cpu), gap = done - m->looked; m->looked = done;
    if (gap > 60000) { m->looks = m->asked = 0; m->asked_from = done; }                    // it did something
    else if (++m->asked == 16) {                                                           // the mean of sixteen: they are counted in lumps, and an interrupt between two is no reason to start over
        m->looks = done - m->asked_from < 16 * 3000 ? m->looks + 16 : m->looks / 2; m->asked = 0; m->asked_from = done;
        if (m->looks > 200) m->looks = 200;
    }
    if (waiting(m) && !m->rested) {
        // long at it, and only for a key or the mouse: as long as a halted processor rests, but not past the timer's tick
        struct timespec t = {0, m->looks < 60 ? 60000 : person && m->looks >= 150 ? rest_ns(m, 500000) : 150000}; uint64_t now = micros();
        m->rested = true;
        nanosleep(&t, NULL);
        m->counts.waits++; m->counts.waited_us += (long long)(micros() - now);
    }
}
MachineCounts machine_counts(Machine *m) { m->counts.instructions = cpui386_get_cycle(m->cpu); return m->counts; }

void bigfree(void *p, size_t n) { if (p) munmap(p, n); }

void say(Machine *m, const char *format, ...) {
    char line[300]; va_list a;
    if (!m->setup.text) return;
    va_start(a, format); vsnprintf(line, sizeof line, format, a); va_end(a);
    m->setup.text(m->setup.user, line);
}

// tiny386 gave up (fault.h): out of it, back to machine_run, and the program is over. Nothing there holds a lock or memory by then.
static _Thread_local jmp_buf *way_out; static _Thread_local int gave_up;
_Noreturn void machine_fault(int code) { gave_up = code; if (way_out) longjmp(*way_out, 1); fprintf(stderr, "machine_fault %d\n", code); abort(); }

static void raise_irq(void *cpu, PicState2 *pic) { (void)pic; cpui386_raise_irq(cpu); }
static int read_irq(void *o) { Machine *m = o; int n = i8259_read_irq(m->pic); m->counts.interrupts++; if (n == m->key_vector) m->key_held = false; return n; }
static void set_irq(void *pic, int irq, int level) { i8259_set_irq(pic, irq, level); }
static void reset_asked(void *o) { ((Machine *)o)->ended = true; }

// an interrupt stub's OUT: our BIOS or DOS answers, with the caller's registers in m->r
static int traced(void) { static int t = -1; if (t < 0) t = getenv("MACHINE_TRACE") != NULL; return t; }
static void trap(Machine *m, int n) {
    m->counts.traps++;
    CPUI386_State before;
    cpui386_get_state(m->cpu, &m->r);
    before = m->r;
    m->frame = (m->r.seg[SS] & 0xFFFF) * 16 + (m->r.gpr[SP] & 0xFFFF);
    m->wait = false;
    int trace = traced();
    if (trace && n != 8) fprintf(stderr, "int %02X ax=%04X bx=%04X cx=%04X dx=%04X ds=%04X es=%04X from %04X:%04X ss:sp %04X:%04X\n", n, r16(m, AX), r16(m, BX), r16(m, CX), r16(m, DX),
        m->r.seg[DS], m->r.seg[ES], get16(m->mem + m->frame + 2), get16(m->mem + m->frame), m->r.seg[SS], r16(m, SP));
    if (n == 0x10 || n == 0x21 || n == 0x29) m->drawn_on = true;                       // our own BIOS and DOS draw past the callbacks
    if (n == XMS_CALL) xms_call(m);
    else if (n == 0x67) ems_call(m);
    else if (n >= 0x20 && n <= 0x2F && n != 0x2F) dos_call(m, n); else bios_call(m, n);
    if (trace && n == 0x21 && !m->wait) fprintf(stderr, "    = ax=%04X bx=%04X cx=%04X dx=%04X%s\n", r16(m, AX), r16(m, BX), r16(m, CX), r16(m, DX), get16(m->mem + m->frame + 4) & CF ? " carry" : "");
    if (!m->wait) {
        for (int i = 0; i < 8; i++) if (m->r.gpr[i] != before.gpr[i]) cpui386_set_gpr(m->cpu, i, m->r.gpr[i]);
        for (int i = 0; i < 6; i++) if (i != CS && m->r.seg[i] != before.seg[i]) cpui386_load_seg(m->cpu, i, (int)m->r.seg[i]);
    }
    cpu_setflags(m->cpu, m->wait ? CF : 0, m->wait ? 0 : CF);        // carry: the stub rests and asks again
}


static bool is_gus(int p) { return (p >= 0x240 && p <= 0x24F) || (p >= 0x340 && p <= 0x347); }
static void gus_irq(void *m, int level) { set_irq(((Machine *)m)->pic, 5, level); }

static void midi_byte(Machine *m, uint8_t v);
// The Sound Blaster's MIDI port, by its programming guide: 38h sends one byte; 34h to 37h make every byte written MIDI and give what is played, until
// the card is reset; 30h gives one byte that came, 31h all that come with an interrupt each until it is written again. The rest is the card's own; how many bytes follow a command is known so as not to take data for one.
static int dsp_args(uint8_t c) {
    if (c >= 0xB0 && c <= 0xCF) return 3;
    switch (c) {
    case 0x10: case 0x40: case 0x38: case 0xE0: case 0xE2: case 0xE4: case 0x04: case 0x0F: return 1;
    case 0x05: case 0x0E: case 0x14: case 0x16: case 0x17: case 0x24: case 0x41: case 0x42: case 0x48: case 0x74: case 0x75: case 0x76: case 0x77: case 0x80: return 2;
    }
    return 0;
}
static void dsp_irq(Machine *m, bool up) { up = up && m->dsp.irq && m->dsp.head != m->dsp.tail; if (up != m->dsp.up) { m->dsp.up = up; set_irq(m->pic, m->dsp.number, up); } }       // as the MPU-401's (mpu.c)
static bool dsp_midi(Machine *m, uint8_t v) {                // true: it was ours
    if (m->dsp.uart) { midi_byte(m, v); return true; }
    if (m->dsp.byte) { m->dsp.byte = false; midi_byte(m, v); return true; }
    if (m->dsp.args) { m->dsp.args--; return false; }
    if (v == 0x38) { m->dsp.byte = true; return true; }
    if (v >= 0x34 && v <= 0x37) { m->dsp.uart = true; m->dsp.irq = v & 1; m->dsp.head = m->dsp.tail; return true; }
    if (v == 0x30 || v == 0x31) { bool off = v & 1 && m->dsp.input && m->dsp.irq; m->dsp.input = !off; m->dsp.irq = v & 1 && !off; dsp_irq(m, false); return true; }
    m->dsp.args = dsp_args(v);
    return false;
}
static uint8_t dsp_uart_read(Machine *m, int p) {
    if (p == 0x22A) { uint8_t b = 0; if (m->dsp.head != m->dsp.tail) b = m->dsp.in[m->dsp.tail++ % sizeof m->dsp.in]; if (m->dsp.input && !m->dsp.irq) m->dsp.input = false; dsp_irq(m, false); return b; }
    if (p == 0x22E) return m->dsp.head != m->dsp.tail ? 0x80 : 0x00;
    return 0x00;                                             // 22Ch: it can be written to
}
// The card and its recording share one interrupt line: what is new is a new edge, and it stays up while one of them waits.
static int card_waiting(Machine *m) { sb16_mixer_write_indexb(m->sb16, 0x224, 0x82); int w = (int)sb16_mixer_read(m->sb16, 0x225) & 3; sb16_mixer_write_indexb(m->sb16, 0x224, m->dsp.mixer); return w; }
static void record_irq(void *o) { Machine *m = o; set_irq(m->pic, m->dsp.number, 0); set_irq(m->pic, m->dsp.number, 1); }
static uint8_t dsp_read(Machine *m, int p) {
    int which = p == 0x22E ? 1 : p == 0x22F ? 2 : 0, a;
    if (p == 0x22A && (a = record_answer(m->record, true)) >= 0) return (uint8_t)a;
    int was = record_waiting(m->record); uint8_t v = (uint8_t)sb16_dsp_read(m->sb16, (uint32_t)p);
    if (which && was) {
        record_acknowledge(m->record, which);
        if (record_waiting(m->record) || card_waiting(m)) record_irq(m); else set_irq(m->pic, m->dsp.number, 0);
    }
    if (p == 0x22E && record_answer(m->record, false) >= 0) v |= 0x80;
    return v;
}
static void sound_wanted(void *o, bool on) { Machine *m = o; if (m->setup.sound_in) m->setup.sound_in(m->setup.user, on); }
void machine_sound_in(Machine *m, const int16_t *mono, int frames, int rate) { record_give(m->record, mono, frames, rate); }
static void mpu_out(void *m, uint8_t b) { midi_byte(m, b); }
static void mpu_irq(void *m, int level) { set_irq(((Machine *)m)->pic, 9, level); }

// a program's own keyboard handler reads the byte and hands on to the BIOS, which reads the same one
int read_key_port(Machine *m) {
    if (!m->key_held) { m->key_byte = (uint8_t)kbd_read_data(m->i8042, 0x60); m->key_held = true; }
    return m->key_byte;
}
static void midi_byte(Machine *m, uint8_t v) {
    if (m->player && m->to_synth) player_byte(m->player, v, micros());
    if (m->to_out) messages_byte(&m->messages, v, m->setup.midi_out, m->setup.user);
}
void machine_midi_to(Machine *m, bool synth, bool out) {
    synth = synth && m->player; out = out && m->setup.midi_out;
    for (int c = 0; c < 16; c++) {
        static const uint8_t quiet[3][2] = {{64, 0}, {123, 0}, {120, 0}};        // the pedal up, notes off, sound off
        for (int k = 0; k < 3; k++) {
            uint8_t b[3] = {(uint8_t)(0xB0 | c), quiet[k][0], quiet[k][1]};
            if (m->to_synth && !synth) for (int i = 0; i < 3; i++) player_byte(m->player, b[i], micros());
            if (m->to_out && !out) m->setup.midi_out(m->setup.user, b, 3);
        }
    }
    if (out != m->to_out) m->messages.have = 0, m->messages.exclusive = false;
    m->to_synth = synth; m->to_out = out;
}
static uint8_t in8(void *o, int p) {
    Machine *m = o;
    if (is_gus(p)) return (uint8_t)gus_read(m->gus, p, micros());
    switch (p) {
    case 0x20: case 0x21: case 0xA0: case 0xA1: return (uint8_t)i8259_ioport_read(m->pic, (uint32_t)p);
    case 0x40: case 0x41: case 0x42: case 0x43: { timer_begin(m); uint8_t b = (uint8_t)i8254_ioport_read(m->pit, (uint32_t)p); still = false; return b; }
    case 0x60: return (uint8_t)read_key_port(m);
    case 0x3DA: case 0x3BA:                                         // bit 0 also in the short pause after each line, which programs wait for: a pattern of 16 with every
                                                                    // order of on and off in it, as some want it off and on in two reads in a row
        machine_look(m, false);
        vga_step(m->vga);
        return (uint8_t)(vga_ioport_read(m->vga, (uint32_t)p) | (0xA6F0 >> (m->reads_3da++ & 15) & 1));
    case 0x61: return (uint8_t)pcspk_ioport_read(m->speaker);
    case 0x64: return (uint8_t)kbd_read_status(m->i8042, (uint32_t)p);
    case 0x70: case 0x71: return cmos_ioport_read(m->cmos, p);
    case 0x92: return m->port92;
    case 0x330: case 0x331: { uint8_t b = mpu_read(m->mpu, p - 0x330, micros()); if (traced()) fprintf(stderr, "mpu read %s %02X\n", p & 1 ? "status" : "data", b); return b; }
    case 0x225: return (uint8_t)(sb16_mixer_read(m->sb16, (uint32_t)p) | (m->dsp.mixer == 0x82 ? (unsigned)record_waiting(m->record) : 0));
    case 0x226: case 0x22A: case 0x22C: case 0x22D: case 0x22E: case 0x22F: if (p != 0x226 && (m->dsp.uart || (m->dsp.input && p != 0x22C && (!m->dsp.irq || m->dsp.head != m->dsp.tail)))) return dsp_uart_read(m, p); return dsp_read(m, p);
    case 0x220: case 0x222: case 0x228: case 0x388: case 0x38A: return fm_status(m->fm, micros());
    }
    if (p < 0x08) return (uint8_t)i8257_read_chan(m->dma, (uint32_t)p, 1);
    if (p < 0x10) return (uint8_t)i8257_read_cont(m->dma, (uint32_t)p - 8, 1);
    if (p >= 0x81 && p <= 0x87) return (uint8_t)i8257_read_page(m->dma, (uint32_t)p - 0x80);
    if (p >= 0x89 && p <= 0x8F) return (uint8_t)i8257_read_page(m->hdma, (uint32_t)p - 0x88);
    if (p >= 0xC0 && p <= 0xCF) return (uint8_t)i8257_read_chan(m->hdma, (uint32_t)p - 0xC0, 1);
    if (p >= 0xD0 && p <= 0xDF) return (uint8_t)i8257_read_cont(m->hdma, (uint32_t)p - 0xD0, 1);
    if ((p >= 0x3B4 && p <= 0x3B5) || p == 0x3BA || (p >= 0x3C0 && p <= 0x3DF)) return (uint8_t)vga_ioport_read(m->vga, (uint32_t)p);
    return 0xFF;
}
static void out8(void *o, int p, uint8_t v) {
    Machine *m = o;
    if (is_gus(p)) { gus_write(m->gus, p, v, micros()); return; }
    if (p >= 0xE0 && p <= 0xF9) { for (int i = 0; i < TRAP_COUNT; i++) if (TRAPS[i][1] == p) trap(m, TRAPS[i][0]); return; }
    switch (p) {
    case 0x20: case 0x21: case 0xA0: case 0xA1:
        if (p == 0x20 && v & 0x10) m->pic_begun = true; else if (p == 0x21 && m->pic_begun) { m->pic_begun = false; m->key_vector = (v & 0xF8) + 1; }
        i8259_ioport_write(m->pic, (uint32_t)p, v); return;
    case 0x42: case 0x43: speaker_timer(m->cone, p, v, micros());        // and on
        __attribute__((fallthrough));
    case 0x40: case 0x41: timer_begin(m); i8254_ioport_write(m->pit, (uint32_t)p, v); still = false; return;
    case 0x60: kbd_write_data(m->i8042, (uint32_t)p, v); return;
    case 0x61: speaker_port(m->cone, v, micros()); pcspk_ioport_write(m->speaker, v); return;
    case 0x64: kbd_write_command(m->i8042, (uint32_t)p, v); return;
    case 0x70: case 0x71: cmos_ioport_write(m->cmos, p, v); return;
    case 0x92: m->port92 = v; return;
    case 0x330: case 0x331: if (traced()) fprintf(stderr, "mpu %s %02X\n", p & 1 ? "command" : "data", v); mpu_write(m->mpu, p - 0x330, v, micros()); return;
    case 0x224: m->dsp.mixer = v; sb16_mixer_write_indexb(m->sb16, (uint32_t)p, v); return;
    case 0x225: if (m->dsp.mixer == 0x80 && v & 15) m->dsp.number = v & 1 ? 9 : v & 2 ? 5 : v & 4 ? 7 : 10; sb16_mixer_write_datab(m->sb16, (uint32_t)p, v); return;
    case 0x226: m->dsp.args = 0; m->dsp.byte = m->dsp.uart = m->dsp.input = m->dsp.irq = false; m->dsp.head = m->dsp.tail; record_reset(m->record); sb16_dsp_write(m->sb16, (uint32_t)p, v); return;
    case 0x22C: if ((!m->dsp.uart && record_byte(m->record, v, dsp_args(v), micros())) || dsp_midi(m, v)) return; sb16_dsp_write(m->sb16, (uint32_t)p, v); return;
    case 0x220: case 0x221: case 0x222: case 0x223: fm_write(m->fm, p - 0x220, v, micros()); return;
    case 0x228: case 0x229: fm_write(m->fm, p - 0x228, v, micros()); return;
    case 0x388: case 0x389: case 0x38A: case 0x38B: fm_write(m->fm, p - 0x388, v, micros()); return;
    }
    if (p < 0x08) i8257_write_chan(m->dma, (uint32_t)p, v, 1);
    else if (p < 0x10) i8257_write_cont(m->dma, (uint32_t)p - 8, v, 1);
    else if (p >= 0x81 && p <= 0x87) i8257_write_page(m->dma, (uint32_t)p - 0x80, v);
    else if (p >= 0x89 && p <= 0x8F) i8257_write_page(m->hdma, (uint32_t)p - 0x88, v);
    else if (p >= 0xC0 && p <= 0xCF) i8257_write_chan(m->hdma, (uint32_t)p - 0xC0, v, 1);
    else if (p >= 0xD0 && p <= 0xDF) i8257_write_cont(m->hdma, (uint32_t)p - 0xD0, v, 1);
    else if ((p >= 0x3B4 && p <= 0x3B5) || p == 0x3BA || (p >= 0x3C0 && p <= 0x3DF)) { m->drawn_on = true; vga_ioport_write(m->vga, (uint32_t)p, v); }
}
static uint16_t in16(void *o, int p) {
    if ((p == 0x1CE || p == 0x1CF) && !((Machine *)o)->setup.no_vesa) return (uint16_t)vbe_read(((Machine *)o)->vga, (uint32_t)p - 0x1CE);
    if (is_gus(p)) return (uint16_t)gus_read16(((Machine *)o)->gus, p, micros());
    return (uint16_t)(in8(o, p) | in8(o, p + 1) << 8);
}
static void out16(void *o, int p, uint16_t v) {
    if ((p == 0x1CE || p == 0x1CF) && !((Machine *)o)->setup.no_vesa) { ((Machine *)o)->drawn_on = true; vbe_write(((Machine *)o)->vga, (uint32_t)p - 0x1CE, v); return; }
    if (is_gus(p)) { gus_write16(((Machine *)o)->gus, p, v, micros()); return; }
    out8(o, p, (uint8_t)v); out8(o, p + 1, (uint8_t)(v >> 8));
}
static uint32_t in32(void *o, int p) { return in16(o, p) | (uint32_t)in16(o, p + 2) << 16; }
static void out32(void *o, int p, uint32_t v) { out16(o, p, (uint16_t)v); out16(o, p + 2, (uint16_t)(v >> 16)); }
static int in_many(void *o, int p, uint8_t *b, int size, int n) { (void)o; (void)p; (void)b; (void)size; (void)n; return 0; }
static int out_many(void *o, int p, uint8_t *b, int size, int n) { (void)o; (void)p; (void)b; (void)size; (void)n; return 0; }

// video memory: the window at A0000h, and the whole of it at LFB
static uint8_t mem_r8(void *o, uint32_t a) {
    Machine *m = o;
    if (a >= LFB) return a - LFB < m->vram_size ? m->vram[a - LFB] : 0xFF;
    return a < 0xC0000 ? vga_mem_read(m->vga, a - 0xA0000) : 0xFF;
}
static void mem_w8(void *o, uint32_t a, uint8_t v) {
    Machine *m = o;
    m->drawn_on = true; m->looks = 0;
    if (a >= LFB) { if (a - LFB < m->vram_size) m->vram[a - LFB] = v; }
    else if (a < 0xC0000) vga_mem_write(m->vga, a - 0xA0000, v);
}
static uint16_t mem_r16(void *o, uint32_t a) { return (uint16_t)(mem_r8(o, a) | mem_r8(o, a + 1) << 8); }
static uint32_t mem_r32(void *o, uint32_t a) { return mem_r16(o, a) | (uint32_t)mem_r16(o, a + 2) << 16; }
static void mem_w16(void *o, uint32_t a, uint16_t v) {
    Machine *m = o;
    m->drawn_on = true; m->looks = 0;
    if (a >= LFB) { if (a - LFB + 1 < m->vram_size) memcpy(m->vram + (a - LFB), &v, 2); }
    else if (a < 0xC0000) vga_mem_write16(m->vga, a - 0xA0000, v);
}
static void mem_w32(void *o, uint32_t a, uint32_t v) {
    Machine *m = o;
    m->drawn_on = true; m->looks = 0;
    if (a >= LFB) { if (a - LFB + 3 < m->vram_size) memcpy(m->vram + (a - LFB), &v, 4); }
    else if (a < 0xC0000) vga_mem_write32(m->vga, a - 0xA0000, v);
}
static bool mem_many(void *o, uint32_t a, uint8_t *b, int n) {
    Machine *m = o;
    m->drawn_on = true; m->looks = 0;
    if (a >= LFB) { if (a - LFB + (uint32_t)n > m->vram_size) return false; memcpy(m->vram + (a - LFB), b, (size_t)n); return true; }
    return a < 0xC0000 && vga_mem_write_string(m->vga, a - 0xA0000, b, n);
}

Machine *machine_new(const MachineSetup *setup) {
    Machine *m = calloc(1, sizeof *m);
    CPU_CB *cb = NULL;
    m->setup = *setup;
    // 32 MB: some programs want more than 15 above the first one (Adlib Tracker II), and the old calls and programs that take the size for a number with a sign still have it right
    m->mem_size = (uint32_t)(setup->memory_mb ? setup->memory_mb : 32) << 20;
    m->mem = bigmalloc(m->mem_size);
    m->vram_size = 2u << 20; m->vram = bigmalloc(m->vram_size);
    m->picture = bigmalloc(MACHINE_W * MACHINE_H * 4);
    m->cpu = cpui386_new(4, (char *)m->mem, m->mem_size, &cb);
    cpui386_enable_fpu(m->cpu);
    m->pic = i8259_init(raise_irq, m->cpu); m->key_vector = 9;
    m->pit = i8254_init(0, m->pic, set_irq);
    m->cmos = cmos_init(m->mem_size, 8, m->pic, set_irq);
    // the memory, as a PC's setup writes it down: 640 KB, and what is above the first megabyte. Programs read it there
    unsigned above = (m->mem_size >> 10) - 1024; if (above > 65535) above = 65535;
    const uint8_t size[][2] = {{0x15, 640 & 255}, {0x16, 640 >> 8}, {0x17, above & 255}, {0x18, above >> 8}, {0x30, above & 255}, {0x31, above >> 8}};
    for (unsigned i = 0; i < sizeof size / sizeof *size; i++) { cmos_ioport_write(m->cmos, 0x70, size[i][0]); cmos_ioport_write(m->cmos, 0x71, size[i][1]); }
    m->vga = vga_init((char *)m->vram, (int)m->vram_size, (uint8_t *)m->picture, MACHINE_W, MACHINE_H);
    m->i8042 = i8042_init(&m->kbd, &m->ps2mouse, 1, 12, m->pic, set_irq, m, reset_asked);
    m->dma = i8257_new((char *)m->mem, m->mem_size, 0x00, 0x80, 0x480, 0);
    m->hdma = i8257_new((char *)m->mem, m->mem_size, 0xC0, 0x88, 0x488, 1);
    m->sb16 = sb16_new(0x220, 7, m->dma, m->hdma, m->pic, set_irq);
    m->dsp.number = 7;
    m->record = record_new((RecordWires){m->dma, m->hdma, record_irq, sound_wanted, m});
    m->speaker = pcspk_init(m->pit);
    m->cone = speaker_new(MACHINE_RATE);
    m->fm = fm_new();
    m->gus = gus_new(m->dma, m->hdma, 3, gus_irq, m);
    if (setup->synth) m->player = player_new(MACHINE_RATE, setup->bank, setup->voices);
    m->to_synth = m->player != NULL; m->to_out = setup->midi_out && !setup->midi_out_off;
    m->port92 = 2;
    m->mpu = mpu_new((MpuWires){mpu_out, mpu_irq, m});
    *cb = (CPU_CB){ .pic = m, .pic_read_irq = read_irq, .io = m, .io_read8 = in8, .io_write8 = out8, .io_read16 = in16,
        .io_write16 = out16, .io_read32 = in32, .io_write32 = out32, .io_read_string = in_many, .io_write_string = out_many,
        .iomem = m, .iomem_read8 = mem_r8, .iomem_write8 = mem_w8, .iomem_read16 = mem_r16, .iomem_write16 = mem_w16,
        .iomem_read32 = mem_r32, .iomem_write32 = mem_w32, .iomem_write_string = mem_many };
    cpui386_reset(m->cpu);
    bios_start(m);
    m->ems = ems_new(m);
    m->dos = dos_new(m);
    return m;
}
bool machine_start(Machine *m, const char *program, const char *arguments) { m->ended = false; return dos_start(m, program, arguments); }
static bool run(Machine *m);
bool machine_crashed(const Machine *m) { return m->crashed; }
bool machine_divided(const Machine *m) { return m->divided; }
bool machine_run(Machine *m) {
    jmp_buf here;
    if (m->crashed) return false;
    if (setjmp(here)) { way_out = NULL; m->ended = m->crashed = true; m->exit_code = 255; say(m, "the processor could not go on (%d)", gave_up); return false; }
    way_out = &here; bool on = run(m); way_out = NULL;
    return on;
}
static bool run(Machine *m) {
    resting = m;
    double mips = m->setup.mips;
    int slice = waiting(m) ? 256 : 10240;
    if (mips > 0) {                                                  // it may run a rest's length ahead of the clock, and then rests until that is paid.
                                                                     // Before the interrupts are raised, or one would wait for as long as this rests
        double most = rest_ns(m, 1000000) / 1000.0;                  // us; the timer's ticks go before it
        uint64_t now = micros(); long done = cpui386_get_cycle(m->cpu);
        if (slice > mips * most) slice = mips * most < 64 ? 64 : (int)(mips * most);
        m->owed += (double)(done - m->done) / mips - (double)(now - m->paced); m->done = done; m->paced = now;
        if (m->owed < -4000) m->owed = -4000;
        if (m->owed > most / 2) { struct timespec t = {0, (long)((m->owed < most ? m->owed : most) * 1000)}; nanosleep(&t, NULL); m->counts.paced++; vga_step(m->vga); return !m->ended; }
    }
    i8254_update_irq(m->pit);
    cmos_update_irq(m->cmos);
    kbd_step(m->i8042);
    gus_poll(m->gus, micros());
    mpu_poll(m->mpu, micros());
    if (m->dsp.irq) dsp_irq(m, true);
    record_poll(m->record, micros());
    i8257_dma_run(m->dma);
    i8257_dma_run(m->hdma);
    m->rested = false;
    // a program that single-steps itself goes by the interpreter, its handler too, until it has left off for a while
    if (cpu_trapping(m->cpu)) m->single = 400;
    for (int i = 0; i < 4000 && !m->ended && m->single; i++) { cpu_trap_step(m->cpu); m->single = cpu_trapping(m->cpu) ? 400 : m->single - 1; }
    if (m->single) slice = 0;
    if (!m->ended && slice) cpui386_step(m->cpu, slice);
    vga_step(m->vga);
    return !m->ended;
}
int machine_exit_code(const Machine *m) { return m->exit_code; }
static void drawn(void *o, int x, int y, int w, int h) { (void)o; (void)x; (void)y; (void)w; (void)h; }
bool machine_picture_changed(Machine *m) {              // text has a cursor that blinks: eight looks a second are enough
    return m->drawn_on || (!m->vbe_mode && m->mode <= 7 && micros() - m->blink > 125000);
}
// A text screen a program has made larger than the usual 720 by 400 by itself, as 90 columns of 40 rows: what the CRT controller says
static void text_size(Machine *m, int *w, int *h) {
    int at = vga_ioport_read(m->vga, 0x3CC) & 1 ? 0x3D4 : 0x3B4; uint32_t was = vga_ioport_read(m->vga, at), seq = vga_ioport_read(m->vga, 0x3C4), v[3];
    static const uint8_t which[3] = {0x01, 0x07, 0x12};
    for (int i = 0; i < 3; i++) { vga_ioport_write(m->vga, at, which[i]); v[i] = vga_ioport_read(m->vga, at + 1); }
    vga_ioport_write(m->vga, 0x3C4, 1); uint32_t clock = vga_ioport_read(m->vga, 0x3C5);
    vga_ioport_write(m->vga, at, was); vga_ioport_write(m->vga, 0x3C4, seq);
    int high = (int)(v[2] | (v[1] & 2) << 7 | (v[1] & 0x40) << 3) + 1, wide = (int)(v[0] + 1) * (clock & 1 ? 8 : 9) * (clock & 8 ? 2 : 1);
    if (high > *h && high <= MACHINE_H) *h = high;
    if (wide > *w && wide <= MACHINE_W) *w = wide;
}
const uint32_t *machine_picture(Machine *m, int *w, int *h) {
    m->drawn_on = false; m->blink = micros();
    vga_refresh(m->vga, drawn, NULL, 1);
    bool text = !m->vbe_mode && (m->mode <= 3 || m->mode == 7);
    *w = m->vbe_mode ? m->vbe_w : text && m->cols == 80 ? 720 : 640;                    // drawn in the middle; 200 lines are drawn twice
    *h = m->vbe_mode ? m->mouse_h : text ? 400 : m->high == 200 ? 400 : m->high;
    if (text) text_size(m, w, h);
    return m->picture + (MACHINE_H - *h) / 2 * MACHINE_W + (MACHINE_W - *w) / 2;
}
bool machine_picture_to(Machine *m, void *to, int row_bytes, int *w, int *h) {
    if (row_bytes < MACHINE_W * 4) return false;
    const uint32_t *p = machine_picture(m, w, h);
    for (int y = 0; y < *h; y++, p += MACHINE_W) {
        uint32_t *o = (uint32_t *)((char *)to + (size_t)y * (size_t)row_bytes);
        for (int x = 0; x < *w; x++) o[x] = p[x] | 0xFF000000u;
    }
    return true;
}
void machine_audio(Machine *m, int16_t *out, int frames) {
    memset(out, 0, (size_t)frames * 4);
    sb16_audio_callback(m->sb16, (uint8_t *)out, frames * 4);
    fm_add(m->fm, out, frames, MACHINE_RATE, micros());
    gus_add(m->gus, out, frames, micros());
    speaker_add(m->cone, out, frames, micros());
    if (m->player) player_add(m->player, out, frames, micros());
}
void machine_key(Machine *m, int scancode, bool down) { ps2_put_keycode(m->kbd, down, scancode); }
void machine_mouse(Machine *m, int x, int y, int buttons) { m->mouse.x = x; m->mouse.y = y; int was = m->mouse.buttons; m->mouse.buttons = buttons;
    for (int b = 0; b < 3; b++) if ((was ^ buttons) >> b & 1) {
        int down = buttons >> b & 1;
        bios_mouse_moved(m);
        if (down) { m->mouse.press[b].n++; m->mouse.press[b].x = m->mouse.mx; m->mouse.press[b].y = m->mouse.my; }
        else { m->mouse.release[b].n++; m->mouse.release[b].x = m->mouse.mx; m->mouse.release[b].y = m->mouse.my; }
    }
    int px = m->mouse.mx, py = m->mouse.my;
    bios_mouse_moved(m);
    if (px != m->mouse.mx || py != m->mouse.my) m->mouse.pending |= 1;
    for (int b = 0; b < 2; b++) if ((was ^ buttons) >> b & 1) m->mouse.pending |= (buttons >> b & 1 ? 2 : 4) << b * 2;
    if (m->mouse.pending & m->mouse.mask) set_irq(m->pic, 12, 1);
}
void machine_irq(Machine *m, int irq, int level) { set_irq(m->pic, irq, level); }
void machine_midi_in(Machine *m, const uint8_t *b, int n) {
    if (m->dsp.uart || m->dsp.input) { for (int i = 0; i < n && m->dsp.head - m->dsp.tail < sizeof m->dsp.in; i++) m->dsp.in[m->dsp.head++ % sizeof m->dsp.in] = b[i]; dsp_irq(m, true); return; }
    mpu_in(m->mpu, b, n, micros());
}
void machine_one(Machine *m) { cpu_trap_step(m->cpu); }
void machine_where(Machine *m, char *t, int size) {
    CPUI386_State s; cpui386_get_state(m->cpu, &s);
    int n = snprintf(t, (size_t)size, "%s %04X:%08X ax=%X bx=%X cx=%X dx=%X si=%X di=%X flags=%X:", s.cr0 & 1 ? "protected" : "real", s.seg[CS], s.ip, s.gpr[AX], s.gpr[BX], s.gpr[CX], s.gpr[DX], s.gpr[SI], s.gpr[DI], s.flags);
    for (int i = -8; i < 16 && n < size - 4; i++) { uint8_t b = 0; if (!cpu_load8(m->cpu, CS, s.ip + (uint32_t)i, &b)) break; n += snprintf(t + n, (size_t)(size - n), i == 0 ? " [%02X]" : " %02X", b); }
}
void machine_free(Machine *m) {
    if (!m) return;
    machine_midi_to(m, false, false);                                // nothing goes on sounding on a device
    ems_free(m->ems); dos_free(m->dos); player_free(m->player); mpu_free(m->mpu); speaker_free(m->cone); record_free(m->record); fm_free(m->fm); gus_free(m->gus); cpui386_delete(m->cpu);
    munmap(m->mem, m->mem_size); munmap(m->vram, m->vram_size); munmap(m->picture, MACHINE_W * MACHINE_H * 4);
    free(m);            // tiny386's devices have no way to be freed: a few kilobytes a run
}
