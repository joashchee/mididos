// SPDX-License-Identifier: GPL-2.0-or-later
// The archives of the DOS days (unpack.h). Written from their published descriptions.
#include "unpack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp437.h"
typedef const uint8_t *Bytes;
enum { ZIP, LHA, ARJ, ARC, ZOO, MOST = 20000 };
typedef struct { char *name; int method, flags; uint32_t size, packed, crc, stamp; size_t at; bool locked; } Item;
struct Unpack { Bytes d; size_t n; int kind; bool runs; Item *items; int count; };
static const char damaged[] = "The archive is damaged.", unknown[] = "It is packed in a way that is not known here.", locked[] = "It has a password.";
static uint32_t g16(Bytes p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t g32(Bytes p) { return g16(p) | g16(p + 2) << 16; }
static uint32_t crc(Bytes p, size_t n, bool wide) {         // CRC-32, or the CRC-16 of ARC, LHA and ZOO
    uint32_t t[256], c = wide ? ~0u : 0;
    for (uint32_t i = 0; i < 256; i++) { t[i] = i; for (int k = 0; k < 8; k++) t[i] = t[i] >> 1 ^ (t[i] & 1 ? wide ? 0xEDB88320u : 0xA001u : 0); }
    while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255];
    return wide ? ~c : c;
}

// ---- bits in, bytes out
typedef struct { Bytes p; size_t n, at; bool high, over; } Bits;                // at: in bits; high: a byte's highest first; over: more was asked for than there is
static unsigned bit(Bits *b) {
    if (b->at >> 3 >= b->n) { b->over = true; return 0; }
    unsigned k = b->at & 7, v = b->p[b->at >> 3] >> (b->high ? 7 - k : k) & 1; b->at++; return v;
}
static unsigned bits(Bits *b, int n) { unsigned v = 0; for (int i = 0; i < n; i++) v = b->high ? v << 1 | bit(b) : v | bit(b) << i; return v; }
typedef struct { uint8_t *p; size_t n, most; bool full, runs, mark; uint8_t last; } Out;       // full: more came than fits; runs: 90h and a count repeat a byte (ARC)
static void put1(Out *o, uint8_t v) { if (o->n < o->most) o->p[o->n++] = v; else o->full = true; }
static void put(Out *o, uint8_t v) {
    if (!o->runs) { put1(o, v); return; }
    if (o->mark) { o->mark = false; if (!v) put1(o, o->last = 0x90); else while (--v && !o->full) put1(o, o->last); }
    else if (v == 0x90) o->mark = true; else put1(o, o->last = v);
}
static bool again(Out *o, size_t back, int n, int before) {                    // before: what lies ahead of the first byte; -1: nothing may be asked of it
    if (back > o->n && before < 0) return false;
    while (n-- && o->n < o->most) { o->p[o->n] = back > o->n ? (uint8_t)before : o->p[o->n - back]; o->n++; }
    return true;                                            // a match may run past the end: only what belongs there is kept
}
typedef struct { uint16_t of[17], symbol[512]; int only; } Codes;               // of: how many of each length; only: one symbol without a bit, or -1
static bool codes(Codes *c, const uint8_t *length, int n) {
    uint16_t at[17] = {0}; int left = 1; memset(c->of, 0, sizeof c->of); c->only = -1;
    for (int i = 0; i < n; i++) { if (length[i] > 16) return false; c->of[length[i]]++; }
    c->of[0] = 0;
    for (int l = 1; l <= 16; l++) { left = left * 2 - c->of[l]; if (left < 0) return false; if (l < 16) at[l + 1] = at[l] + c->of[l]; }
    for (int i = 0; i < n; i++) if (length[i]) c->symbol[at[length[i]]++] = (uint16_t)i;
    return true;
}
static int next(Bits *b, const Codes *c, unsigned turned) {                     // turned: 1 when the codes are written upside down
    if (c->only >= 0) return c->only;
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 16; l++) {
        code |= (int)(bit(b) ^ turned);
        if (code - first < c->of[l]) return c->symbol[index + code - first];
        index += c->of[l]; first = (first + c->of[l]) << 1; code <<= 1;
    }
    b->over = true; return 0;
}

