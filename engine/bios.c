// Our own BIOS: the stubs every interrupt starts at, the screen, keyboard, clock, memory size and mouse.
// Written from the documented interfaces of the IBM PC, VGA, VESA VBE 2.0 and the Microsoft mouse driver.
#include "inside.h"
#include <time.h>

extern const uint8_t vgafont16[256 * 16];          // tiny386's, public domain

// ---- the screen
typedef struct { uint8_t misc, seq[5], crtc[25], gc[9], attr[21]; } VgaMode;
static const VgaMode TEXT80 = { 0x67, {3, 0, 3, 0, 2},
    {0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0,0x4F,0x0D,0x0E,0,0,0,0,0x9C,0x8E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF},
    {0,0,0,0,0,0x10,0x0E,0,0xFF}, {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x0C,0,0x0F,8,0} };
static const VgaMode PLANAR480 = { 0xE3, {3, 1, 0x0F, 0, 6},
    {0x5F,0x4F,0x50,0x82,0x54,0x80,0x0B,0x3E,0,0x40,0,0,0,0,0,0,0xEA,0x8C,0xDF,0x28,0,0xE7,4,0xE3,0xFF},
    {0,0,0,0,0,0,5,0x0F,0xFF}, {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,1,0,0x0F,0,0} };
static const VgaMode BYTES200 = { 0x63, {3, 1, 0x0F, 0, 0x0E},
    {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0,0x41,0,0,0,0,0,0,0x9C,0x8E,0x8F,0x28,0x40,0x96,0xB9,0xA3,0xFF},
    {0,0,0,0,0,0x40,5,0x0F,0xFF}, {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x41,0,0x0F,0,0} };

static const VgaMode TEXT40 = { 0x67, {3, 8, 3, 0, 2},
    {0x2D,0x27,0x28,0x90,0x2B,0xA0,0xBF,0x1F,0,0x4F,0x0D,0x0E,0,0,0,0,0x9C,0x8E,0x8F,0x14,0x1F,0x96,0xB9,0xA3,0xFF},
    {0,0,0,0,0,0x10,0x0E,0,0xFF}, {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x0C,0,0x0F,8,0} };
static const VgaMode PLANAR320 = { 0x63, {3, 9, 0x0F, 0, 6},
    {0x2D,0x27,0x28,0x90,0x2B,0x80,0xBF,0x1F,0,0xC0,0,0,0,0,0,0,0x9C,0x8E,0x8F,0x14,0,0x96,0xB9,0xE3,0xFF},
    {0,0,0,0,0,0,5,0x0F,0xFF}, {0,1,2,3,4,5,6,7,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,1,0,0x0F,0,0} };
static const VgaMode PLANAR200 = { 0x63, {3, 1, 0x0F, 0, 6},
    {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0,0xC0,0,0,0,0,0,0,0x9C,0x8E,0x8F,0x28,0,0x96,0xB9,0xE3,0xFF},
    {0,0,0,0,0,0,5,0x0F,0xFF}, {0,1,2,3,4,5,6,7,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,1,0,0x0F,0,0} };
static const VgaMode PLANAR350 = { 0xA3, {3, 1, 0x0F, 0, 6},
    {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0,0x40,0,0,0,0,0,0,0x83,0x85,0x5D,0x28,0x0F,0x63,0xBA,0xE3,0xFF},
    {0,0,0,0,0,0,5,0x0F,0xFF}, {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,1,0,0x0F,0,0} };
static const VgaMode CGA320 = { 0x63, {3, 9, 3, 0, 2},
    {0x2D,0x27,0x28,0x90,0x2B,0x80,0xBF,0x1F,0,0xC1,0,0,0,0,0,0,0x9C,0x8E,0x8F,0x14,0,0x96,0xB9,0xA2,0xFF},
    {0,0,0,0,0,0x30,0x0F,0,0xFF}, {0,0x13,0x15,0x17,2,4,6,7,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,1,0,3,0,0} };
static const VgaMode CGA640 = { 0x63, {3, 1, 1, 0, 6},
    {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0,0xC1,0,0,0,0,0,0,0x9C,0x8E,0x8F,0x28,0,0x96,0xB9,0xC2,0xFF},
    {0,0,0,0,0,0,0x0D,0,0xFF}, {0,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,0x17,1,0,1,0,0} };
// number, tables, columns and rows of text, a character's height, and the picture's size
static const struct { int n; const VgaMode *v; int cols, rows, tall, w, h; } MODES[] = {
    {0, &TEXT40, 40, 25, 16, 320, 200}, {1, &TEXT40, 40, 25, 16, 320, 200}, {2, &TEXT80, 80, 25, 16, 640, 200}, {3, &TEXT80, 80, 25, 16, 640, 200}, {7, &TEXT80, 80, 25, 16, 640, 200},
    {4, &CGA320, 40, 25, 8, 320, 200}, {5, &CGA320, 40, 25, 8, 320, 200}, {6, &CGA640, 80, 25, 8, 640, 200}, {0x0D, &PLANAR320, 40, 25, 8, 320, 200},
    {0x0E, &PLANAR200, 80, 25, 8, 640, 200}, {0x0F, &PLANAR350, 80, 25, 14, 640, 350}, {0x10, &PLANAR350, 80, 25, 14, 640, 350}, {0x11, &PLANAR480, 80, 30, 16, 640, 480}, {0x12, &PLANAR480, 80, 30, 16, 640, 480},
    {0x13, &BYTES200, 40, 25, 8, 320, 200} };

static void vga(Machine *m, int port, int v) { vga_ioport_write(m->vga, (uint32_t)port, (uint32_t)v); }
static void pair(Machine *m, int port, int i, int v) { vga(m, port, i); vga(m, port + 1, v); }
static void vbe(Machine *m, int i, int v) { vbe_write(m->vga, 0, (uint32_t)i); vbe_write(m->vga, 1, (uint32_t)v); }
static void dac(Machine *m, int i, int r, int g, int b) { vga(m, 0x3C8, i); vga(m, 0x3C9, r); vga(m, 0x3C9, g); vga(m, 0x3C9, b); }

