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

static void vga(Machine *m, int port, int v) { vga_ioport_write(m->vga, (uint32_t)port, (uint32_t)v); }
static void pair(Machine *m, int port, int i, int v) { vga(m, port, i); vga(m, port + 1, v); }
static void vbe(Machine *m, int i, int v) { vbe_write(m->vga, 0, (uint32_t)i); vbe_write(m->vga, 1, (uint32_t)v); }
static void dac(Machine *m, int i, int r, int g, int b) { vga(m, 0x3C8, i); vga(m, 0x3C9, r); vga(m, 0x3C9, g); vga(m, 0x3C9, b); }

static void palette(Machine *m, bool bytes) {
    static const uint8_t ega16[16] = {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F};
    for (int i = 0; i < 64; i++)                            // the EGA's six bits: rgbRGB
        dac(m, i, (i >> 2 & 1) * 42 + (i >> 5 & 1) * 21, (i >> 1 & 1) * 42 + (i >> 4 & 1) * 21, (i & 1) * 42 + (i >> 3 & 1) * 21);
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
static void font(Machine *m) {                              // into plane 2, 32 bytes a character
    pair(m, 0x3C4, 2, 4); pair(m, 0x3C4, 4, 6); pair(m, 0x3CE, 5, 0); pair(m, 0x3CE, 6, 4);
    for (int c = 0; c < 256; c++) for (int y = 0; y < 16; y++) vga_mem_write(m->vga, (uint32_t)(c * 32 + y), vgafont16[c * 16 + y]);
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
    const VgaMode *v = mode <= 3 || mode == 7 ? &TEXT80 : mode == 0x12 || mode == 0x11 ? &PLANAR480 : mode == 0x13 ? &BYTES200 : NULL;
    if (!v) { say(m, "video mode %02Xh is not there", mode); return false; }
    vbe(m, 4, 0);
    m->vbe_mode = 0; m->mode = mode; m->cols = 80; m->rows = v == &PLANAR480 ? 30 : 25;
    vga(m, 0x3C2, v->misc);
    for (int i = 0; i < 5; i++) pair(m, 0x3C4, i, v->seq[i]);
    pair(m, 0x3D4, 0x11, 0);
    for (int i = 0; i < 25; i++) pair(m, 0x3D4, i, v->crtc[i]);
    for (int i = 0; i < 9; i++) pair(m, 0x3CE, i, v->gc[i]);
    vga_ioport_read(m->vga, 0x3DA);
    for (int i = 0; i < 21; i++) { vga(m, 0x3C0, i); vga(m, 0x3C0, v->attr[i]); }
    vga(m, 0x3C0, 0x20); vga(m, 0x3C6, 0xFF);
    palette(m, v == &BYTES200);
    if (!keep) memset(m->vram, 0, 256 * 1024);
    if (v == &TEXT80) { font(m); if (!keep) for (uint32_t i = 0; i < 0x8000; i += 2) vga_mem_write16(m->vga, 0x18000 + i, 0x0720); }
    uint8_t *b = m->mem + 0x400;
    b[0x49] = (uint8_t)mode; put16(b + 0x4A, (unsigned)m->cols); put16(b + 0x4C, 0x1000); put16(b + 0x4E, 0);
    memset(b + 0x50, 0, 16); put16(b + 0x60, 0x0D0E); b[0x62] = 0; put16(b + 0x63, 0x3D4);
    b[0x84] = (uint8_t)(m->rows - 1); put16(b + 0x85, 16); b[0x87] = 0x60; b[0x88] = 9; b[0x89] = 0x11;
    if (v == &TEXT80) cursor(m);
    m->mouse.minx = m->mouse.miny = 0; m->mouse.maxx = 639; m->mouse.maxy = v == &PLANAR480 ? 479 : 199;
    return true;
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
static bool in_text(Machine *m) { return !m->vbe_mode && (m->mode <= 3 || m->mode == 7); }
void bios_putc(Machine *m, int c) {
    uint8_t *b = m->mem + 0x450;
    if (!in_text(m)) return;                                // letters over a picture: not done
    if (c == 7) return;
    if (c == 8) { if (b[0]) b[0]--; }
    else if (c == 13) b[0] = 0;
    else if (c == 10) b[1]++;
    else { vga_mem_write(m->vga, text_at(m, b[0], b[1]), (uint8_t)c); if (++b[0] >= m->cols) { b[0] = 0; b[1]++; } }
    if (b[1] >= m->rows) { b[1] = (uint8_t)(m->rows - 1); scroll(m, 1, 7, 0, 0, m->cols - 1, m->rows - 1); }
    cursor(m);
}

static const struct { int n, w, h, bpp; } VBE[] = {
    {0x100, 640, 400, 8}, {0x101, 640, 480, 8}, {0x110, 640, 480, 15}, {0x111, 640, 480, 16}, {0x112, 640, 480, 24} };
static const int VBE_COUNT = sizeof VBE / sizeof *VBE;
static void vesa(Machine *m) {
    uint8_t *p = at(m, m->r.seg[ES], r16(m, DI));
    int k;
    unsigned ok = 0x004F;
    switch (lo(m, AX)) {
    case 0x00: {
        bool two = !memcmp(p, "VBE2", 4);
        memset(p, 0, two ? 512 : 256); memcpy(p, "VESA", 4); put16(p + 4, 0x200);
        put16(p + 6, 0xFE00); put16(p + 8, ROM_SEG);
        put16(p + 14, r16(m, DI) + 34); put16(p + 16, m->r.seg[ES]); put16(p + 18, m->vram_size >> 16);
        for (k = 0; k < VBE_COUNT; k++) put16(p + 34 + k * 2, (unsigned)VBE[k].n);
        put16(p + 34 + k * 2, 0xFFFF);
        break; }
    case 0x01:
        for (k = 0; k < VBE_COUNT && VBE[k].n != (int)(r16(m, CX) & 0x1FF); k++) ;
        if (k == VBE_COUNT) { ok = 0x014F; break; }
        memset(p, 0, 256);
        put16(p, 0x9B); p[2] = 7; put16(p + 4, 64); put16(p + 6, 64); put16(p + 8, 0xA000);
        put16(p + 12, 0xFE40); put16(p + 14, ROM_SEG);
        put16(p + 16, (unsigned)(VBE[k].w * ((VBE[k].bpp + 7) / 8))); put16(p + 18, (unsigned)VBE[k].w); put16(p + 20, (unsigned)VBE[k].h);
        p[22] = 8; p[23] = 16; p[24] = 1; p[25] = (uint8_t)VBE[k].bpp; p[26] = 1; p[27] = VBE[k].bpp == 8 ? 4 : 6; p[30] = 1;
        p[29] = (uint8_t)(m->vram_size / (uint32_t)(VBE[k].w * VBE[k].h * ((VBE[k].bpp + 7) / 8)) - 1);
        if (VBE[k].bpp > 8) { static const uint8_t c[3][8] = {{5,10,5,5,5,0,1,15},{5,11,6,5,5,0,0,0},{8,16,8,8,8,0,0,0}}; memcpy(p + 31, c[k - 2], 8); }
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
        m->vbe_mode = want & 0xC1FF; m->mouse.maxx = VBE[k].w - 1; m->mouse.maxy = VBE[k].h - 1; m->mouse_h = VBE[k].h;
        break; }
    case 0x03: set16(m, BX, (unsigned)(m->vbe_mode ? m->vbe_mode : m->mode)); break;
    case 0x05:
        if (hi(m, BX) & 1) { vbe_write(m->vga, 0, 5); set16(m, DX, vbe_read(m->vga, 1)); } else vbe(m, 5, (int)r16(m, DX));
        break;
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
        break;
    case 0x08: set16(m, AX, in_text(m) ? vga_mem_read(m->vga, text_at(m, cur[0], cur[1])) | (unsigned)vga_mem_read(m->vga, text_at(m, cur[0], cur[1]) + 1) << 8 : 0x0720); break;
    case 0x09: case 0x0A:
        if (in_text(m)) for (unsigned i = 0; i < r16(m, CX) && text_at(m, cur[0], cur[1]) + i * 2 < 0x20000; i++) {
            vga_mem_write(m->vga, text_at(m, cur[0], cur[1]) + i * 2, (uint8_t)lo(m, AX));
            if (hi(m, AX) == 9) vga_mem_write(m->vga, text_at(m, cur[0], cur[1]) + i * 2 + 1, (uint8_t)lo(m, BX));
        }
        break;
    case 0x0B: break;
    case 0x0E: bios_putc(m, (int)lo(m, AX)); break;
    case 0x0F: set16(m, AX, (unsigned)(m->mode | m->cols << 8)); sethi(m, BX, b[0x62]); break;
    case 0x10:
        switch (lo(m, AX)) {
        case 0x00: case 0x01: case 0x03:
            vga_ioport_read(m->vga, 0x3DA);
            if (lo(m, AX) == 3) { vga(m, 0x3C0, 0x10); vga(m, 0x3C0, lo(m, BX) ? 0x0C : 0x04); }
            else { vga(m, 0x3C0, lo(m, AX) ? 0x11 : (int)lo(m, BX) & 31); vga(m, 0x3C0, (int)hi(m, BX)); }
            vga(m, 0x3C0, 0x20); break;
        case 0x02: { const uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); vga_ioport_read(m->vga, 0x3DA);
            for (int i = 0; i < 17; i++) { vga(m, 0x3C0, i); vga(m, 0x3C0, p[i]); } vga(m, 0x3C0, 0x20); break; }
        case 0x10: dac(m, (int)lo(m, BX), (int)hi(m, DX), (int)hi(m, CX), (int)lo(m, CX)); break;
        case 0x12: { const uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); for (unsigned i = 0; i < r16(m, CX); i++, p += 3) dac(m, (int)(r16(m, BX) + i) & 255, p[0], p[1], p[2]); break; }
        case 0x15: vga(m, 0x3C7, (int)lo(m, BX)); sethi(m, DX, vga_ioport_read(m->vga, 0x3C9)); sethi(m, CX, vga_ioport_read(m->vga, 0x3C9)); setlo(m, CX, vga_ioport_read(m->vga, 0x3C9)); break;
        case 0x17: { uint8_t *p = at(m, m->r.seg[ES], r16(m, DX)); vga(m, 0x3C7, (int)r16(m, BX)); for (unsigned i = 0; i < r16(m, CX) * 3; i++) p[i] = (uint8_t)vga_ioport_read(m->vga, 0x3C9); break; }
        }
        break;
    case 0x11: if (lo(m, AX) == 0x30) { m->r.seg[ES] = ROM_SEG; set16(m, BP, 0x8000); set16(m, CX, 16); setlo(m, DX, (unsigned)m->rows - 1); } else if (in_text(m)) font(m); break;
    case 0x12: if (lo(m, BX) == 0x10) { set16(m, BX, 0x0003); set16(m, CX, 0x0009); } else if (lo(m, BX) >= 0x30) setlo(m, AX, 0x12); break;
    case 0x1A: if (!lo(m, AX)) { setlo(m, AX, 0x1A); set16(m, BX, 0x0008); } break;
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
void bios_mouse_moved(Machine *m) {
    int w = m->mouse.maxx - m->mouse.minx + 1, h = m->mouse.maxy - m->mouse.miny + 1;
    m->mouse.mx = m->mouse.minx + m->mouse.x * w / 65536; m->mouse.my = m->mouse.miny + m->mouse.y * h / 65536;
}
static void mouse(Machine *m) {
    static const int step = 8;
    unsigned b = r16(m, BX) & 3; if (b > 2) b = 2;
    switch (r16(m, AX)) {
    case 0x00: case 0x21: set16(m, AX, 0xFFFF); set16(m, BX, 2); m->mouse.shown = 0; m->mouse.minx = m->mouse.miny = 0;
        m->mouse.maxx = 639; if (!m->vbe_mode) m->mouse.maxy = m->mode == 0x12 ? 479 : 199; bios_mouse_moved(m); break;
    case 0x01: m->mouse.shown++; break;
    case 0x02: m->mouse.shown--; break;
    case 0x03: set16(m, BX, (unsigned)m->mouse.buttons); set16(m, CX, (unsigned)m->mouse.mx); set16(m, DX, (unsigned)m->mouse.my); break;
    case 0x04: break;
    case 0x05: set16(m, AX, (unsigned)m->mouse.buttons); set16(m, BX, (unsigned)m->mouse.press[b].n); set16(m, CX, (unsigned)m->mouse.press[b].x); set16(m, DX, (unsigned)m->mouse.press[b].y); m->mouse.press[b].n = 0; break;
    case 0x06: set16(m, AX, (unsigned)m->mouse.buttons); set16(m, BX, (unsigned)m->mouse.release[b].n); set16(m, CX, (unsigned)m->mouse.release[b].x); set16(m, DX, (unsigned)m->mouse.release[b].y); m->mouse.release[b].n = 0; break;
    case 0x07: m->mouse.minx = (int16_t)r16(m, CX); m->mouse.maxx = (int16_t)r16(m, DX); bios_mouse_moved(m); break;
    case 0x08: m->mouse.miny = (int16_t)r16(m, CX); m->mouse.maxy = (int16_t)r16(m, DX); bios_mouse_moved(m); break;
    case 0x0B: { static int px, py; set16(m, CX, (unsigned)(m->mouse.mx - px)); set16(m, DX, (unsigned)(m->mouse.my - py)); px = m->mouse.mx; py = m->mouse.my; break; }
    case 0x0C: case 0x14: if (r16(m, CX)) say(m, "a mouse handler was asked for: not done"); break;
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
    case 0x88: set16(m, AX, ext > 0xFFFF ? 0xFFFF : ext); return;
    case 0xE8:
        if (lo(m, AX) == 1) { set16(m, AX, ext > 15360 ? 15360 : ext); set16(m, CX, r16(m, AX)); set16(m, BX, ext > 15360 ? (ext - 15360) / 64 : 0); set16(m, DX, r16(m, BX)); return; }
        break;
    }
    sethi(m, AX, 0x86); flag(m, CF, true);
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
        case 0x01: if ((k = bios_key(m, false)) < 0) machine_look(m); flag(m, ZF, k < 0); if (k >= 0) set16(m, AX, hi(m, AX) == 1 && (k & 255) == 0xE0 ? (unsigned)k & 0xFF00 : (unsigned)k); break;
        case 0x02: setlo(m, AX, m->mem[0x417]); break;
        case 0x05: key_store(m, r16(m, CX)); setlo(m, AX, 0); break;
        }
        break;
    case 0x1A: clock_(m); break;
    case 0x2F: break;                                       // nothing resident answers
    case 0x33: if (r16(m, AX) == 3) machine_look(m); mouse(m); break;
    case 0x00: say(m, "the program divided by zero"); m->exit_code = 255; m->ended = true; break;
    case 0x06: say(m, "an instruction this processor does not know, at %04X:%04X", get16(m->mem + m->frame + 2), get16(m->mem + m->frame)); m->exit_code = 255; m->ended = true; break;
    }
}