// ---- ZIP
static bool inflate(Bits *b, Out *o) {
    static const uint16_t length[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258},
        far[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    for (bool last = false; !last;) {
        last = bit(b); unsigned kind = bits(b, 2); uint8_t l[320] = {0}; Codes a, d; int n = 288, m = 30;
        if (kind == 0) {
            b->at = (b->at + 7) & ~(size_t)7; unsigned k = bits(b, 16); if (bits(b, 16) != (~k & 0xFFFF) || b->over) return false;
            while (k-- && !b->over && !o->full) put(o, (uint8_t)bits(b, 8));
            if (b->over || o->full) return false;
            continue;
        }
        if (kind == 3) return false;
        if (kind == 1) { memset(l, 8, 144); memset(l + 144, 9, 112); memset(l + 256, 7, 24); memset(l + 280, 8, 8); memset(l + 288, 5, 30); }
        else {
            n = (int)bits(b, 5) + 257; m = (int)bits(b, 5) + 1; int k = (int)bits(b, 4) + 4; if (n > 286 || m > 30) return false;
            for (int i = 0; i < k; i++) l[order[i]] = (uint8_t)bits(b, 3);
            if (!codes(&a, l, 19)) return false;
            memset(l, 0, sizeof l);
            for (int i = 0; i < n + m;) {
                int s = next(b, &a, 0), c = 1; uint8_t v = (uint8_t)s; if (b->over) return false;
                if (s == 16) { if (!i) return false; v = l[i - 1]; c = 3 + (int)bits(b, 2); } else if (s > 16) { v = 0; c = s == 17 ? 3 + (int)bits(b, 3) : 11 + (int)bits(b, 7); }
                if (i + c > n + m) return false;
                while (c--) l[i++] = v;
            }
        }
        if (!codes(&a, l, n) || !codes(&d, l + n, m)) return false;
        for (int s; (s = next(b, &a, 0)) != 256;) {
            if (b->over || o->full || s > 285) return false;
            if (s < 256) { put(o, (uint8_t)s); continue; }
            s -= 257; int len = length[s] + (int)bits(b, s < 8 || s == 28 ? 0 : (s - 4) / 4), t = next(b, &d, 0); if (t > 29) return false;
            if (!again(o, far[t] + bits(b, t < 4 ? 0 : (t - 2) / 2), len, -1)) return false;
        }
    }
    return !b->over;
}
static bool tree(Bits *b, Codes *c, int n) {                // imploding's: runs of lengths
    uint8_t l[256]; int at = 0;
    for (int k = (int)bits(b, 8) + 1; k--;) { int v = (int)bits(b, 4) + 1, r = (int)bits(b, 4) + 1; if (at + r > n) return false; while (r--) l[at++] = (uint8_t)v; }
    return at == n && codes(c, l, n);
}
static bool explode(Bits *b, Out *o, int flags) {
    Codes lit, len, dist; int low = flags & 2 ? 7 : 6; bool three = flags & 4;
    if ((three && !tree(b, &lit, 256)) || !tree(b, &len, 64) || !tree(b, &dist, 64)) return false;
    while (o->n < o->most && !b->over) {
        if (bit(b)) { put(o, (uint8_t)(three ? next(b, &lit, 1) : (int)bits(b, 8))); continue; }
        size_t back = bits(b, low); back |= (size_t)next(b, &dist, 1) << low;
        int n = next(b, &len, 1); if (n == 63) n += (int)bits(b, 8);
        again(o, back + 1, n + (three ? 3 : 2), 0);
    }
    return !b->over;
}
static bool unshrink(Bits *b, Out *o) {
    enum { NONE = 0xFFFF }; uint16_t up[8192]; uint8_t v[8192], s[8193]; int width = 9, freed = 256, was = -1; uint8_t first = 0;
    for (int i = 0; i < 8192; i++) { up[i] = NONE; v[i] = (uint8_t)i; }
    while (o->n < o->most) {
        int c = (int)bits(b, width); if (b->over) return false;
        if (c == 256) {
            c = (int)bits(b, width);
            if (c == 1) { if (++width > 13) return false; }
            else if (c == 2) {                              // the codes no other builds on are free again
                bool has[8192] = {false};
                for (int i = 257; i < 8192; i++) if (up[i] != NONE) has[up[i]] = true;
                for (int i = 257; i < 8192; i++) if (!has[i]) up[i] = NONE;
                freed = 256;
            } else return false;
            continue;
        }
        if (was < 0) { if (c > 255) return false; put(o, first = (uint8_t)c); was = c; continue; }
        int n = 0, k = c;
        if (k > 256 && up[k] == NONE) { s[n++] = first; k = was; }
        while (k > 256) { if (n >= 8192 || up[k] == NONE) return false; s[n++] = v[k]; k = up[k]; }
        s[n++] = first = (uint8_t)k;
        while (n) put(o, s[--n]);
        while (++freed < 8192 && up[freed] != NONE) {}
        if (freed < 8192) { up[freed] = (uint16_t)was; v[freed] = first; } else freed = 8191;
        was = c;
    }
    return true;
}

// ---- LHA and ARJ
static bool lengths(Bits *b, Codes *c, int most, int width, int gap) {
    uint8_t l[32] = {0}; int n = (int)bits(b, width), i = 0;
    if (!n) { c->only = (int)bits(b, width); return c->only < most; }
    if (n > most) return false;
    while (i < n) {
        int v = (int)bits(b, 3); if (v == 7) while (bit(b)) if (++v > 16) return false;
        l[i++] = (uint8_t)v;
        if (i == gap) for (int k = (int)bits(b, 2); k-- && i < n;) l[i++] = 0;
    }
    return codes(c, l, most);
}
static bool blocks(Bits *b, Out *o, int most, int width) {  // lh4 to lh7 and ARJ 1 to 3: most, width: of the distances' codes
    Codes c, p, t; int left = 0;
    while (o->n < o->most) {
        if (!left) {
            uint8_t l[510] = {0}; left = (int)bits(b, 16); if (!left) left = 65536;
            if (!lengths(b, &t, 19, 5, 3)) return false;
            int n = (int)bits(b, 9), i = 0; if (n > 510) return false;
            if (!n) { c.only = (int)bits(b, 9); if (c.only >= 510) return false; }
            else {
                while (i < n) {
                    int v = next(b, &t, 0); if (b->over) return false;
                    if (v > 2) l[i++] = (uint8_t)(v - 2); else i += v == 0 ? 1 : v == 1 ? 3 + (int)bits(b, 4) : 20 + (int)bits(b, 9);
                }
                if (i > 510 || !codes(&c, l, 510)) return false;
            }
            if (!lengths(b, &p, most, width, -1)) return false;
        }
        left--; int s = next(b, &c, 0); if (b->over) return false;
        if (s < 256) { put(o, (uint8_t)s); continue; }
        int d = next(b, &p, 0); size_t back = d < 2 ? (size_t)d : ((size_t)1 << (d - 1)) + bits(b, d - 1);
        if (b->over) return false;
        again(o, back + 1, s - 253, ' ');
    }
    return true;
}
enum { LEAVES = 314, NODES = LEAVES * 2 - 1, ROOT = NODES - 1 };
typedef struct { unsigned count[NODES + 1]; int up[NODES + LEAVES], down[NODES]; } Growing;      // lh1's code, which changes with each symbol
static void evenly(Growing *g) {                            // the counts halved, and the tree made anew
    int j = 0;
    for (int i = 0; i < NODES; i++) if (g->down[i] >= NODES) { g->count[j] = (g->count[i] + 1) / 2; g->down[j++] = g->down[i]; }
    for (int i = 0; j < NODES; i += 2, j++) {
        unsigned f = g->count[i] + g->count[i + 1]; int k = j; while (k && f < g->count[k - 1]) k--;
        memmove(g->count + k + 1, g->count + k, (size_t)(j - k) * sizeof *g->count); memmove(g->down + k + 1, g->down + k, (size_t)(j - k) * sizeof *g->down);
        g->count[k] = f; g->down[k] = i;
    }
    for (int i = 0; i < NODES; i++) { int k = g->down[i]; g->up[k] = i; if (k < NODES) g->up[k + 1] = i; }
}
static bool lh1(Bits *b, Out *o) {
    Growing *g = calloc(1, sizeof *g); Codes p; uint8_t l[64]; bool good = g != NULL;
    for (int i = 0; i < 64; i++) l[i] = i < 1 ? 3 : i < 4 ? 4 : i < 12 ? 5 : i < 24 ? 6 : i < 48 ? 7 : 8;
    codes(&p, l, 64);
    if (g) {
        for (int i = 0; i < LEAVES; i++) { g->count[i] = 1; g->down[i] = i + NODES; g->up[i + NODES] = i; }
        for (int i = 0, j = LEAVES; j < NODES; i += 2, j++) { g->count[j] = g->count[i] + g->count[i + 1]; g->down[j] = i; g->up[i] = g->up[i + 1] = j; }
        g->count[NODES] = 0xFFFFFFFF; g->up[ROOT] = 0;
    }
    while (good && o->n < o->most) {
        int c = g->down[ROOT]; while (c < NODES) c = g->down[c + (int)bit(b)];
        if (b->over) { good = false; break; }
        if (g->count[ROOT] == 0x8000) { evenly(g); g->up[ROOT] = 0; }
        for (int n = g->up[c]; ; n = g->up[n]) {
            unsigned k = ++g->count[n];
            if (k > g->count[n + 1]) {
                int m = n + 1; while (k > g->count[m + 1]) m++;
                g->count[n] = g->count[m]; g->count[m] = k;
                int x = g->down[n], y = g->down[m]; g->up[x] = m; if (x < NODES) g->up[x + 1] = m;
                g->down[m] = x; g->up[y] = n; if (y < NODES) g->up[y + 1] = n;
                g->down[n] = y; n = m;
            }
            if (n == ROOT) break;
        }
        c -= NODES;
        if (c < 256) { put(o, (uint8_t)c); continue; }
        size_t back = (size_t)next(b, &p, 0) << 6; back |= bits(b, 6);
        if (b->over) good = false; else again(o, back + 1, c - 253, ' ');
    }
    free(g); return good;
}
static unsigned stepped(Bits *b, int from, int to) { unsigned plus = 0; int w = from; while (w < to && bit(b)) plus += 1u << w++; return plus + (w ? bits(b, w) : 0); }
static bool fastest(Bits *b, Out *o) {                      // ARJ 4
    while (o->n < o->most) {
        unsigned n = stepped(b, 0, 7); if (!n) put(o, (uint8_t)bits(b, 8)); else { unsigned back = stepped(b, 9, 13); again(o, back + 1, (int)n + 2, 0); }
        if (b->over) return false;
    }
    return true;
}

// ---- ARC and ZOO
static bool lzw(Bits *b, Out *o, int most, int from, bool groups) {             // from: the first free code, after 256, which begins anew, and ZOO's 257, the end. groups: codes come by eights
    static const int SIZE = 1 << 13; uint16_t up[1 << 13]; uint8_t v[1 << 13], s[(1 << 13) + 1]; int width = 9, free_ = from, was = -1; uint8_t first = 0; size_t group = b->at;
    while (o->n < o->most && !o->full) {
        if (b->at + (size_t)width > b->n * 8) break;        // the end of what there is; the size and the checksum tell whether it is all
        int c = (int)bits(b, width); bool wide = false;
        if (c == 256) { free_ = from; was = -1; wide = true; }
        else if (from > 257 && c == 257) break;
        else {
            if (was < 0) { if (c > 255) return false; put(o, first = (uint8_t)c); was = c; continue; }
            int n = 0, k = c; if (k > free_ || (k == free_ && free_ >= 1 << most)) return false;
            if (k == free_) { s[n++] = first; k = was; }
            while (k > 255) { if (k < from || n >= SIZE) return false; s[n++] = v[k]; k = up[k]; }
            s[n++] = first = (uint8_t)k; while (n) put(o, s[--n]);
            if (free_ < 1 << most) { up[free_] = (uint16_t)was; v[free_++] = first; }
            was = c;
        }
        if (wide || (free_ >= 1 << width && width < most)) {
            size_t eight = (size_t)width * 8, used = (b->at - group) % eight; if (groups && used) b->at += eight - used;
            group = b->at; width = wide ? 9 : width + 1;
        }
    }
    return true;
}
static bool unsqueeze(Bits *b, Out *o) {
    int n = (int)bits(b, 16), at = 0; size_t nodes = b->at / 8; if (n > 512 || nodes + (size_t)n * 4 > b->n) return false;
    b->at += (size_t)n * 32;
    while (n && o->n < o->most) {
        int16_t c = (int16_t)g16(b->p + nodes + (size_t)at * 4 + bit(b) * 2); if (b->over) return false;
        if (c < 0) { int v = -c - 1; if (v > 255) break; put(o, (uint8_t)v); at = 0; } else if (c >= n) return false; else at = c;
    }
    return true;
}

// ---- the files in one
static bool utf8(const char *s) {                           // well made, and with more than ASCII in it
    bool more = false;
    for (Bytes p = (Bytes)s; *p;) { int n = *p < 0x80 ? 0 : *p >> 5 == 6 && *p > 0xC1 ? 1 : *p >> 4 == 14 ? 2 : *p >> 3 == 30 ? 3 : -1; if (n < 0) return false; more |= n > 0; for (p++; n--; p++) if (*p >> 6 != 2) return false; }
    return more;
}
// Folders by /, no drive, nothing above. 0: not to be unpacked; -1: no name a file may have
static int clean(const char *raw, size_t n, char out[1024]) {
    char s[256], *o = out; if (n > 255) return -1;
    memcpy(s, raw, n); s[n] = 0; bool wide = utf8(s); char *p = s; if (p[0] && p[1] == ':') p += 2;
    while (*p) {
        while (*p == '/' || *p == '\\') p++;
        size_t k = strcspn(p, "/\\"); if (!k) break;
        if (k == 1 && *p == '.') { p += k; continue; }
        if (k == 2 && p[0] == '.' && p[1] == '.') return -1;
        if ((k == 8 && !memcmp(p, "__MACOSX", 8)) || (k == 9 && !memcmp(p, ".DS_Store", 9))) return 0;
        if (o != out) *o++ = '/';
        for (; k--; p++) {
            unsigned c = (uint8_t)*p; if (c < 32 || c == 127 || strchr("<>:\"|?*", (int)c)) return -1;
            if (c < 128 || wide) *o++ = (char)c;
            else { c = cp437[c - 128]; if (c < 0x800) *o++ = (char)(0xC0 | c >> 6); else { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); } *o++ = (char)(0x80 | (c & 63)); }
        }
    }
    *o = 0; return o != out;
}
static const char *add(Unpack *u, const char *raw, size_t n, Item it) {
    char name[1024]; int k = clean(raw, n, name);
    if (k < 0) return "It holds a file whose name is not allowed.";
    if (!k) return NULL;
    if (it.at > u->n || it.packed > u->n - it.at) return damaged;
    if (u->count == MOST) return "It holds too many files.";
    if (!(u->count & 255)) { Item *more = realloc(u->items, (size_t)(u->count + 256) * sizeof it); if (!more) return "There is not enough memory."; u->items = more; }
    it.name = strdup(name); u->items[u->count++] = it; return NULL;
}
static const char *zip(Unpack *u) {
    Bytes d = u->d; size_t n = u->n, end; if (n < 22) return damaged;
    for (end = n - 22; g32(d + end) != 0x06054B50; end--) if (!end || end + 65557 < n) return damaged;
    size_t dir = g32(d + end + 12), from = g32(d + end + 16), many = g16(d + end + 10); if (g16(d + end + 4)) return "It is one part of several.";
    if (dir + from > end) return damaged;
    size_t base = end - dir - from, at = base + from;       // what stands before it: a program that unpacks it
    for (; many--;) {
        if (at + 46 > end || g32(d + at) != 0x02014B50) return damaged;
        size_t name = g16(d + at + 28), rest = name + g16(d + at + 30) + g16(d + at + 32), local = base + g32(d + at + 42); if (at + 46 + rest > end || local + 30 > n || g32(d + local) != 0x04034B50) return damaged;
        Item it = { .method = (int)g16(d + at + 10), .flags = (int)g16(d + at + 8), .packed = g32(d + at + 20), .size = g32(d + at + 24), .crc = g32(d + at + 16), .stamp = g32(d + at + 12), .at = local + 30 + g16(d + local + 26) + g16(d + local + 28) };
        it.locked = it.flags & 1;
        if (name && d[at + 45 + name] != '/' && d[at + 45 + name] != '\\') { const char *why = add(u, (const char *)d + at + 46, name, it); if (why) return why; }
        at += 46 + rest;
    }
    return NULL;
}
static const char *lha(Unpack *u, size_t at) {
    Bytes d = u->d; size_t n = u->n;
    while (at < n && d[at]) {
        if (at + 26 > n || d[at + 2] != '-' || d[at + 6] != '-') return u->count ? NULL : damaged;     // something else after the last: some hold that
        int level = d[at + 20]; size_t head, body, more; char name[512]; size_t file = 0, folder = 0; char dir[256];
        Item it = { .method = d[at + 5] | d[at + 4] << 8, .packed = g32(d + at + 7), .size = g32(d + at + 11), .stamp = g32(d + at + 15) };
        if (level < 2) {
            head = d[at] + 2u; size_t k = d[at + 21]; uint8_t sum = 0; if (at + head > n || 24 + k > head) return damaged;
            for (size_t i = 2; i < head; i++) sum += d[at + i];
            if (sum != d[at + 1]) return damaged;
            memcpy(name, d + at + 22, k); file = k; it.crc = g16(d + at + 22 + k); body = at + head; more = level ? g16(d + body - 2) : 0;
        } else if (level == 2) { head = g16(d + at); it.crc = g16(d + at + 21); it.stamp = 0; body = at + 26; more = g16(d + at + 24); if (at + head > n || head < 26) return damaged; }
        else return unknown;
        while (more) {                                      // further headers: each ends with the next one's size
            if (more < 3 || body + more > n) return damaged;
            size_t k = more - 3; Bytes p = d + body + 1; if (d[body] <= 2 && k > 255) return damaged;
            if (d[body] == 1) { memcpy(name, p, k); file = k; } else if (d[body] == 2) { for (size_t i = 0; i < k; i++) dir[i] = p[i] == 0xFF ? '/' : (char)p[i]; folder = k; }
            if (level == 1) { if (it.packed < more) return damaged; it.packed -= (uint32_t)more; }
            body += more; more = g16(d + body - 2);
        }
        if (level == 2) body = at + head;
        if (folder) { if (folder + file > 254) return damaged; memmove(name + folder + 1, name, file); memcpy(name, dir, folder); name[folder] = '/'; file += folder + 1; }
        it.at = body; if (body + it.packed > n) return damaged;
        if (memcmp(d + at + 2, "-lhd-", 5)) { const char *why = add(u, name, file, it); if (why) return why; }
        at = body + it.packed;
    }
    return NULL;
}
static const char *arj(Unpack *u, size_t at) {
    Bytes d = u->d; size_t n = u->n;
    for (bool main = true;; main = false) {
        if (at + 4 > n || d[at] != 0x60 || d[at + 1] != 0xEA) return damaged;
        size_t k = g16(d + at + 2); if (!k) return NULL;
        Bytes h = d + at + 4; if (k > 2600 || k < 30 || at + k + 10 > n || crc(h, k, true) != g32(h + k) || h[0] >= k) return damaged;
        at += k + 8; size_t name = strnlen((const char *)h + h[0], k - h[0]);
        for (size_t more; (more = g16(d + at)); at += more + 6) if (at + more + 8 > n) return damaged;
        at += 2; if (main) { if (h[6] != 2) return damaged; continue; }
        if (h[4] & 12) return "It is one part of several.";
        Item it = { .method = h[5], .locked = h[4] & 1, .packed = g32(h + 12), .size = g32(h + 16), .crc = g32(h + 20), .stamp = g32(h + 8), .at = at };
        if (it.packed > n - at) return damaged;
        if (h[6] < 2) { const char *why = add(u, (const char *)h + h[0], name, it); if (why) return why; }
        at += it.packed;
    }
}
static const char *arc(Unpack *u, size_t at) {
    Bytes d = u->d; size_t n = u->n;
    for (;;) {
        if (at + 2 > n || d[at] != 0x1A) return u->count && at >= n ? NULL : damaged;
        int method = d[at + 1]; if (!method) return NULL;
        size_t head = method == 1 ? 25 : 29; if (at + head > n) return damaged;
        Item it = { .method = method, .packed = g32(d + at + 15), .crc = g16(d + at + 23), .stamp = g16(d + at + 19) << 16 | g16(d + at + 21), .at = at + head };
        it.size = method == 1 ? it.packed : g32(d + at + 25); if (it.packed > n - it.at) return damaged;
        size_t name = strnlen((const char *)d + at + 2, 13); if (!name || name > 12) return damaged;
        const char *why = add(u, (const char *)d + at + 2, name, it); if (why) return why;
        at = it.at + it.packed;
    }
}
static const char *zoo(Unpack *u) {
    Bytes d = u->d; size_t n = u->n, at = g32(d + 24), was = 0;
    for (;;) {
        if (at <= was || at + 51 > n || g32(d + at) != 0xFDC4A7DC) return damaged;     // forwards only, so it ends
        size_t then = g32(d + at + 6); if (!then) return NULL;
        Item it = { .method = d[at + 5], .at = g32(d + at + 10), .stamp = g16(d + at + 14) << 16 | g16(d + at + 16), .crc = g16(d + at + 18), .size = g32(d + at + 20), .packed = g32(d + at + 24) };
        char name[512]; size_t k = strnlen((const char *)d + at + 38, 13), dir = 0; memcpy(name, d + at + 38, k);
        if (d[at + 4] == 2 && at + 58 <= n) {               // a long name and a folder
            size_t a = d[at + 56], b = d[at + 57]; if (at + 58 + a + b > n || a + b > 254) return damaged;
            if (b) { dir = strnlen((const char *)d + at + 58 + a, b); }
            if (a) k = strnlen((const char *)d + at + 58, a);
            size_t j = dir; if (dir) { memcpy(name, d + at + 58 + a, dir); name[j++] = '/'; }
            memcpy(name + j, a ? d + at + 58 : d + at + 38, k); k += j;
        }
        if (!d[at + 30]) { const char *why = add(u, name, k, it); if (why) return why; }
        was = at; at = then;
    }
}