static void palette(Machine *m, bool bytes, bool lines200) {
    static const uint8_t ega16[16] = {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F};
    for (int i = 0; i < 64; i++)                            // the EGA's six bits: rgbRGB
        dac(m, i, (i >> 2 & 1) * 42 + (i >> 5 & 1) * 21, (i >> 1 & 1) * 42 + (i >> 4 & 1) * 21, (i & 1) * 42 + (i >> 3 & 1) * 21);
    if (lines200) for (int i = 0; i < 64; i++) {            // the CGA's sixteen: rgb and one bit that brightens all three
        int up = i >> 4 & 1 ? 21 : 0;
        dac(m, i, (i >> 2 & 1) * 42 + up, (i & 15) == 6 && !up ? 21 : (i >> 1 & 1) * 42 + up, (i & 1) * 42 + up);
    }
    if (!bytes) return;
    for (int i = 0; i < 16; i++) { int e = ega16[i]; dac(m, i, (e >> 2 & 1) * 42 + (e >> 5 & 1) * 21, (e >> 1 & 1) * 42 + (e >> 4 & 1) * 21, (e & 1) * 42 + (e >> 3 & 1) * 21); }
    static const uint8_t grey[16] = {0,5,8,11,14,17,20,24,28,32,36,40,45,50,56,63};
    for (int i = 0; i < 16; i++) dac(m, 16 + i, grey[i], grey[i], grey[i]);
    static const uint8_t top[3] = {63, 28, 16}, low[3][3] = {{0, 31, 45}, {0, 14, 20}, {0, 8, 11}};
    int n = 32;
    for (int v = 0; v < 3; v++) for (int s = 0; s < 3; s++) for (int h = 0; h < 24; h++) {     // 24 hues from blue
        int a = low[v][s], z = top[v], c[3], part = h % 4, up = a + (z - a) * part / 4, down = z - (z - a) * part / 4;
        switch (h / 4) {                                    // r, g, b
        case 0: c[0] = up; c[1] = a; c[2] = z; break;
        case 1: c[0] = z; c[1] = a; c[2] = down; break;
        case 2: c[0] = z; c[1] = up; c[2] = a; break;
        case 3: c[0] = down; c[1] = z; c[2] = a; break;
        case 4: c[0] = a; c[1] = z; c[2] = up; break;
        default: c[0] = a; c[1] = down; c[2] = z; break;
        }
        dac(m, n++, c[0], c[1], c[2]);
    }
    for (; n < 256; n++) dac(m, n, 0, 0, 0);
}
#define FONT8 0x9000                       // in the ROM segment, made at the start from the 16 lines
#define FONT14 0x9800
#define FONT8_PC 0xFA6E                    // the first 128 of 8 lines, where every PC has them: programs read them there without asking
#define OEM_NAME 0xF900
#define VBE_LIST 0xF910                    // the modes' numbers: in ROM, as on a card; a program may use its information block again while it reads them
#define STATE_LIST 0xF930                  // what INT 10h AH=1Bh points to
#define BANK_CALL 0xF940
static uint8_t glyph(int c, int y, int tall) {
    const uint8_t *f = vgafont16 + (c & 255) * 16;
    return tall == 8 ? f[y * 2] | f[y * 2 + 1] : tall == 14 ? f[y + 1] : f[y];
}
static void font(Machine *m, int tall) {                    // into plane 2, 32 bytes a character; the 8 lines are the 16 taken two by two
    pair(m, 0x3C4, 2, 4); pair(m, 0x3C4, 4, 6); pair(m, 0x3CE, 5, 0); pair(m, 0x3CE, 6, 4);
    for (int c = 0; c < 256; c++) for (int y = 0; y < 32; y++) vga_mem_write(m->vga, (uint32_t)(c * 32 + y), y < tall ? glyph(c, y, tall) : 0);
    pair(m, 0x3C4, 2, 3); pair(m, 0x3C4, 4, 2); pair(m, 0x3CE, 5, 0x10); pair(m, 0x3CE, 6, 0x0E);
}
static void cursor(Machine *m) {
    const uint8_t *b = m->mem + 0x450;
    int at = b[1] * m->cols + b[0];
    pair(m, 0x3D4, 0x0E, at >> 8); pair(m, 0x3D4, 0x0F, at & 255);
}
static uint32_t text_at(Machine *m, int x, int y) { return 0x18000u + (uint32_t)(y * m->cols + x) * 2; }
static bool set_mode(Machine *m, int mode) {
    bool keep = mode & 0x80; mode &= 0x7F;
    unsigned k = 0;
    while (k < sizeof MODES / sizeof *MODES && MODES[k].n != mode) k++;
    if (k == sizeof MODES / sizeof *MODES) { say(m, "video mode %02Xh is not there", mode); return false; }
    const VgaMode *v = MODES[k].v; bool letters = v == &TEXT80 || v == &TEXT40;
    vbe(m, 4, 0);
    m->vbe_mode = 0; m->mode = mode; m->cols = MODES[k].cols; m->rows = MODES[k].rows; m->tall = MODES[k].tall; m->wide = MODES[k].w; m->high = MODES[k].h;
    vga(m, 0x3C2, v->misc);
    for (int i = 0; i < 5; i++) pair(m, 0x3C4, i, v->seq[i]);
    pair(m, 0x3D4, 0x11, 0);
    for (int i = 0; i < 25; i++) pair(m, 0x3D4, i, v->crtc[i]);
    for (int i = 0; i < 9; i++) pair(m, 0x3CE, i, v->gc[i]);
    vga_ioport_read(m->vga, 0x3DA);
    for (int i = 0; i < 21; i++) { vga(m, 0x3C0, i); vga(m, 0x3C0, v->attr[i]); }
    vga(m, 0x3C0, 0x20); vga(m, 0x3C6, 0xFF);
    palette(m, v == &BYTES200, m->high == 200 && !letters && v != &BYTES200);
    if (!keep) memset(m->vram, 0, 256 * 1024);
    if (letters) { font(m, 16); if (!keep) for (uint32_t i = 0; i < 0x8000; i += 2) vga_mem_write16(m->vga, 0x18000 + i, 0x0720); }
    uint8_t *b = m->mem + 0x400;
    b[0x49] = (uint8_t)mode; put16(b + 0x4A, (unsigned)m->cols); put16(b + 0x4C, 0x1000); put16(b + 0x4E, 0);
    memset(b + 0x50, 0, 16); put16(b + 0x60, 0x0D0E); b[0x62] = 0; put16(b + 0x63, 0x3D4);
    b[0x84] = (uint8_t)(m->rows - 1); put16(b + 0x85, (unsigned)m->tall); b[0x87] = 0x60; b[0x88] = 9; b[0x89] = 0x11;
    if (letters) cursor(m);
    put16(m->mem + 0x43 * 4, m->tall == 8 ? FONT8 : m->tall == 14 ? FONT14 : 0x8000); put16(m->mem + 0x43 * 4 + 2, ROM_SEG);
    m->mouse.minx = m->mouse.miny = 0; m->mouse.maxx = 639; m->mouse.maxy = m->high - 1;
    return true;
}
static bool in_text(Machine *m) { return !m->vbe_mode && (m->mode <= 3 || m->mode == 7); }
// a dot of a picture mode; colour < 0 only reads
static int dot(Machine *m, int x, int y, int colour, bool mix) {
    if (x < 0 || y < 0 || x >= m->wide || y >= m->high) return 0;
    if (m->mode == 0x13) {
        uint32_t a = (uint32_t)(y * 320 + x); int was = vga_mem_read(m->vga, a);
        if (colour >= 0) vga_mem_write(m->vga, a, (uint8_t)(mix ? was ^ colour : colour));
        return was;
    }
    if (m->mode >= 4 && m->mode <= 6) {
        int bits = m->mode == 6 ? 1 : 2, per = 8 / bits, shift = 8 - bits - x % per * bits, mask = ((1 << bits) - 1) << shift;
        uint32_t a = 0x18000u + (uint32_t)((y & 1) * 0x2000 + y / 2 * 80 + x / per); int all = vga_mem_read(m->vga, a), was = (all & mask) >> shift;
        if (colour >= 0) vga_mem_write(m->vga, a, (uint8_t)((all & ~mask) | (((mix ? was ^ colour : colour) << shift) & mask)));
        return was;
    }
    uint8_t *p = m->vram + (y * (m->wide / 8) + x / 8) * 4, bit = (uint8_t)(0x80 >> (x & 7)); int was = 0;    // four planes side by side
    for (int k = 0; k < 4; k++) if (p[k] & bit) was |= 1 << k;
    if (colour >= 0) { int c = mix ? was ^ colour : colour; for (int k = 0; k < 4; k++) p[k] = c >> k & 1 ? p[k] | bit : p[k] & (uint8_t)~bit; }
    return was;
}
static void letter(Machine *m, int cx, int cy, int c, int colour) {
    if (m->vbe_mode) return;
    int paper = m->mode == 0x13 ? 0 : 0; bool mix = m->mode != 0x13 && colour & 0x80;
    // the letters are where vectors 43h and, for 128 and up in the CGA's modes, 1Fh point: a program may put its own there
    bool high = m->mode <= 6 && c >= 128; const uint8_t *v = m->mem + (high ? 0x1F : 0x43) * 4;
    for (int y = 0; y < m->tall; y++) { uint8_t row = *at(m, get16(v + 2), (get16(v) + (unsigned)((high ? c - 128 : c) * m->tall + y)) & 0xFFFF);
        for (int x = 0; x < 8; x++) if (row >> (7 - x) & 1) dot(m, cx * 8 + x, cy * m->tall + y, mix ? colour & 15 : colour & (m->mode == 0x13 ? 255 : 15), mix); else if (!mix) dot(m, cx * 8 + x, cy * m->tall + y, paper, false); }
}
static void scroll(Machine *m, int n, int attr, int x0, int y0, int x1, int y1) {       // n > 0 up, < 0 down, 0 clears
    if (x1 >= m->cols) x1 = m->cols - 1;
    if (y1 >= m->rows) y1 = m->rows - 1;
    int h = y1 - y0 + 1, by = n < 0 ? -n : n;
    if (!by || by > h) by = h;
    for (int i = 0; i < h; i++) {
        int y = n < 0 ? y1 - i : y0 + i, from = n < 0 ? y - by : y + by;
        for (int x = x0; x <= x1; x++)
            for (int k = 0; k < 2; k++)
                vga_mem_write(m->vga, text_at(m, x, y) + (uint32_t)k,
                    i < h - by ? vga_mem_read(m->vga, text_at(m, x, from) + (uint32_t)k) : k ? (uint8_t)attr : ' ');
    }
}
static void clear_dots(Machine *m, int n, int colour, int x0, int y0, int x1, int y1) {     // the picture modes' scroll, in cells
    int t = m->tall, top = y0 * t, h = (y1 - y0 + 1) * t, by = (n < 0 ? -n : n) * t;
    if (!by || by > h) by = h;
    for (int i = 0; i < h; i++) { int y = n < 0 ? top + h - 1 - i : top + i, from = n < 0 ? y - by : y + by;
        for (int x = x0 * 8; x < (x1 + 1) * 8; x++) dot(m, x, y, i < h - by ? dot(m, x, from, -1, false) : colour, false); }
}
static int ink = 7;
void bios_putc(Machine *m, int c) {
    uint8_t *b = m->mem + 0x450; bool text = in_text(m);
    if (m->vbe_mode) return;
    if (c == 7) return;
    if (c == 8) { if (b[0]) b[0]--; }
    else if (c == 13) b[0] = 0;
    else if (c == 10) b[1]++;
    else { if (text) vga_mem_write(m->vga, text_at(m, b[0], b[1]), (uint8_t)c); else letter(m, b[0], b[1], c, ink); if (++b[0] >= m->cols) { b[0] = 0; b[1]++; } }
    if (b[1] >= m->rows) { b[1] = (uint8_t)(m->rows - 1); if (text) scroll(m, 1, 7, 0, 0, m->cols - 1, m->rows - 1); else clear_dots(m, 1, 0, 0, 0, m->cols - 1, m->rows - 1); }
    if (text) cursor(m);
}

