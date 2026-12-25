// Expanded memory, INT 67h, by the LIM 4.0 interface: 8 MB of its own in pages of 16 KB, four of which are seen at D000h. A page that is mapped is
// copied there and copied back when another takes its place, as real mode has no other way here: two microseconds.
#include "inside.h"

#define PAGE 16384
enum { PAGES = 512, HANDLES = 64, FRAME = 0xD0000 };
typedef struct { short handle, page; } Seen;                    // -1: nothing
struct Ems {
    uint8_t *all; short *pages[HANDLES]; int count[HANDLES]; bool used[HANDLES], taken[PAGES]; char name[HANDLES][8]; Seen seen[4], kept[HANDLES][4]; bool has_kept[HANDLES];
};
static int left(const Ems *e) { int n = 0; for (int i = 0; i < PAGES; i++) n += !e->taken[i]; return n; }
static uint8_t *page(Ems *e, int h, int p) { return e->all + e->pages[h][p] * PAGE; }
static void show(Machine *m, int slot, short h, short p) {
    Ems *e = m->ems; Seen *s = &e->seen[slot]; uint8_t *at_ = m->mem + FRAME + slot * PAGE;
    if (s->handle == h && s->page == p) return;
    if (s->handle >= 0 && e->used[s->handle] && s->page < e->count[s->handle]) memcpy(page(e, s->handle, s->page), at_, PAGE);
    // the same page in two places: the other is brought up to date first (what is then written to one is not seen in the other)
    if (h >= 0) { for (int i = 0; i < 4; i++) if (i != slot && e->seen[i].handle == h && e->seen[i].page == p) memcpy(page(e, h, p), m->mem + FRAME + i * PAGE, PAGE); memcpy(at_, page(e, h, p), PAGE); }
    s->handle = h; s->page = p;
}
static void settle(Machine *m) { Ems *e = m->ems; for (int i = 0; i < 4; i++) { Seen *s = &e->seen[i]; if (s->handle >= 0) memcpy(page(e, s->handle, s->page), m->mem + FRAME + i * PAGE, PAGE); } }
static void again(Machine *m) { Ems *e = m->ems; for (int i = 0; i < 4; i++) { Seen *s = &e->seen[i]; if (s->handle >= 0) memcpy(m->mem + FRAME + i * PAGE, page(e, s->handle, s->page), PAGE); } }
static int resize(Ems *e, int h, int n) {
    if (n - e->count[h] > left(e)) return n > PAGES ? 0x87 : 0x88;
    for (int i = n; i < e->count[h]; i++) e->taken[e->pages[h][i]] = false;
    e->pages[h] = realloc(e->pages[h], sizeof(short) * (size_t)(n ? n : 1));
    for (int i = e->count[h], q = 0; i < n; i++) { while (e->taken[q]) q++; e->taken[q] = true; e->pages[h][i] = (short)q; }
    e->count[h] = n; return 0;
}
static int map(Machine *m, int slot, unsigned p, unsigned h) {
    Ems *e = m->ems;
    if (h >= HANDLES || !e->used[h]) return 0x83;
    if (slot < 0 || slot > 3) return 0x8B;
    if (p == 0xFFFF) { show(m, slot, -1, -1); return 0; }
    if ((int)p >= e->count[h]) return 0x8A;
    show(m, slot, (short)h, (short)p); return 0;
}
static uint8_t *place(Machine *m, bool ems, unsigned h, unsigned off, unsigned seg, uint32_t done, uint32_t *run, int *bad) {
    Ems *e = m->ems;
    if (!ems) { *run = PAGE; return m->mem + ((seg * 16 + off + done) & 0xFFFFF); }
    uint32_t a = off + done, p = seg + a / PAGE;
    if (h >= HANDLES || !e->used[h]) { *bad = 0x83; return NULL; }
    if ((int)p >= e->count[h]) { *bad = 0x8A; return NULL; }
    *run = PAGE - a % PAGE; return page(e, (int)h, (int)p) + a % PAGE;
}
static int move(Machine *m, bool swap) {                         // 57h: any bytes from and to either kind of memory
    const uint8_t *t = at(m, m->r.seg[DS], r16(m, SI)); uint32_t n = get32(t), done = 0; int bad = 0; uint8_t buf[1024];
    if (n > 1u << 20) return 0x96;
    settle(m);
    while (done < n && !bad) {
        uint32_t r1, r2, k; uint8_t *a = place(m, t[4], get16(t + 5), get16(t + 7), get16(t + 9), done, &r1, &bad), *b = place(m, t[11], get16(t + 12), get16(t + 14), get16(t + 16), done, &r2, &bad);
        if (bad) break;
        k = n - done; if (k > r1) k = r1; if (k > r2) k = r2; if (k > sizeof buf) k = sizeof buf;
        memcpy(buf, a, k); if (swap) memcpy(a, b, k); memcpy(b, buf, k); done += k;
    }
    again(m); return bad;
}
void ems_call(Machine *m) {
    Ems *e = m->ems; unsigned f = hi(m, AX), al = lo(m, AX), h = r16(m, DX); int r = 0; bool good = h < HANDLES && e->used[h];
    switch (f) {
    case 0x40: break;
    case 0x41: set16(m, BX, FRAME >> 4); break;
    case 0x42: set16(m, BX, (unsigned)left(e)); set16(m, DX, PAGES); break;
    case 0x43: case 0x5A: {
        int k = 1, n = (int)r16(m, BX); while (k < HANDLES && e->used[k]) k++;
        if (k == HANDLES) { r = 0x85; break; } if (!n && f == 0x43) { r = 0x89; break; }
        e->count[k] = 0; e->pages[k] = NULL; if ((r = resize(e, k, n))) break;
        e->used[k] = true; e->has_kept[k] = false; memset(e->name[k], 0, 8); set16(m, DX, (unsigned)k); break; }
    case 0x44: r = map(m, (int)al, r16(m, BX), h); break;
    case 0x45: if (!good || !h) { r = 0x83; break; } for (int i = 0; i < 4; i++) if (e->seen[i].handle == (short)h) e->seen[i] = (Seen){-1, -1}; resize(e, (int)h, 0); free(e->pages[h]); e->pages[h] = NULL; e->used[h] = false; break;
    case 0x46: setlo(m, AX, 0x40); break;
    case 0x47: if (!good) r = 0x83; else if (e->has_kept[h]) r = 0x8D; else { memcpy(e->kept[h], e->seen, sizeof e->seen); e->has_kept[h] = true; } break;
    case 0x48: if (!good) r = 0x83; else if (!e->has_kept[h]) r = 0x8E; else { for (int i = 0; i < 4; i++) { Seen s = e->kept[h][i]; if (s.handle >= 0 && (!e->used[s.handle] || s.page >= e->count[s.handle])) s = (Seen){-1, -1}; show(m, i, s.handle, s.page); } e->has_kept[h] = false; } break;
    case 0x4B: { int n = 0; for (int i = 0; i < HANDLES; i++) n += e->used[i]; set16(m, BX, (unsigned)n); break; }
    case 0x4C: if (good) set16(m, BX, (unsigned)e->count[h]); else r = 0x83; break;
    case 0x4D: { uint8_t *o = at(m, m->r.seg[ES], r16(m, DI)); int n = 0; for (int i = 0; i < HANDLES; i++) if (e->used[i]) { put16(o + n * 4, (unsigned)i); put16(o + n * 4 + 2, (unsigned)e->count[i]); n++; } set16(m, BX, (unsigned)n); break; }
    case 0x4E: {                                                 // the whole map out, in, both, or how long it is
        uint8_t *o = at(m, m->r.seg[ES], r16(m, DI)); const uint8_t *in = at(m, m->r.seg[DS], r16(m, SI)); Seen was[4]; memcpy(was, e->seen, sizeof was);
        if (al == 3) { setlo(m, AX, sizeof was); break; } if (al > 3) { r = 0x8F; break; }
        Seen new_[4]; if (al) memcpy(new_, in, sizeof new_);
        if (al != 1) memcpy(o, was, sizeof was);
        if (al) for (int i = 0; i < 4; i++) { if (new_[i].handle >= 0 && (new_[i].handle >= HANDLES || !e->used[new_[i].handle] || new_[i].page < 0 || new_[i].page >= e->count[new_[i].handle])) { r = 0xA3; break; } show(m, i, new_[i].handle, new_[i].page); }
        break; }
    case 0x50: { const uint8_t *p = at(m, m->r.seg[DS], r16(m, SI)); if (al > 1) { r = 0x8F; break; } for (unsigned i = 0; i < r16(m, CX) && !r; i++, p += 4) { int s = (int)get16(p + 2); if (al) s = s >= FRAME >> 4 && !((s - (FRAME >> 4)) % (PAGE >> 4)) ? (s - (FRAME >> 4)) / (PAGE >> 4) : -1; r = map(m, s, get16(p), h); } break; }
    case 0x51: if (!good) { r = 0x83; break; } for (int i = 0; i < 4; i++) if (e->seen[i].handle == (short)h && e->seen[i].page >= (int)r16(m, BX)) e->seen[i] = (Seen){-1, -1}; r = resize(e, (int)h, (int)r16(m, BX)); set16(m, BX, (unsigned)e->count[h]); break;
    case 0x52: if (al == 0 || al == 2) setlo(m, AX, 0); else r = 0x91; break;
    case 0x53: if (!good) r = 0x83; else if (!al) memcpy(at(m, m->r.seg[ES], r16(m, DI)), e->name[h], 8); else memcpy(e->name[h], at(m, m->r.seg[DS], r16(m, SI)), 8); break;
    case 0x54:
        if (al == 0) { uint8_t *o = at(m, m->r.seg[ES], r16(m, DI)); unsigned n = 0; for (int i = 0; i < HANDLES; i++) if (e->used[i]) { put16(o, (unsigned)i); memcpy(o + 2, e->name[i], 8); o += 10; n++; } setlo(m, AX, n); }
        else if (al == 1) { const uint8_t *p = at(m, m->r.seg[DS], r16(m, SI)); int i = 0; while (i < HANDLES && (!e->used[i] || memcmp(e->name[i], p, 8))) i++; if (i == HANDLES) r = 0xA0; else set16(m, DX, (unsigned)i); }
        else set16(m, BX, HANDLES);
        break;
    case 0x57: if (al > 1) r = 0x8F; else r = move(m, al); break;
    case 0x58: if (!al) { uint8_t *o = at(m, m->r.seg[ES], r16(m, DI)); for (unsigned i = 0; i < 4; i++) { put16(o + i * 4, (FRAME >> 4) + i * (PAGE >> 4)); put16(o + i * 4 + 2, i); } } set16(m, CX, 4); break;
    case 0x59: if (al == 1) { set16(m, BX, (unsigned)left(e)); set16(m, DX, PAGES); } else { uint8_t *o = at(m, m->r.seg[ES], r16(m, DI)); put16(o, PAGE >> 4); put16(o + 2, 0); put16(o + 4, sizeof e->seen); put16(o + 6, 0); put16(o + 8, 0); } break;
    default: r = 0x84;                                           // and no VCPI (DEh)
    }
    sethi(m, AX, (unsigned)r);
}
Ems *ems_new(Machine *m) {
    static const uint8_t code[] = {0xE6, 0xF9, 0xCF};
    Ems *e = calloc(1, sizeof *e); e->all = bigmalloc((size_t)PAGES * PAGE); e->used[0] = true;
    for (int i = 0; i < 4; i++) e->seen[i] = (Seen){-1, -1};
    // programs know it by its driver's name, ten bytes into the interrupt's segment
    uint8_t *d = m->mem + 0xE1000; memset(d, 0, 64); put16(d, 0xFFFF); put16(d + 2, 0xFFFF); put16(d + 4, 0xC000); memcpy(d + 10, "EMMXXXX0", 8); memcpy(d + 32, code, sizeof code);
    put16(m->mem + 0x67 * 4, 32); put16(m->mem + 0x67 * 4 + 2, 0xE100);
    return e;
}
void ems_free(Ems *e) { if (!e) return; for (int i = 0; i < HANDLES; i++) free(e->pages[i]); bigfree(e->all, (size_t)PAGES * PAGE); free(e); }