static void none(Unpack *u) { for (int i = 0; i < u->count; i++) free(u->items[i].name); free(u->items); u->items = NULL; u->count = 0; }
static const char *listed(Unpack *u, int kind, size_t at) {
    none(u); u->kind = kind;
    const char *why = kind == ZIP ? zip(u) : kind == LHA ? lha(u, at) : kind == ARJ ? arj(u, at) : kind == ARC ? arc(u, at) : zoo(u);
    return why ? why : u->count ? NULL : "The archive is empty.";
}
static bool lha_at(Bytes p, size_t left) { return left > 26 && p[2] == '-' && p[3] == 'l' && (p[4] == 'h' || p[4] == 'z') && p[6] == '-' && p[20] < 3; }
static const char *look(Unpack *u) {
    Bytes d = u->d; size_t n = u->n;
    if (n > 26 && (!memcmp(d, "PK\3\4", 4) || !memcmp(d, "PK\5\6", 4))) return listed(u, ZIP, 0);
    if (lha_at(d, n)) return listed(u, LHA, 0);
    if (n > 10 && d[0] == 0x60 && d[1] == 0xEA) return listed(u, ARJ, 0);
    if (n > 34 && g32(d + 20) == 0xFDC4A7DC) return listed(u, ZOO, 0);
    if (n > 29 && d[0] == 0x1A && d[1] && d[1] < 32) return listed(u, ARC, 0);
    if (n > 8 && !memcmp(d, "Rar!", 4)) return "RAR archives cannot be opened here. Unpack it on a computer, or make a ZIP of it.";
    if (n > 8 && !memcmp(d, "7z\xBC\xAF", 4)) return "7z archives cannot be opened here. Unpack it on a computer, or make a ZIP of it.";
    if (n > 8 && !memcmp(d, "MSCF", 4)) return "This is a Windows cabinet, which cannot be opened here.";
    // a program that unpacks itself: a whole archive behind the code
    u->runs = true;
    if (!listed(u, ZIP, 0)) return NULL;
    size_t most = n < 1 << 17 ? n : 1 << 17;
    for (size_t i = 2; i + 30 < most; i++) {
        if (d[i] == 0x60 && d[i + 1] == 0xEA && !listed(u, ARJ, i)) return NULL;
        if (lha_at(d + i, n - i) && !listed(u, LHA, i)) return NULL;
        if (d[i] == 0x1A && d[i + 1] > 1 && d[i + 1] < 10 && !listed(u, ARC, i)) return NULL;
    }
    none(u); return "This is not an archive that is known here (ZIP, LZH, ARJ, ARC and ZOO are).";
}
Unpack *unpack_open(const uint8_t *data, size_t size, const char **why) {
    Unpack *u = calloc(1, sizeof *u); if (!u) { if (why) *why = "There is not enough memory."; return NULL; } u->d = data; u->n = size;
    const char *w = look(u); if (why) *why = w;
    if (w) { unpack_free(u); return NULL; }
    return u;
}
void unpack_free(Unpack *u) { if (u) { none(u); free(u); } }
const char *unpack_kind(const Unpack *u) { static const char *const k[] = {"ZIP", "LZH", "ARJ", "ARC", "ZOO"}; return k[u->kind]; }
bool unpack_runs(const Unpack *u) { return u->runs; }
int unpack_count(const Unpack *u) { return u->count; }
UnpackFile unpack_file(const Unpack *u, int i) { const Item *t = &u->items[i]; return (UnpackFile){t->name, t->size, t->stamp}; }
const char *unpack_read(const Unpack *u, int i, uint8_t *out) {
    const Item *t = &u->items[i]; Bits b = {u->d + t->at, t->packed, 0, u->kind == LHA || u->kind == ARJ, false}; Out o = {.p = out, .most = t->size};
    bool good = false; int m = t->method; if (t->locked) return locked;
    enum { STORED = -1, SHRUNK = -2, IMPLODED = -3, DEFLATED = -4 };
    if (u->kind == ZIP) m = m == 0 ? STORED : m == 1 ? SHRUNK : m == 6 ? IMPLODED : m == 8 ? DEFLATED : -9;
    else if (u->kind == LHA) m = m >> 8 == 'h' || m == ('z' << 8 | '4') ? (m & 255) - '0' : -9;
    if (m == STORED || (u->kind == LHA && (m == 0 || t->method >> 8 == 'z')) || ((u->kind == ARJ || u->kind == ZOO) && m == 0) || (u->kind == ARC && (m == 1 || m == 2))) {
        if (t->packed != t->size) return damaged;
        memcpy(out, b.p, t->size); o.n = t->size; good = true;
    }
    else if (m == SHRUNK) good = unshrink(&b, &o);
    else if (m == IMPLODED) good = explode(&b, &o, t->flags);
    else if (m == DEFLATED) good = inflate(&b, &o);
    else if (u->kind == LHA && m == 1) good = lh1(&b, &o);
    else if (u->kind == LHA && m >= 4 && m <= 7) good = blocks(&b, &o, m == 6 ? 16 : m == 7 ? 17 : 14, m > 5 ? 5 : 4);
    else if (u->kind == ZOO && m == 2) { b.high = true; good = blocks(&b, &o, 14, 4); }
    else if (u->kind == ZOO && m == 1) good = lzw(&b, &o, 13, 258, false);
    else if (u->kind == ARJ && m >= 1 && m <= 3) good = blocks(&b, &o, 17, 5);
    else if (u->kind == ARJ && m == 4) good = fastest(&b, &o);
    else if (u->kind == ARC && m == 3) { o.runs = good = true; for (size_t k = 0; k < t->packed; k++) put(&o, b.p[k]); }
    else if (u->kind == ARC && m == 4) { o.runs = true; good = unsqueeze(&b, &o); }
    else if (u->kind == ARC && m == 8) { o.runs = true; int w = (int)bits(&b, 8); b.p++; b.n--; b.at = 0; good = w >= 9 && w <= 13 && lzw(&b, &o, w, 257, true); }
    else if (u->kind == ARC && m == 9) good = lzw(&b, &o, 13, 257, true);
    else return unknown;
    if (!good || o.full || o.n != t->size) return damaged;
    return crc(out, t->size, u->kind == ZIP || u->kind == ARJ) == t->crc ? NULL : damaged;
}