static const struct { int n, w, h, bpp; } VBE[] = {
    {0x100, 640, 400, 8}, {0x101, 640, 480, 8}, {0x103, 800, 600, 8},
    {0x110, 640, 480, 15}, {0x111, 640, 480, 16}, {0x112, 640, 480, 24}, {0x113, 800, 600, 15}, {0x114, 800, 600, 16}, {0x115, 800, 600, 24} };
static const int VBE_COUNT = sizeof VBE / sizeof *VBE;
static void vesa(Machine *m) {
    if (m->setup.no_vesa) return;                           // as a VGA's BIOS, which does not know the call: AL does not come back as 4Fh
    uint8_t *p = at(m, m->r.seg[ES], r16(m, DI));
    int k;
    unsigned ok = 0x004F;
    switch (lo(m, AX)) {
    case 0x00: {
        bool two = !memcmp(p, "VBE2", 4);
        memset(p, 0, two ? 512 : 256); memcpy(p, "VESA", 4); put16(p + 4, 0x200);
        put16(p + 6, OEM_NAME); put16(p + 8, ROM_SEG);
        put16(p + 14, VBE_LIST); put16(p + 16, ROM_SEG); put16(p + 18, m->vram_size >> 16);
        break; }
    case 0x01:
        for (k = 0; k < VBE_COUNT && VBE[k].n != (int)(r16(m, CX) & 0x1FF); k++) ;
        if (k == VBE_COUNT) { ok = 0x014F; break; }
        memset(p, 0, 256);
        put16(p, 0x9B); p[2] = 7; put16(p + 4, 64); put16(p + 6, 64); put16(p + 8, 0xA000);
        put16(p + 12, BANK_CALL); put16(p + 14, ROM_SEG);
        put16(p + 16, (unsigned)(VBE[k].w * ((VBE[k].bpp + 7) / 8))); put16(p + 18, (unsigned)VBE[k].w); put16(p + 20, (unsigned)VBE[k].h);
        p[22] = 8; p[23] = 16; p[24] = 1; p[25] = (uint8_t)VBE[k].bpp; p[26] = 1; p[27] = VBE[k].bpp == 8 ? 4 : 6; p[30] = 1;
        p[29] = (uint8_t)(m->vram_size / (uint32_t)(VBE[k].w * VBE[k].h * ((VBE[k].bpp + 7) / 8)) - 1);
        if (VBE[k].bpp > 8) { static const uint8_t c[3][8] = {{5,10,5,5,5,0,1,15},{5,11,6,5,5,0,0,0},{8,16,8,8,8,0,0,0}}; memcpy(p + 31, c[VBE[k].bpp == 15 ? 0 : VBE[k].bpp == 16 ? 1 : 2], 8); }
        put32(p + 40, LFB);
        break;
    case 0x02: {
        int want = (int)r16(m, BX);
        if ((want & 0x1FF) < 0x100) { if (!set_mode(m, (want & 0x7F) | (want >> 8 & 0x80))) ok = 0x014F; break; }
        for (k = 0; k < VBE_COUNT && VBE[k].n != (want & 0x1FF); k++) ;
        if (k == VBE_COUNT) { ok = 0x014F; break; }
        set_mode(m, 0x13);
        vbe(m, 4, 0); vbe(m, 1, VBE[k].w); vbe(m, 2, VBE[k].h); vbe(m, 3, VBE[k].bpp);
        vbe(m, 4, 1 | (want & 0x4000 ? 0x40 : 0) | (want & 0x8000 ? 0x80 : 0));
        m->vbe_mode = want & 0xC1FF; m->mouse.maxx = VBE[k].w - 1; m->mouse.maxy = VBE[k].h - 1; m->vbe_w = VBE[k].w; m->mouse_h = VBE[k].h;
        break; }
    case 0x03: set16(m, BX, (unsigned)(m->vbe_mode ? m->vbe_mode : m->mode)); break;
    case 0x04: {                                            // the state kept and put back: the mode, the BIOS's notes, the colours, the window and the start
        uint8_t *s = at(m, m->r.seg[ES], r16(m, BX)); static const int part[] = {5, 8, 9, 6};
        if (lo(m, DX) == 0) set16(m, BX, 14);               // in 64 bytes: 16 + 64 + 768 are used
        else if (lo(m, DX) == 1) {
            memcpy(s, "MDvs", 4); put16(s + 4, (unsigned)m->mode); put16(s + 6, (unsigned)m->vbe_mode); memcpy(s + 16, m->mem + 0x449, 64);
            for (int i = 0; i < 4; i++) { vbe_write(m->vga, 0, (uint32_t)part[i]); put16(s + 8 + i * 2, vbe_read(m->vga, 1)); }
            vga(m, 0x3C7, 0); for (int i = 0; i < 768; i++) s[80 + i] = (uint8_t)vga_ioport_read(m->vga, 0x3C9);
        } else if (lo(m, DX) == 2 && !memcmp(s, "MDvs", 4)) {
            unsigned v = get16(s + 6), bx = r16(m, BX);
            if (v) { set16(m, AX, 0x4F02); set16(m, BX, v | 0x8000); vesa(m); set16(m, BX, bx); m->vbe_mode = (int)v; vbe(m, 6, get16(s + 14)); for (int i = 0; i < 3; i++) vbe(m, part[i], get16(s + 8 + i * 2)); }
            else set_mode(m, (int)get16(s + 4) | 0x80);
            memcpy(m->mem + 0x449, s + 16, 64); if (in_text(m)) cursor(m);
            for (int i = 0; i < 256; i++) dac(m, i, s[80 + i * 3], s[81 + i * 3], s[82 + i * 3]);
        } else ok = 0x014F;
        break; }
    case 0x05:
        if (hi(m, BX) & 1) { vbe_write(m->vga, 0, 5); set16(m, DX, vbe_read(m->vga, 1)); } else vbe(m, 5, (int)r16(m, DX));
        break;
    case 0x06: {                                            // how long a line is in memory: longer than what is seen of it
        for (k = 0; k < VBE_COUNT && VBE[k].n != (m->vbe_mode & 0x1FF); k++) ;
        if (!m->vbe_mode || k == VBE_COUNT || lo(m, BX) > 3) { ok = 0x014F; break; }
        unsigned dot = (unsigned)(VBE[k].bpp + 7) / 8, most = m->vram_size / (unsigned)VBE[k].h / dot & ~7u, want = r16(m, CX);
        if (most > 4096) most = 4096;
        if (lo(m, BX) == 2) want = (want + dot - 1) / dot;
        if (lo(m, BX) == 0 || lo(m, BX) == 2) { want = (want + 7) & ~7u; if (want > most) { ok = 0x024F; break; } if (want < (unsigned)VBE[k].w) want = (unsigned)VBE[k].w; vbe(m, 6, (int)want); }
        vbe_write(m->vga, 0, 6); want = lo(m, BX) == 3 ? most : vbe_read(m->vga, 1);
        set16(m, BX, want * dot); set16(m, CX, want); set16(m, DX, m->vram_size / (want * dot));
        break; }
    case 0x07:
        if (lo(m, BX) & 1) { vbe_write(m->vga, 0, 8); set16(m, CX, vbe_read(m->vga, 1)); vbe_write(m->vga, 0, 9); set16(m, DX, vbe_read(m->vga, 1)); }
        else { vbe(m, 8, (int)r16(m, CX)); vbe(m, 9, (int)r16(m, DX)); }
        break;
    case 0x08: set16(m, BX, 0x0600); break;
    case 0x09:
        if (lo(m, BX) & 1) { ok = 0x014F; break; }
        for (unsigned i = 0; i < r16(m, CX); i++, p += 4) dac(m, (int)(r16(m, DX) + i) & 255, p[2], p[1], p[0]);
        break;
    default: ok = 0x014F;
    }
    set16(m, AX, ok);
}
static void video(Machine *m) {
    uint8_t *b = m->mem + 0x400, *cur = b + 0x50 + (hi(m, BX) & 7) * 2;
    switch (hi(m, AX)) {
    case 0x00: set_mode(m, (int)lo(m, AX)); break;
    case 0x01: put16(b + 0x60, r16(m, CX)); pair(m, 0x3D4, 10, (int)hi(m, CX)); pair(m, 0x3D4, 11, (int)lo(m, CX)); break;
    case 0x02: cur[0] = (uint8_t)lo(m, DX); cur[1] = (uint8_t)hi(m, DX); if (in_text(m)) cursor(m); break;
    case 0x03: set16(m, DX, get16(cur)); set16(m, CX, get16(b + 0x60)); break;
    case 0x05: break;
    case 0x06: case 0x07:
        if (in_text(m)) scroll(m, hi(m, AX) == 6 ? (int)lo(m, AX) : -(int)lo(m, AX), (int)hi(m, BX), (int)lo(m, CX), (int)hi(m, CX), (int)lo(m, DX), (int)hi(m, DX));
        else clear_dots(m, hi(m, AX) == 6 ? (int)lo(m, AX) : -(int)lo(m, AX), (int)hi(m, BX) & 15, (int)lo(m, CX), (int)hi(m, CX), (int)lo(m, DX), (int)hi(m, DX));
        break;
    case 0x08: set16(m, AX, in_text(m) ? vga_mem_read(m->vga, text_at(m, cur[0], cur[1])) | (unsigned)vga_mem_read(m->vga, text_at(m, cur[0], cur[1]) + 1) << 8 : 0x0720); break;
    case 0x09: case 0x0A:
        if (in_text(m)) for (unsigned i = 0; i < r16(m, CX) && text_at(m, cur[0], cur[1]) + i * 2 < 0x20000; i++) {
            vga_mem_write(m->vga, text_at(m, cur[0], cur[1]) + i * 2, (uint8_t)lo(m, AX));
            if (hi(m, AX) == 9) vga_mem_write(m->vga, text_at(m, cur[0], cur[1]) + i * 2 + 1, (uint8_t)lo(m, BX));
        } else for (unsigned i = 0; i < r16(m, CX) && cur[0] + i < (unsigned)m->cols; i++) letter(m, cur[0] + (int)i, cur[1], (int)lo(m, AX), (int)lo(m, BX));
        break;
    case 0x0B: {                                            // the CGA's palette and background, as a VGA's BIOS sets them: colours 1 to 3 through the attribute registers
        if (in_text(m) || m->mode > 6) break;
        unsigned v[4]; for (int i = 0; i < 4; i++) { vga_ioport_read(m->vga, 0x3DA); vga(m, 0x3C0, i); v[i] = vga_ioport_read(m->vga, 0x3C1); }
        if (hi(m, BX) == 0) { v[0] = (lo(m, BX) & 7) | (lo(m, BX) & 8) << 1; for (int i = 1; i < 4; i++) v[i] = (v[i] & 0x0F) | (lo(m, BX) & 0x10); }
        else for (unsigned i = 1; i < 4; i++) v[i] = (v[i] & 0x10) | (i * 2 + (lo(m, BX) & 1));
        for (int i = 0; i < 4; i++) { vga_ioport_read(m->vga, 0x3DA); vga(m, 0x3C0, i); vga(m, 0x3C0, (int)v[i]); }
        vga(m, 0x3C0, 0x20); break; }
    case 0x0C: if (!in_text(m) && !m->vbe_mode) dot(m, (int)r16(m, CX), (int)r16(m, DX), (int)lo(m, AX) & (m->mode == 0x13 ? 255 : 127), m->mode != 0x13 && lo(m, AX) & 0x80); break;
    case 0x0D: setlo(m, AX, in_text(m) || m->vbe_mode ? 0 : (unsigned)dot(m, (int)r16(m, CX), (int)r16(m, DX), -1, false)); break;
    case 0x0E: ink = lo(m, BX) ? (int)lo(m, BX) : 7; bios_putc(m, (int)lo(m, AX)); ink = 7; break;
    case 0x13: {                                            // a string, with or without its colours
        const uint8_t *p = at(m, m->r.seg[ES], r16(m, BP)); uint8_t *place = b + 0x50, was[2] = {place[0], place[1]}; int with = (int)lo(m, AX) & 2;
        place[0] = (uint8_t)lo(m, DX); place[1] = (uint8_t)hi(m, DX);
        for (unsigned i = 0; i < r16(m, CX); i++) { int c = *p++, a = with ? *p++ : (int)lo(m, BX);
            if (c != 7 && c != 8 && c != 10 && c != 13 && in_text(m)) vga_mem_write(m->vga, text_at(m, place[0], place[1]) + 1, (uint8_t)a);
            ink = a; bios_putc(m, c); }
        ink = 7;
        if (!(lo(m, AX) & 1)) { place[0] = was[0]; place[1] = was[1]; if (in_text(m)) cursor(m); }
        break; }
    case 0x0F: set16(m, AX, (unsigned)(m->mode | m->cols << 8)); sethi(m, BX, b[0x62]); break;
    case 0x10:
        switch (lo(m, AX)) {
        case 0x00: case 0x01: case 0x03:
            vga_ioport_read(m->vga, 0x3DA);
            if (lo(m, AX) == 3) { vga(m, 0x3C0, 0x10); vga(m, 0x3C0, lo(m, BX) ? 0x0C : 0x04); }
            else { vga(m, 0x3C0, lo(m, AX) ? 0x11 : (int)lo(m, BX) & 31); vga(m, 0x3C0, (int)hi(m, BX)); }
            vga(m, 0x3C0, 0x20); break;
        case 0x02: { const uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); vga_ioport_read(m->vga, 0x3DA);
            for (int i = 0; i < 17; i++) { vga(m, 0x3C0, i == 16 ? 0x11 : i); vga(m, 0x3C0, p[i]); } vga(m, 0x3C0, 0x20); break; }
        case 0x07: case 0x08: case 0x09: {                  // what is set now: one, the border, all and the border
            uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); int from = lo(m, AX) == 7 ? (int)lo(m, BX) & 31 : lo(m, AX) == 8 ? 0x11 : 0;
            for (int i = 0; i < (lo(m, AX) == 9 ? 17 : 1); i++) {
                vga_ioport_read(m->vga, 0x3DA); vga(m, 0x3C0, i == 16 ? 0x11 : from + i); unsigned v = vga_ioport_read(m->vga, 0x3C1);
                if (lo(m, AX) == 9) p[i] = (uint8_t)v; else sethi(m, BX, v);
            }
            vga_ioport_read(m->vga, 0x3DA); vga(m, 0x3C0, 0x20); break; }
        case 0x10: dac(m, (int)lo(m, BX), (int)hi(m, DX), (int)hi(m, CX), (int)lo(m, CX)); break;
        case 0x12: { const uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); for (unsigned i = 0; i < r16(m, CX); i++, p += 3) dac(m, (int)(r16(m, BX) + i) & 255, p[0], p[1], p[2]); break; }
        case 0x15: vga(m, 0x3C7, (int)lo(m, BX)); sethi(m, DX, vga_ioport_read(m->vga, 0x3C9)); sethi(m, CX, vga_ioport_read(m->vga, 0x3C9)); setlo(m, CX, vga_ioport_read(m->vga, 0x3C9)); break;
        case 0x17: { uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); vga(m, 0x3C7, (int)r16(m, BX)); for (unsigned i = 0; i < r16(m, CX) * 3; i++) p[i] = (uint8_t)vga_ioport_read(m->vga, 0x3C9); break; }
        }
        break;
    case 0x11:
        if (lo(m, AX) == 0x30) {                            // where the letters are: what INT 1Fh and 43h name, or the ROM's of 14, 8 and 16 lines
            unsigned which = hi(m, BX), v = which == 0 ? 0x1F : 0x43;
            if (which < 2) { set16(m, BP, get16(m->mem + v * 4)); m->r.seg[ES] = get16(m->mem + v * 4 + 2); }
            else { m->r.seg[ES] = ROM_SEG; set16(m, BP, which == 2 || which == 5 ? FONT14 : which == 3 ? FONT8 : which == 4 ? FONT8 + 1024 : 0x8000); }
            set16(m, CX, (unsigned)m->tall); setlo(m, DX, (unsigned)m->rows - 1); break; }
        if (!in_text(m)) break;
        {
            int tall = (lo(m, AX) & 15) == 2 ? 8 : (lo(m, AX) & 15) == 1 ? 14 : 16;
            if (!(lo(m, AX) & 15)) {                        // the program's own letters
                const uint8_t *p = at(m, m->r.seg[ES], r16(m, BP)); tall = (int)hi(m, BX) ? (int)hi(m, BX) : 16; if (tall > 32) tall = 32;
                pair(m, 0x3C4, 2, 4); pair(m, 0x3C4, 4, 6); pair(m, 0x3CE, 5, 0); pair(m, 0x3CE, 6, 4);
                for (unsigned c = 0; c < r16(m, CX); c++) for (int y = 0; y < 32; y++) vga_mem_write(m->vga, ((r16(m, DX) + c) & 255) * 32 + (uint32_t)y, y < tall ? *p++ : 0);
                pair(m, 0x3C4, 2, 3); pair(m, 0x3C4, 4, 2); pair(m, 0x3CE, 5, 0x10); pair(m, 0x3CE, 6, 0x0E);
            } else font(m, tall);
            if (lo(m, AX) & 0x10) {                         // and as many lines as then fit
                m->tall = tall; m->rows = 400 / tall;
                pair(m, 0x3D4, 9, 0x40 | (tall - 1)); pair(m, 0x3D4, 10, tall - 3); pair(m, 0x3D4, 11, tall - 2); pair(m, 0x3D4, 0x12, (m->rows * tall - 1) & 255);
                b[0x84] = (uint8_t)(m->rows - 1); put16(b + 0x85, (unsigned)tall);
            }
        }
        break;
    case 0x12: if (lo(m, BX) == 0x10) { set16(m, BX, 0x0003); set16(m, CX, 0x0009); } else if (lo(m, BX) >= 0x30) setlo(m, AX, 0x12); break;
    case 0x1A: if (!lo(m, AX)) { setlo(m, AX, 0x1A); set16(m, BX, 0x0008); } break;
    case 0x1B: {                                            // the state of the display, 64 bytes
        uint8_t *p = at(m, m->r.seg[ES], r16(m, DI)); if (r16(m, BX)) break;
        memset(p, 0, 64); put16(p, STATE_LIST); put16(p + 2, ROM_SEG); memcpy(p + 4, b + 0x49, 30); p[0x22] = (uint8_t)m->rows; put16(p + 0x23, (unsigned)m->tall);
        p[0x25] = 8; put16(p + 0x27, m->mode == 0x13 ? 256 : m->mode == 4 || m->mode == 5 ? 4 : m->mode == 6 || m->mode == 0x11 ? 2 : m->mode == 7 || m->mode == 0x0F ? 0 : 16);
        p[0x29] = in_text(m) || m->mode == 0x0D ? 8 : m->mode == 0x0E ? 4 : m->mode == 0x0F || m->mode == 0x10 ? 2 : 1;
        p[0x2A] = m->high == 350 ? 1 : m->high == 480 ? 3 : in_text(m) ? 2 : 0; p[0x31] = 3;                                         // and 256 KB
        setlo(m, AX, 0x1B); break; }
    case 0x4F: vesa(m); break;
    }
}

