// Files by control block, DOS 1's way (INT 21h AH=0Fh to 17h, 21h to 24h, 27h, 28h): a part of dos.c. Written from the documented calls.
// The block is the program's: drive, name, 0Ch the current 128 records, 0Eh a record's size, 10h the file's, 14h date and time, 18h ours,
// 20h the current record, 21h the record for random calls. Ours: which open file, and its number, so that a stale or copied block is noticed.
enum { FCB_CUT = 2, FCB_PART = 3 };
static uint8_t *fcb_at(Machine *m) { uint8_t *b = at(m, m->r.seg[DS], r16(m, DX)); return *b == 0xFF ? b + 7 : b; }
static bool fcb_extended(Machine *m) { return *at(m, m->r.seg[DS], r16(m, DX)) == 0xFF; }
static unsigned fcb_size(const uint8_t *b) { unsigned n = get16(b + 14); return n ? n : 128; }
static uint32_t fcb_place(const uint8_t *b) { return get16(b + 12) * 128u + (b[32] & 127); }
static void fcb_go(uint8_t *b, uint32_t rec) { put16(b + 12, rec / 128 & 0xFFFF); b[32] = rec % 128; }
static uint32_t fcb_random(const uint8_t *b) { return get16(b + 33) | (uint32_t)b[35] << 16 | (fcb_size(b) < 64 ? (uint32_t)b[36] << 24 : 0); }
static void fcb_set_random(uint8_t *b, uint32_t rec) { put16(b + 33, rec); b[35] = (uint8_t)(rec >> 16); if (fcb_size(b) < 64) b[36] = (uint8_t)(rec >> 24); }     // the fourth byte may be the program's
static void from11(const char *n, char *o) {
    int k = 0; for (int i = 0; i < 8 && n[i] != ' '; i++) o[k++] = n[i];
    if (n[8] != ' ') { o[k++] = '.'; for (int i = 8; i < 11 && n[i] != ' '; i++) o[k++] = n[i]; }
    o[k] = 0;
}
static int fcb_drive(Machine *m, const uint8_t *b) { return *b ? *b - 1 : m->dos->drive; }
static int fcb_host(Machine *m, const uint8_t *b, const char *name11, char *out, size_t size, bool *there, int *dev) {
    char n[13], p[20]; from11(name11, n);
    if (dev) *dev = device(n);
    if (dev && *dev) return 0;
    if (!plain83(n) || fcb_drive(m, b) > 25) return NO_FILE;
    snprintf(p, sizeof p, "%c:%s", 'A' + fcb_drive(m, b), n);
    return host(m, p, out, size, there);
}
static void fcb_facts(uint8_t *b, int fd) { struct stat st; if (fd < 0 || fstat(fd, &st)) return; put32(b + 16, (uint32_t)st.st_size); put16(b + 20, dos_date(st.st_mtime)); put16(b + 22, dos_time(st.st_mtime)); }
static Block *fcb_open(Machine *m, uint8_t *b, bool create) {
    Dos *d = m->dos; char h[1200]; bool there = false; int dev = 0, fd = -1; struct stat st; Block *o = &d->block[0];
    if (fcb_host(m, b, (char *)b + 1, h, sizeof h, &there, &dev)) return NULL;
    if (!dev) {
        if ((!there && !create) || (there && (stat(h, &st) || !S_ISREG(st.st_mode)))) return NULL;
        fd = open(h, O_RDWR | O_CLOEXEC | O_NOFOLLOW | (create ? O_CREAT | O_TRUNC : 0), 0644);
        if (fd < 0 && !create) fd = open(h, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return NULL;
    }
    for (int i = 0; i < BLOCKS; i++) { if (!d->block[i].used) { o = &d->block[i]; break; } if (d->block[i].stamp < o->stamp) o = &d->block[i]; }      // the oldest gives way and is opened again if it is used
    if (o->used && !o->device) close(o->fd);
    *o = (Block){ .used = true, .fd = fd, .device = dev, .stamp = ++d->stamp };
    b[24] = (uint8_t)(o - d->block); b[25] = 'F'; put16(b + 26, o->stamp & 0xFFFF);
    return o;
}
static Block *fcb_file(Machine *m, uint8_t *b) {
    Block *o = &m->dos->block[b[24] % BLOCKS];
    return b[25] == 'F' && o->used && (o->stamp & 0xFFFF) == get16(b + 26) ? o : fcb_open(m, b, false);
}
// *n records from `rec` on, to or from the program's transfer area; *n becomes what was moved. What AL says: 0, 1 the end or a full disk, 2, 3
static unsigned fcb_move(Machine *m, uint8_t *b, bool out, uint32_t rec, unsigned *n) {
    Block *o = fcb_file(m, b); unsigned size = fcb_size(b), said = 0; uint32_t to = m->dos->dta;
    if (!o) { *n = 0; return 1; }
    if ((uint64_t)size * *n > 0x10000) { *n = 0x10000 / size; said = FCB_CUT; }
    size_t all = (size_t)size * *n; off_t from = (off_t)rec * size;
    if (to + all > m->mem_size) { *n = 0; return FCB_CUT; }
    if (o->device) { if (!out) { *n = 0; return 1; } if (o->device != NUL) for (size_t i = 0; i < all; i++) bios_putc(m, m->mem[to + i]); return said; }
    if (out) {
        ssize_t k = pwrite(o->fd, m->mem + to, all, from);
        fcb_facts(b, o->fd);
        if (k != (ssize_t)all) { *n = k > 0 ? (unsigned)k / size : 0; return 1; }
        return said;
    }
    uint8_t *t = calloc(1, all + 1); ssize_t k = pread(o->fd, t, all, from);
    if (k < 0) k = 0;
    if (k < (ssize_t)all) { said = k % size ? FCB_PART : 1; *n = ((unsigned)k + size - 1) / size; }       // a part of a record is filled up with zeros
    to_memory(m, to, t, (size_t)size * *n); free(t);
    return said;
}
static void fcb_next(Machine *m, uint8_t *b) {
    Dos *d = m->dos; Search *s = &d->search[b[24] % SEARCHES]; char name[13]; struct stat st; int attr; uint8_t *o = m->mem + d->dta;
    if (b[25] != 'S' || !s->used || (s->stamp & 0xFFFF) != get16(b + 26) || (attr = match(m, s, name, &st)) < 0) { if (b[25] == 'S') b[25] = 0; setlo(m, AX, 0xFF); return; }
    if (fcb_extended(m)) { memset(o, 0, 7); o[0] = 0xFF; o[6] = (uint8_t)attr; o += 7; }
    memset(o, 0, 33); o[0] = (uint8_t)(fcb_drive(m, b) + 1); to11(name, (char *)o + 1); o[12] = (uint8_t)attr;
    put16(o + 23, dos_time(st.st_mtime)); put16(o + 25, dos_date(st.st_mtime)); put32(o + 29, attr == 0x10 ? 0 : (uint32_t)st.st_size);
    setlo(m, AX, 0);
}
static bool fcb_folder(Machine *m, const uint8_t *b, Search *s, int attr) {
    char p[8], h[1200]; bool there; if (fcb_drive(m, b) > 25) return false;
    snprintf(p, sizeof p, "%c:.", 'A' + fcb_drive(m, b));
    if (host(m, p, h, sizeof h, &there) || !there) return false;
    memset(s, 0, sizeof *s); s->used = true; s->attr = attr; snprintf(s->folder, sizeof s->folder, "%s", h);
    for (int i = 0; i < 11; i++) s->pattern[i] = (char)upper437(b[1 + i]);
    return true;
}
static void fcb_call(Machine *m, unsigned f) {
    Dos *d = m->dos; uint8_t *b = fcb_at(m); Block *o; char h[1200], h2[1200], name[13]; bool there; struct stat st; unsigned n = 1, said; uint32_t rec;
    switch (f) {
    case 0x0F: case 0x16:
        if (!(o = fcb_open(m, b, f == 0x16))) { setlo(m, AX, 0xFF); break; }
        *b = (uint8_t)(fcb_drive(m, b) + 1); put16(b + 12, 0); put16(b + 14, 128); put32(b + 16, 0); fcb_facts(b, o->fd); setlo(m, AX, 0); break;
    case 0x10:
        o = &d->block[b[24] % BLOCKS];
        if (b[25] == 'F' && o->used && (o->stamp & 0xFFFF) == get16(b + 26)) { if (!o->device) close(o->fd); o->used = false; b[25] = 0; setlo(m, AX, 0); break; }
        setlo(m, AX, fcb_host(m, b, (char *)b + 1, h, sizeof h, &there, NULL) || !there ? 0xFF : 0); break;       // closed twice, or never opened
    case 0x11: {
        Search *s = new_search(d); int attr = fcb_extended(m) ? b[-1] : 0;
        if ((attr & 0x3F) == 8 || !fcb_folder(m, b, s, attr)) { s->used = false; setlo(m, AX, 0xFF); break; }      // no volume labels
        s->stamp = ++d->stamp; b[24] = (uint8_t)(s - d->search); b[25] = 'S'; put16(b + 26, s->stamp & 0xFFFF);
        fcb_next(m, b); break; }
    case 0x12: fcb_next(m, b); break;
    case 0x13: case 0x17: {
        Search s; bool some = false, bad = false;
        if (!fcb_folder(m, b, &s, 0)) { setlo(m, AX, 0xFF); break; }
        while (!bad && match(m, &s, name, &st) >= 0) {
            snprintf(h, sizeof h, "%s/%s", s.folder, s.past);
            if (f == 0x13) { if (unlink(h)) bad = true; else some = true; continue; }
            char old[11], new_[11]; to11(name, old); for (int i = 0; i < 11; i++) new_[i] = (char)(b[17 + i] == '?' ? old[i] : (char)upper437(b[17 + i]));
            if (fcb_host(m, b, new_, h2, sizeof h2, &there, NULL) || there || !moved(d, h, h2)) bad = true; else some = true;
        }
        setlo(m, AX, some && !bad ? 0 : 0xFF); break; }
    case 0x14: case 0x15: rec = fcb_place(b); said = fcb_move(m, b, f == 0x15, rec, &n); if (n) fcb_go(b, rec + 1); setlo(m, AX, said); break;
    case 0x21: case 0x22: rec = fcb_random(b); fcb_go(b, rec); setlo(m, AX, fcb_move(m, b, f == 0x22, rec, &n)); break;
    case 0x23:
        if (fcb_host(m, b, (char *)b + 1, h, sizeof h, &there, NULL) || !there || stat(h, &st) || !S_ISREG(st.st_mode)) { setlo(m, AX, 0xFF); break; }
        fcb_set_random(b, (uint32_t)(((uint64_t)st.st_size + fcb_size(b) - 1) / fcb_size(b))); setlo(m, AX, 0); break;
    case 0x24: fcb_set_random(b, fcb_place(b)); break;
    case 0x27: case 0x28:
        rec = fcb_random(b); n = r16(m, CX);
        if (f == 0x28 && !n) {                               // no records: the file ends here
            o = fcb_file(m, b); said = !o || (!o->device && ftruncate(o->fd, (off_t)rec * fcb_size(b)));
            if (!said) fcb_facts(b, o->fd);
            fcb_go(b, rec); setlo(m, AX, said); break;
        }
        said = n ? fcb_move(m, b, f == 0x28, rec, &n) : 0;
        fcb_set_random(b, rec + n); fcb_go(b, rec + n); set16(m, CX, n); setlo(m, AX, said); break;
    }
}
// a name as typed into a block (AH=29h); how many letters were taken, and *said: 0, 1 with ? or *, FFh no such drive
static size_t fcb_name(Machine *m, const char *s, uint8_t *b, unsigned how, unsigned *said) {
    const char *from = s; char n[11]; *said = 0;
    if (how & 1) while (*s && strchr(" \t;,=+:.", *s)) s++;
    if (!(how & 2)) b[0] = 0;
    if (isalpha((unsigned char)s[0]) && s[1] == ':') { b[0] = (uint8_t)(upper((unsigned char)s[0]) - 'A' + 1); *said = b[0] <= 26 && m->dos->root[b[0] - 1][0] ? 0 : 0xFF; s += 2; }
    char name[14]; int k = 0; while (*s && !strchr(" \t;,=+:/\\\"[]<>|\r\n", *s)) { if (k < 13) name[k++] = *s; s++; } name[k] = 0;
    to11(name, n);
    if (k || !(how & 4)) memcpy(b + 1, n, 8);
    if (strchr(name, '.') || !(how & 8)) memcpy(b + 9, n + 8, 3);
    if (!*said) for (int i = 0; i < 11; i++) if (n[i] == '?') *said = 1;
    memset(b + 12, 0, 4);
    return (size_t)(s - from);
}
// the first two words after a program's name, into the blocks at 5Ch and 6Ch of its first 256 bytes, as COMMAND.COM does it
static void fcb_words(Machine *m, uint8_t *psp, const char *s) {
    unsigned said;
    for (int i = 0; i < 2; i++) {
        while (*s == ' ' || *s == '\t') s++;
        fcb_name(m, s, psp + (i ? 0x6C : 0x5C), 1, &said);
        while (*s && !strchr(" \t\r", *s)) s++;
    }
}