void bios_start(Machine *m) {
    static const uint8_t plain[] = { 0xE6, 0, 0x72, 0x01, 0xCF, 0xFB, 0xF4, 0xEB, 0xF7 };         // out; jc wait; iret; wait: sti; hlt; jmp out
    static const uint8_t irq0[] = { 0xE6, 0, 0xCD, 0x1C, 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    static const uint8_t irq1[] = { 0xE6, 0, 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    static const uint8_t irq2[] = { 0x50, 0xB0, 0x20, 0xE6, 0xA0, 0xE6, 0x20, 0x58, 0xCF };
    uint8_t *rom = m->mem + ROM_SEG * 16;
    for (int n = 0; n < 256; n++) {
        uint8_t *s = rom + STUB(n);
        if (n == 0x08) memcpy(s, irq0, sizeof irq0);
        else if (n > 0x08 && n < 0x10) memcpy(s, n == 9 ? irq1 : irq1 + 2, n == 9 ? sizeof irq1 : sizeof irq1 - 2);
        else if (n >= 0x70 && n < 0x78) memcpy(s, irq2, sizeof irq2);
        else s[0] = 0xCF;
        for (int i = 0; i < TRAP_COUNT; i++) if (TRAPS[i][0] == n) { if (s[0] == 0xCF) memcpy(s, plain, sizeof plain); s[1] = TRAPS[i][1]; }
        put16(m->mem + n * 4, STUB(n)); put16(m->mem + n * 4 + 2, ROM_SEG);
    }
    strcpy((char *)rom + 0xFE00, "MIDIDOS");
    static const uint8_t bank[] = { 0x50, 0xB8, 0x05, 0x4F, 0xCD, 0x10, 0x58, 0xCB };     // the window function, called far
    memcpy(rom + 0xFE40, bank, sizeof bank);
    memcpy(rom + 0x8000, vgafont16, 4096);
    memcpy(rom + 0xFFF5, "12/25/26", 8); rom[0xFFFE] = 0xFC;
    put16(m->mem + 0x43 * 4, 0x8000); put16(m->mem + 0x43 * 4 + 2, ROM_SEG);
    uint8_t *b = m->mem + 0x400;
    put16(b + 0x08, 0x378); put16(b + 0x10, 0x0022); put16(b + 0x13, 639);
    put16(b + 0x1A, 0x1E); put16(b + 0x1C, 0x1E); put16(b + 0x80, 0x1E); put16(b + 0x82, 0x3E); b[0x96] = 0x10;
    static const struct { int port, v; } pic[] = { {0x20,0x11},{0x21,8},{0x21,4},{0x21,1},{0x21,0xB8},{0xA0,0x11},{0xA1,0x70},{0xA1,2},{0xA1,1},{0xA1,0x9D} };
    for (unsigned i = 0; i < sizeof pic / sizeof *pic; i++) i8259_ioport_write(m->pic, (uint32_t)pic[i].port, (uint32_t)pic[i].v);
    i8254_ioport_write(m->pit, 0x43, 0x36); i8254_ioport_write(m->pit, 0x40, 0); i8254_ioport_write(m->pit, 0x40, 0);
    ps2_keyboard_set_translation(m->kbd, 1);                 // scan codes of set 1, as every DOS program expects
    set_mode(m, 3);
}