// ---- the keyboard
static const char PLAIN[] = "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char SHIFTED[] = "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
static void key_store(Machine *m, unsigned k) {
    uint8_t *b = m->mem + 0x400;
    unsigned tail = get16(b + 0x1C), next = tail + 2 >= 0x3E ? 0x1E : tail + 2;
    if (next == get16(b + 0x1A)) return;                    // full
    put16(b + tail, k); put16(b + 0x1C, next);
}
int bios_key(Machine *m, bool take) {
    uint8_t *b = m->mem + 0x400;
    unsigned head = get16(b + 0x1A);
    if (head == get16(b + 0x1C)) return -1;
    if (take) put16(b + 0x1A, head + 2 >= 0x3E ? 0x1E : head + 2);
    return get16(b + head);
}
static void key_irq(Machine *m) {                           // IRQ 1: set 1 scan codes, the controller translating
    uint8_t *b = m->mem + 0x400;
    int s = read_key_port(m), k = s & 0x7F;
    if (s == 0xE0 || s == 0xE1) { b[0x96] |= 2; return; }
    bool grey = b[0x96] & 2; b[0x96] &= (uint8_t)~2;
    int bit = k == 0x36 && !grey ? 1 : k == 0x2A && !grey ? 2 : k == 0x1D ? 4 : k == 0x38 ? 8 : 0;
    if (bit > 2) {                                          // Ctrl and Alt: which of the two is kept as well, the left ones at 0040:0018 and the right ones at 0040:0096, for INT 16h AH=12h
        uint8_t *side = b + (grey ? 0x96 : 0x18), its = (uint8_t)(bit >> 2 << (grey ? 2 : 0));
        if (s & 0x80) *side &= (uint8_t)~its; else *side |= its;
        if (((b[0x18] & 3) | ((b[0x96] >> 2) & 3)) & (bit >> 2)) b[0x17] |= (uint8_t)bit; else b[0x17] &= (uint8_t)~bit;
        return;
    }
    if (bit) { if (s & 0x80) b[0x17] &= (uint8_t)~bit; else b[0x17] |= (uint8_t)bit; return; }
    if (s & 0x80) return;
    if (k == 0x3A) { b[0x17] ^= 0x40; return; }
    if (k == 0x45) { b[0x17] ^= 0x20; return; }
    bool shift = b[0x17] & 3, ctrl = b[0x17] & 4, alt = b[0x17] & 8;
    if (k >= 0x3B && k <= 0x44) { key_store(m, (unsigned)(alt ? k + 0x2D : ctrl ? k + 0x23 : shift ? k + 0x19 : k) << 8); return; }
    if (k == 0x57 || k == 0x58) { key_store(m, (unsigned)(k - 0x57 + (alt ? 0x8B : ctrl ? 0x89 : shift ? 0x87 : 0x85)) << 8); return; }
    if (k >= 0x47 && k <= 0x53) {
        if (!grey && (b[0x17] >> 5 & 1) != shift) { key_store(m, (unsigned)k << 8 | (unsigned)"789-456+1230."[k - 0x47]); return; }
        static const uint8_t with_ctrl[13] = {0x77,0x8D,0x84,0x8E,0x73,0x8F,0x74,0x90,0x75,0x91,0x76,0x92,0x93};
        int c = k == 0x4A ? '-' : k == 0x4E ? '+' : grey ? 0xE0 : 0;
        key_store(m, (unsigned)(ctrl ? with_ctrl[k - 0x47] : k) << 8 | (unsigned)c);
        return;
    }
    if (k >= (int)sizeof PLAIN) return;
    int c = (uint8_t)(shift ? SHIFTED : PLAIN)[k];
    if (b[0x17] & 0x40 && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c ^= 32;
    if (alt) { key_store(m, (unsigned)(k >= 2 && k <= 13 ? k + 0x76 : k) << 8 | (k == 0x39 ? ' ' : 0)); return; }
    if (ctrl) { if ((c | 32) >= 'a' && (c | 32) <= 'z') c &= 31; else if (c >= '[' && c <= ']') c &= 31; else if (c == '\r') c = 10; else if (c == '\b') c = 127; else if (c != ' ' && c != 27) return; }
    if (k == 15 && shift) c = 0;
    key_store(m, (unsigned)k << 8 | (unsigned)c);
}

// ---- the mouse, INT 33h: the host gives places, not movement
// A program that puts the pointer back to one spot again and again (function 4) wants movement: it gets the way from there. For every other the pointer is
// where the finger is, wherever the program last put it.
enum { PUT_BACK = 8 };                                       // so many times to one spot, with no more moves than this in between
static int between(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
void bios_mouse_moved(Machine *m) {
    int w = m->mouse.maxx - m->mouse.minx + 1, h = m->mouse.maxy - m->mouse.miny + 1;
    int x = m->mouse.minx + m->mouse.x * w / 65536, y = m->mouse.miny + m->mouse.y * h / 65536;
    if (++m->mouse.moves > PUT_BACK) m->mouse.put = 0;
    if (m->mouse.put >= PUT_BACK) { x = between(m->mouse.putx + x - m->mouse.fromx, m->mouse.minx, m->mouse.maxx); y = between(m->mouse.puty + y - m->mouse.fromy, m->mouse.miny, m->mouse.maxy); }
    m->mouse.mx = x; m->mouse.my = y;
}
static void mouse_put(Machine *m, int x, int y) {
    int w = m->mouse.maxx - m->mouse.minx + 1, h = m->mouse.maxy - m->mouse.miny + 1;
    x = between(x, m->mouse.minx, m->mouse.maxx); y = between(y, m->mouse.miny, m->mouse.maxy);
    if (x != m->mouse.putx || y != m->mouse.puty) m->mouse.put = 0;
    if (m->mouse.put < PUT_BACK) m->mouse.put++;
    m->mouse.moves = 0; m->mouse.putx = x; m->mouse.puty = y;
    m->mouse.fromx = m->mouse.minx + m->mouse.x * w / 65536; m->mouse.fromy = m->mouse.miny + m->mouse.y * h / 65536;
    m->mouse.px += x - m->mouse.mx; m->mouse.py += y - m->mouse.my;                         // no movement for 0Bh
    m->mouse.mx = x; m->mouse.my = y;
}
static void mouse(Machine *m) {
    static const int step = 8;
    unsigned b = r16(m, BX) & 3; if (b > 2) b = 2;
    switch (r16(m, AX)) {
    case 0x00: case 0x21: set16(m, AX, 0xFFFF); set16(m, BX, 2); m->mouse.mask = m->mouse.pending = 0; m->mouse.put = 0; m->mouse.shown = 0; m->mouse.minx = m->mouse.miny = 0;
        m->mouse.maxx = 639; if (!m->vbe_mode) m->mouse.maxy = m->high - 1; bios_mouse_moved(m); break;
    case 0x01: m->mouse.shown++; break;
    case 0x02: m->mouse.shown--; break;
    case 0x03: set16(m, BX, (unsigned)m->mouse.buttons); set16(m, CX, (unsigned)m->mouse.mx); set16(m, DX, (unsigned)m->mouse.my); break;
    case 0x04: mouse_put(m, (int16_t)r16(m, CX), (int16_t)r16(m, DX)); break;
    case 0x05: set16(m, AX, (unsigned)m->mouse.buttons); set16(m, BX, (unsigned)m->mouse.press[b].n); set16(m, CX, (unsigned)m->mouse.press[b].x); set16(m, DX, (unsigned)m->mouse.press[b].y); m->mouse.press[b].n = 0; break;
    case 0x06: set16(m, AX, (unsigned)m->mouse.buttons); set16(m, BX, (unsigned)m->mouse.release[b].n); set16(m, CX, (unsigned)m->mouse.release[b].x); set16(m, DX, (unsigned)m->mouse.release[b].y); m->mouse.release[b].n = 0; break;
    case 0x07: m->mouse.minx = (int16_t)r16(m, CX); m->mouse.maxx = (int16_t)r16(m, DX); bios_mouse_moved(m); break;
    case 0x08: m->mouse.miny = (int16_t)r16(m, CX); m->mouse.maxy = (int16_t)r16(m, DX); bios_mouse_moved(m); break;
    case 0x0B: set16(m, CX, (unsigned)(m->mouse.mx - m->mouse.px)); set16(m, DX, (unsigned)(m->mouse.my - m->mouse.py)); m->mouse.px = m->mouse.mx; m->mouse.py = m->mouse.my; break;
    case 0x0C: case 0x14: {
        unsigned was = (unsigned)m->mouse.mask, off = m->mouse.handler, seg = m->mouse.handler_seg;
        m->mouse.mask = (int)r16(m, CX); m->mouse.handler = r16(m, DX); m->mouse.handler_seg = m->r.seg[ES]; m->mouse.pending = 0;
        if (r16(m, AX) == 0x14) { set16(m, CX, was); set16(m, DX, off); m->r.seg[ES] = seg; }
        break; }
    case 0x1B: set16(m, BX, step); set16(m, CX, step); set16(m, DX, 0); break;
    case 0x24: set16(m, BX, 0x0800); set16(m, CX, 0x0400); break;
    }
}

// ---- the rest
static unsigned bcd(int v) { return (unsigned)(v / 10 << 4 | v % 10); }
static void clock_(Machine *m) {
    uint8_t *b = m->mem + 0x46C;
    time_t now = time(NULL); struct tm t; localtime_r(&now, &t);
    flag(m, CF, false);
    switch (hi(m, AX)) {
    case 0x00: set16(m, DX, get16(b)); set16(m, CX, get16(b + 2)); setlo(m, AX, b[4]); b[4] = 0; break;
    case 0x01: put16(b, r16(m, DX)); put16(b + 2, r16(m, CX)); break;
    case 0x02: set16(m, CX, bcd(t.tm_hour) << 8 | bcd(t.tm_min)); set16(m, DX, bcd(t.tm_sec) << 8); break;
    case 0x04: set16(m, CX, bcd(t.tm_year / 100 + 19) << 8 | bcd(t.tm_year % 100)); set16(m, DX, bcd(t.tm_mon + 1) << 8 | bcd(t.tm_mday)); break;
    default: flag(m, CF, true);
    }
}
static void services(Machine *m) {
    unsigned ext = (m->mem_size >> 10) - 1024;
    flag(m, CF, false);
    switch (hi(m, AX)) {
    case 0x24: sethi(m, AX, 0); if (lo(m, AX) == 2) setlo(m, AX, 1); if (lo(m, AX) == 3) set16(m, BX, 3); return;       // A20: always open
    case 0x41: case 0x4F: break;
    case 0x86: sethi(m, AX, 0); return;                      // a wait: not kept
    case 0x87: {
        const uint8_t *g = at(m, m->r.seg[ES], r16(m, SI));
        uint32_t from = (get32(g + 0x12) & 0xFFFFFF) | (uint32_t)g[0x17] << 24, to = (get32(g + 0x1A) & 0xFFFFFF) | (uint32_t)g[0x1F] << 24, n = r16(m, CX) * 2;
        if (from + n <= m->mem_size && to + n <= m->mem_size) { memmove(m->mem + to, m->mem + from, n); sethi(m, AX, 0); return; }
        break; }
    case 0x88: for (int i = 0; i < 64; i++) if (m->xms[i].used) ext = 0;                 // whoever took it by XMS has it
        set16(m, AX, ext > 0xFFFF ? 0xFFFF : ext); return;
    case 0xE8:
        if (lo(m, AX) == 1) { set16(m, AX, ext > 15360 ? 15360 : ext); set16(m, CX, r16(m, AX)); set16(m, BX, ext > 15360 ? (ext - 15360) / 64 : 0); set16(m, DX, r16(m, BX)); return; }
        break;
    }
    sethi(m, AX, 0x86); flag(m, CF, true);
}
// ---- extended memory by handles, XMS 2.0 and 3.0: blocks of 1 KB from 1 MB + 64 KB up
#define XMS_FROM 0x110000u
static uint32_t xms_most(Machine *m, uint32_t *all, uint32_t want, uint32_t *place) {      // the largest gap; and the first that holds `want`
    uint32_t at_ = XMS_FROM, most = 0; *all = 0; if (place) *place = 0;
    for (;;) {
        uint32_t next = m->mem_size; int who = -1;
        for (int i = 0; i < 64; i++) if (m->xms[i].used && m->xms[i].size && m->xms[i].at >= at_ && m->xms[i].at < next) { next = m->xms[i].at; who = i; }
        uint32_t gap = next - at_; *all += gap; if (gap > most) most = gap;
        if (place && !*place && gap >= want) *place = at_;
        if (who < 0) return most;
        at_ = next + m->xms[who].size;
    }
}
void xms_call(Machine *m) {
    unsigned f = hi(m, AX), h = r16(m, DX) - 1, ok = 1, e = 0; uint32_t all, most, place; bool wide = f >= 0x80; bool good = h < 64 && m->xms[h].used;
    switch (f) {
    case 0x00: set16(m, AX, 0x0300); set16(m, BX, 0x0001); set16(m, DX, 0); return;
    case 0x01: case 0x02: ok = 0; e = 0x90; break;          // no high memory area
    case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: break;                         // A20: always open
    case 0x08: case 0x88: most = xms_most(m, &all, 0, NULL) >> 10; all >>= 10;
        if (wide) { m->r.gpr[AX] = most; m->r.gpr[DX] = all; m->r.gpr[CX] = m->mem_size - 1; } else { set16(m, AX, most > 65535 ? 65535 : most); set16(m, DX, all > 65535 ? 65535 : all); }
        setlo(m, BX, 0); return;
    case 0x09: case 0x89: {
        uint32_t want = (wide ? m->r.gpr[DX] : r16(m, DX)) << 10; for (h = 0; h < 64 && m->xms[h].used; h++) ;
        if (h == 64) { ok = 0; e = 0xA1; set16(m, DX, 0); break; }
        xms_most(m, &all, want, &place); if (!place) { ok = 0; e = 0xA0; set16(m, DX, 0); break; }
        m->xms[h].used = true; m->xms[h].at = place; m->xms[h].size = want; m->xms[h].locks = 0; set16(m, DX, h + 1); break; }
    case 0x0A: if (!good) { ok = 0; e = 0xA2; } else if (m->xms[h].locks) { ok = 0; e = 0xAB; } else m->xms[h].used = false; break;
    case 0x0B: {
        const uint8_t *p = at(m, m->r.seg[DS], r16(m, SI)); uint32_t n = get32(p), a[2]; ok = 1;
        for (int i = 0; i < 2 && ok; i++) { unsigned w = get16(p + 4 + i * 6), off = get16(p + 6 + i * 6), seg = get16(p + 8 + i * 6);
            if (!w) { a[i] = seg * 16 + off; if (a[i] + (uint64_t)n > XMS_FROM) { ok = 0; e = 0xA7; } }
            else if (w > 64 || !m->xms[w - 1].used) { ok = 0; e = i ? 0xA5 : 0xA3; }
            else { uint32_t o = seg << 16 | off; if ((uint64_t)o + n > m->xms[w - 1].size) { ok = 0; e = i ? 0xA6 : 0xA4; } a[i] = m->xms[w - 1].at + o; } }
        if (ok) memmove(m->mem + a[1], m->mem + a[0], n);
        break; }
    case 0x0C: if (!good) { ok = 0; e = 0xA2; break; } m->xms[h].locks++; set16(m, DX, m->xms[h].at >> 16); set16(m, BX, m->xms[h].at); set16(m, AX, 1); return;
    case 0x0D: if (!good) { ok = 0; e = 0xA2; } else if (!m->xms[h].locks) { ok = 0; e = 0xAA; } else m->xms[h].locks--; break;
    case 0x0E: case 0x8E: { if (!good) { ok = 0; e = 0xA2; break; } int left = 0; for (int i = 0; i < 64; i++) left += !m->xms[i].used;
        sethi(m, BX, (unsigned)m->xms[h].locks); if (wide) { set16(m, CX, (unsigned)left); m->r.gpr[DX] = m->xms[h].size >> 10; } else { setlo(m, BX, (unsigned)left); set16(m, DX, m->xms[h].size >> 10); } set16(m, AX, 1); return; }
    case 0x0F: case 0x8F: {
        uint32_t want = (wide ? m->r.gpr[BX] : r16(m, BX)) << 10; if (!good) { ok = 0; e = 0xA2; break; } if (m->xms[h].locks) { ok = 0; e = 0xAB; break; }
        if (want <= m->xms[h].size) { m->xms[h].size = want; break; }
        uint32_t from = m->xms[h].at, had = m->xms[h].size;
        m->xms[h].size = 0; xms_most(m, &all, want, &place); m->xms[h].size = had;
        if (!place) { ok = 0; e = 0xA0; break; } memmove(m->mem + place, m->mem + from, had); m->xms[h].at = place; m->xms[h].size = want; break; }
    case 0x10: case 0x11: case 0x12: ok = 0; e = 0xB1; set16(m, DX, 0); break;               // no upper memory
    default: ok = 0; e = 0x80;
    }
    set16(m, AX, ok); if (!ok) setlo(m, BX, e);
}
void bios_call(Machine *m, int n) {
    int k;
    switch (n) {
    case 0x08: { uint8_t *t = m->mem + 0x46C; uint32_t v = get32(t) + 1; if (v >= 0x1800B0) { v = 0; t[4]++; } put32(t, v); break; }
    case 0x09: key_irq(m); break;
    case 0x10: video(m); break;
    case 0x11: set16(m, AX, 0x0022); break;
    case 0x12: set16(m, AX, 639); break;
    case 0x13: sethi(m, AX, 1); flag(m, CF, true); break;
    case 0x14: set16(m, AX, 0x8000); break;                  // no serial port
    case 0x15: services(m); break;
    case 0x17: sethi(m, AX, 0x90); break;                    // a printer that is ready and prints nothing
    case 0x16:
        switch (hi(m, AX) & 0xEF) {
        case 0x00:
            if ((k = bios_key(m, true)) < 0) { m->wait = true; break; }
            set16(m, AX, hi(m, AX) == 0 && (k & 255) == 0xE0 ? (unsigned)k & 0xFF00 : (unsigned)k); break;
        case 0x01: if ((k = bios_key(m, false)) < 0) machine_look(m, true); flag(m, ZF, k < 0); if (k >= 0) set16(m, AX, hi(m, AX) == 1 && (k & 255) == 0xE0 ? (unsigned)k & 0xFF00 : (unsigned)k); break;
        case 0x02: if (hi(m, AX) == 0x12) sethi(m, AX, (m->mem[0x417] & 0x70u) | (m->mem[0x418] & 3u) | (m->mem[0x496] & 0x0Cu));
            setlo(m, AX, m->mem[0x417]); break;
        case 0x05: key_store(m, r16(m, CX)); setlo(m, AX, 0); break;
        }
        break;
    case 0x1A: clock_(m); break;
    case 0x2F:                                              // of the resident things, XMS answers
        if (r16(m, AX) == 0x4300) setlo(m, AX, 0x80);
        else if (r16(m, AX) == 0x4310) { m->r.seg[ES] = ROM_SEG; set16(m, BX, XMS_ENTRY); }
        break;
    case 0x74:                                              // the mouse moved: its handler is called by the stub, when there is one
        machine_irq(m, 12, 0);
        k = m->mouse.pending & m->mouse.mask; m->mouse.pending = 0;
        if (!k) { m->wait = true; break; }                  // carry: no call
        put16(at(m, ROM_SEG, MOUSE_TARGET), m->mouse.handler); put16(at(m, ROM_SEG, MOUSE_TARGET + 2), m->mouse.handler_seg);
        set16(m, AX, (unsigned)k); set16(m, BX, (unsigned)m->mouse.buttons); set16(m, CX, (unsigned)m->mouse.mx); set16(m, DX, (unsigned)m->mouse.my); set16(m, SI, (unsigned)m->mouse.mx * 8 & 0xFFFF); set16(m, DI, (unsigned)m->mouse.my * 8 & 0xFFFF);
        break;
    case 0x33: if (r16(m, AX) == 3) machine_look(m, true); mouse(m); break;
    case 0x00: {
        // Programs made with Turbo Pascal's Crt count how far they get in a clock tick and divide by 55; on any quick processor the answer does
        // not fit and they stop with error 200. They get the largest that does: their delays are then shorter than meant, no more.
        uint8_t *f = m->mem + m->frame, *i = at(m, get16(f + 2), get16(f));
        if (i[0] == 0xF7 && i[1] == 0xF1 && r16(m, CX) == 55 && r16(m, DX) >= 55) { set16(m, AX, 0xFFFF); set16(m, DX, 0); put16(f, get16(f) + 2u); break; }
        if (get32(at(m, ROM_SEG, DIVIDE_TARGET))) { m->wait = true; break; }                 // carry: the stub goes to the program's handler
        }
        say(m, "the program divided by zero"); m->divided = true; m->exit_code = 255; m->ended = true; break;
    case 0x06: say(m, "an instruction this processor does not know, at %04X:%04X (%02X %02X %02X %02X)", get16(m->mem + m->frame + 2), get16(m->mem + m->frame),
        at(m, get16(m->mem + m->frame + 2), get16(m->mem + m->frame))[0], at(m, get16(m->mem + m->frame + 2), get16(m->mem + m->frame) + 1u)[0], at(m, get16(m->mem + m->frame + 2), get16(m->mem + m->frame) + 2u)[0], at(m, get16(m->mem + m->frame + 2), get16(m->mem + m->frame) + 3u)[0]); m->crashed = true; m->exit_code = 255; m->ended = true; break;
    }
}

void bios_start(Machine *m) {
    static const uint8_t plain[] = { 0xE6, 0, 0x72, 0x01, 0xCF, 0xFB, 0xF4, 0xEB, 0xF7 };         // out; jc wait; iret; wait: sti; hlt; jmp out
    // the time and the keyboard: a PC's BIOS turns interrupts on in these, so a program that waits by asking again and again gets its ticks and keys
    // though it has them off itself. They come after the out: sti holds them for one instruction
    static const uint8_t open[] = { 0xFB, 0xE6, 0, 0x72, 0x01, 0xCF, 0xF4, 0xEB, 0xF7 };          // sti; out; jc wait; iret; wait: hlt; jmp sti
    static const uint8_t irq0[] = { 0xE6, 0, 0xCD, 0x1C, 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    static const uint8_t irq1[] = { 0xE6, 0, 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    static const uint8_t irq2[] = { 0x50, 0xB0, 0x20, 0xE6, 0xA0, 0xE6, 0x20, 0x58, 0xCF };
    // pusha, the segments, out; no call on carry; call far [cs:MOUSE_TARGET]; back, both controllers told
    static const uint8_t irq12[] = { 0x60, 0x1E, 0x06, 0xE6, 0, 0x72, 0x05, 0x2E, 0xFF, 0x1E, MOUSE_TARGET & 255, MOUSE_TARGET >> 8, 0xB0, 0x20, 0xE6, 0xA0, 0xE6, 0x20, 0x07, 0x1F, 0x61, 0xCF };
    static const uint8_t divide[] = { 0xE6, 0, 0x72, 0x01, 0xCF, 0x2E, 0xFF, 0x2E, DIVIDE_TARGET & 255, DIVIDE_TARGET >> 8 };       // out; jc on; iret; on: jmp far [cs:]
    static const uint8_t xms[] = { 0xEB, 0x03, 0x90, 0x90, 0x90, 0xE6, 0xF7, 0xCB };      // as every driver's begins, so that others can hook it
    static const uint8_t irq9[] = { 0x50, 0xB0, 0x20, 0xE6, 0xA0, 0x58, 0xCD, 0x0A, 0xCF };     // the first PC's IRQ 2: its handlers are at INT 0Ah still
    // a disk's sectors: there are none (AX 8002h, not ready). DOS comes back from these two with the flags still on the stack, for the program to take off
    static const uint8_t sectors[] = { 0xFB, 0xB8, 0x02, 0x80, 0xF9, 0xCB };                   // sti; mov ax,8002h; stc; retf
    uint8_t *rom = m->mem + ROM_SEG * 16;
    memcpy(rom + XMS_ENTRY, xms, sizeof xms);
    for (int n = 0; n < 256; n++) {
        uint8_t *s = rom + STUB(n);
        if (n == 0x08) memcpy(s, irq0, sizeof irq0);
        else if (n > 0x08 && n < 0x10) memcpy(s, n == 9 ? irq1 : irq1 + 2, n == 9 ? sizeof irq1 : sizeof irq1 - 2);
        else if (n == 0x71) memcpy(s, irq9, sizeof irq9);
        else if (n >= 0x70 && n < 0x78) memcpy(s, irq2, sizeof irq2);
        else if (n == 0x25 || n == 0x26) memcpy(s, sectors, sizeof sectors);
        else s[0] = 0xCF;
        for (int i = 0; i < TRAP_COUNT; i++) if (TRAPS[i][0] == n) {
            if (n == 0x74) { memcpy(s, irq12, sizeof irq12); s[4] = (uint8_t)TRAPS[i][1]; continue; }
            if (n == 0x67) continue;                        // in its own segment (ems.c)
            if (n == 0) { memcpy(s, divide, sizeof divide); s[1] = (uint8_t)TRAPS[i][1]; continue; }
            if (n == 0x1A || n == 0x16) { memcpy(s, open, sizeof open); s[2] = (uint8_t)TRAPS[i][1]; continue; }
            if (s[0] == 0xCF) memcpy(s, plain, sizeof plain);
            s[1] = (uint8_t)TRAPS[i][1];
        }
        // what nobody answers is as on a PC: one bare IRET for all, and nothing at all from 60h to 67h and from 78h up. DOS extenders look
        // there for interrupts that are free, and know them by their being the same.
        bool ours = s[0] != 0xCF, none = (n >= 0x60 && n < 0x68) || n >= 0x78;
        put16(m->mem + n * 4, none ? 0 : ours ? STUB(n) : STUB(0x1C)); put16(m->mem + n * 4 + 2, none ? 0 : ROM_SEG);
    }
    strcpy((char *)rom + OEM_NAME, "MIDIDOS");
    // the display card's own ROM: programs know a VGA by the three letters at its 1Eh. It does nothing (retf), and its bytes add up to 0
    uint8_t *card = m->mem + 0xC0000, sum = 0;
    card[0] = 0x55; card[1] = 0xAA; card[2] = 1; card[3] = 0xCB; strcpy((char *)card + 0x1E, "IBM compatible VGA, MIDIDOS");
    for (int i = 0; i < 511; i++) sum += card[i];
    card[511] = (uint8_t)-sum;
    // modes 0 to 7 and 0Dh to 13h; 200, 350 and 400 lines; letters, palettes and the rest a VGA can do
    static const uint8_t can[16] = {0xFF, 0xE0, 0x0F, 0, 0, 0, 0, 7, 2, 8, 0xFF, 0x0E, 0, 0, 0x3F, 0}; memcpy(rom + STATE_LIST, can, sizeof can);
    if (!m->setup.no_vesa) for (int k = 0; k <= VBE_COUNT; k++) put16(rom + VBE_LIST + k * 2, k < VBE_COUNT ? (unsigned)VBE[k].n : 0xFFFF);
    static const uint8_t bank[] = { 0x50, 0xB8, 0x05, 0x4F, 0xCD, 0x10, 0x58, 0xCB };     // the window function, called far
    memcpy(rom + BANK_CALL, bank, sizeof bank);
    memcpy(rom + 0x8000, vgafont16, 4096);
    for (int c = 0; c < 256; c++) { for (int y = 0; y < 8; y++) rom[FONT8 + c * 8 + y] = glyph(c, y, 8); for (int y = 0; y < 14; y++) rom[FONT14 + c * 14 + y] = glyph(c, y, 14); }
    memcpy(rom + FONT8_PC, rom + FONT8, 1024);
    put16(m->mem + 0x1F * 4, FONT8 + 1024); put16(m->mem + 0x1F * 4 + 2, ROM_SEG);
    memcpy(rom + 0xFFF5, "12/25/26", 8); rom[0xFFFE] = 0xFC;
    uint8_t *b = m->mem + 0x400;
    put16(b + 0x08, 0x378); put16(b + 0x10, 0x0022); put16(b + 0x13, 639);
    put16(b + 0x1A, 0x1E); put16(b + 0x1C, 0x1E); put16(b + 0x80, 0x1E); put16(b + 0x82, 0x3E); b[0x96] = 0x10;
    static const struct { int port, v; } pic[] = { {0x20,0x11},{0x21,8},{0x21,4},{0x21,1},{0x21,0xB8},{0xA0,0x11},{0xA1,0x70},{0xA1,2},{0xA1,1},{0xA1,0x8D} };
    for (unsigned i = 0; i < sizeof pic / sizeof *pic; i++) i8259_ioport_write(m->pic, (uint32_t)pic[i].port, (uint32_t)pic[i].v);
    i8254_ioport_write(m->pit, 0x43, 0x36); i8254_ioport_write(m->pit, 0x40, 0); i8254_ioport_write(m->pit, 0x40, 0);
    ps2_keyboard_set_translation(m->kbd, 1);                 // scan codes of set 1, as every DOS program expects
    set_mode(m, 3);
}
