// Shared by machine.c, bios.c and dos.c only.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "machine.h"
#include "i386.h"
#include "i8042.h"
#include "i8254.h"
#include "i8257.h"
#include "i8259.h"
#include "misc.h"
#include "pcspk.h"
#include "sb16.h"
#include "vga.h"
#include "fm.h"
#include "gus.h"
#include "message.h"
#include "midi.h"
#include "mpu.h"
#include "speaker.h"
#include "record.h"

enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS, FS, GS };
enum { CF = 1, ZF = 0x40, IF_ = 0x200 };
// the stubs' OUT: each interrupt we answer has its own port, where no PC device is (tiny386 does not keep IP up to date during one)
static const uint16_t TRAPS[][2] = { {0x00,0xE0}, {0x06,0xE1}, {0x08,0xE2}, {0x09,0xE3}, {0x10,0xE4}, {0x11,0xE5}, {0x12,0xE6}, {0x13,0xE7}, {0x14,0xE8},
    {0x15,0xE9}, {0x16,0xEA}, {0x17,0xEB}, {0x1A,0xEC}, {0x20,0xED}, {0x21,0xEE}, {0x27,0xEF}, {0x28,0xF2}, {0x29,0xF3}, {0x2F,0xF4}, {0x2E,0xF8}, {0x33,0xF5},
    {0x74,0xF6}, {0x100,0xF7}, {0x67,0xF9} };
enum { TRAP_COUNT = sizeof TRAPS / sizeof *TRAPS };
#define ROM_SEG 0xF000
#define STUB(n) ((n) * 32)             // offset of interrupt n's stub in the ROM segment
#define LFB 0xE0000000u
#define XMS_CALL 0x100                 // not an interrupt: the entry point INT 2Fh AX=4310h gives, at ROM_SEG:XMS_ENTRY
#define XMS_ENTRY 0xFE80
#define DIVIDE_TARGET 0xFEC8           // and the divide error's the program's
#define MOUSE_TARGET 0xFEC0            // where the mouse interrupt's stub finds the program's handler

typedef struct Dos Dos;
typedef struct Ems Ems;

struct Machine {
    MachineSetup setup;
    CPUI386 *cpu;
    uint8_t *mem; uint32_t mem_size;
    uint8_t *vram; uint32_t vram_size;
    uint32_t *picture;
    PicState2 *pic; PITState *pit; CMOS *cmos; VGAState *vga;
    KBDState *i8042; PS2KbdState *kbd; PS2MouseState *ps2mouse;
    I8257State *dma, *hdma; SB16State *sb16; PCSpkState *speaker; Speaker *cone; Record *record; Fm *fm; Gus *gus; Player *player; bool to_synth, to_out; Messages messages;
    uint8_t port92;
    long looked, asked_from; int asked, looks; bool rested; unsigned reads_3da;        // a program going round while it waits (machine_look)
    MachineCounts counts;
    int single;
    long done; double owed; uint64_t paced;            // the speed limit's (machine_run)
    uint8_t key_byte; bool key_held;   // what port 60h gives until the next keyboard interrupt
    int key_vector; bool pic_begun;    // that interrupt's number: 9, until a DOS extender moves the first eight elsewhere
    bool ended, crashed, divided; int exit_code;
    // the interrupt being answered
    CPUI386_State r;
    uint32_t frame;                    // where its IP, CS and FLAGS lie
    bool wait;                         // ask again after the next hardware interrupt
    // video
    bool drawn_on; uint64_t blink;     // the picture is no longer what machine_picture gave
    int mode, cols, rows, tall, wide, high; int vbe_mode, vbe_w, mouse_h;     // vbe_w, mouse_h: the picture's size in a VESA mode
    // mouse (INT 33h)
    struct { int x, y, buttons, minx, maxx, miny, maxy, shown; int mx, my, mask, pending; unsigned handler, handler_seg; int px, py, put, moves, putx, puty, fromx, fromy;
             struct { int n, x, y; } press[3], release[3]; } mouse;
    Mpu *mpu;
    // the Sound Blaster's MIDI port, in front of tiny386's card: the command being read, its bytes to come, and the UART mode
    struct { int args; bool byte, uart, input, irq, up; uint8_t in[1024]; unsigned head, tail; int number; uint8_t mixer; } dsp;       // number: the interrupt the card is set to; mixer: the register chosen
    struct { uint32_t at, size; int locks; bool used; } xms[64];
    Dos *dos; Ems *ems;
};

static inline uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
static inline void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static inline uint8_t *at(Machine *m, unsigned seg, unsigned off) { return m->mem + ((seg & 0xFFFF) * 16 + (off & 0xFFFF)); }
// the caller's registers: 16 and 8 bits of them
static inline unsigned r16(Machine *m, int i) { return m->r.gpr[i] & 0xFFFF; }
static inline unsigned lo(Machine *m, int i) { return m->r.gpr[i] & 0xFF; }
static inline unsigned hi(Machine *m, int i) { return m->r.gpr[i] >> 8 & 0xFF; }
static inline void set16(Machine *m, int i, unsigned v) { m->r.gpr[i] = (m->r.gpr[i] & 0xFFFF0000u) | (v & 0xFFFF); }
static inline void setlo(Machine *m, int i, unsigned v) { m->r.gpr[i] = (m->r.gpr[i] & ~0xFFu) | (v & 0xFF); }
static inline void sethi(Machine *m, int i, unsigned v) { m->r.gpr[i] = (m->r.gpr[i] & ~0xFF00u) | (v & 0xFF) << 8; }
static inline void flag(Machine *m, unsigned f, bool on) { uint8_t *p = m->mem + m->frame + 4; put16(p, on ? get16(p) | f : get16(p) & ~f); }

bool cpu_trapping(CPUI386 *cpu);                 // cpu.c
void cpu_trap_step(CPUI386 *cpu);
void say(Machine *m, const char *format, ...);
void machine_look(Machine *m, bool person);         // a question a program may ask again and again while it waits: for the person (keys, mouse), or for the screen's timing
int  read_key_port(Machine *m);
void machine_irq(Machine *m, int irq, int level);
void xms_call(Machine *m);
void bios_start(Machine *m);
void bios_call(Machine *m, int n);
void bios_putc(Machine *m, int c);
int  bios_key(Machine *m, bool take);         // -1: none; else scan << 8 | ascii
void bios_mouse_moved(Machine *m);
Ems *ems_new(Machine *m);                        // ems.c
void ems_free(Ems *e);
void ems_call(Machine *m);
void *bigmalloc(size_t n);
void bigfree(void *p, size_t n);
Dos *dos_new(Machine *m);
void dos_free(Dos *d);
void dos_call(Machine *m, int n);
bool dos_start(Machine *m, const char *program, const char *arguments);
