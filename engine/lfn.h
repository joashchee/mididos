// The long file name calls, INT 21h AX=71xxh, as Windows 95 has them: a part of dos.c. Written from the documented calls (Ralf Brown's list).
// The host's own names are the long ones; an 8.3 name is good everywhere too. They are given and taken in code page 437;
// a name with a letter that is not in it has its 8.3 name only.
static bool long_ok(const char *s) { for (; *s; s++) if ((uint8_t)*s < ' ' || *s == 127 || strchr("\"*/:<>?\\|", *s)) return false; return true; }
static const char *long_name(const Name *n, char o[260]) { if (!to437(n->host, o, 260) || !long_ok(o)) strcpy(o, n->dos); return o; }
// a path as given, part by part, to the host's; `there`: the last part is; `dos`, `lng`: the full path in short and in long names, or NULL
static int lfn_host(Machine *m, const char *s, char *out, size_t size, bool *there, char *dos, char *lng) {
    Dos *d = m->dos; int drive = d->drive; char all[600] = ""; size_t n = 0;
    if (s[0] && s[1] == ':') { drive = (int)upper((unsigned char)s[0]) - 'A'; s += 2; }
    if (drive < 0 || drive > 25 || !d->root[drive][0] || strlen(s) > 259) return NO_PATH;
    if (*s != '\\' && *s != '/' && d->cwd[drive][0]) n = (size_t)snprintf(all, sizeof all, "%s\\", d->cwd[drive]);
    snprintf(all + n, sizeof all - n, "%s", s);
    snprintf(out, size, "%s", d->root[drive]); *there = true;
    if (dos) sprintf(dos, "%c:", 'A' + drive);
    if (lng) sprintf(lng, "%c:", 'A' + drive);
    size_t marks[64][3]; int depth = 0;                     // where each part begins, for ".."
    for (char *p = all; *p;) {
        while (*p == '\\' || *p == '/') p++;
        if (!*p) break;
        char part[260]; size_t k = 0; while (*p && *p != '\\' && *p != '/') { if (k < 259) part[k++] = *p; p++; }
        while (k && part[k - 1] == ' ') k--;
        part[k] = 0;
        if (!strcmp(part, ".")) continue;
        if (!strcmp(part, "..")) { if (!*there) return NO_PATH; if (depth) { depth--; out[marks[depth][0]] = 0; if (dos) dos[marks[depth][1]] = 0; if (lng) lng[marks[depth][2]] = 0; } continue; }
        while (k > 1 && part[k - 1] == '.') part[--k] = 0;
        if (!*there || depth == 64) return NO_PATH;
        Name *l; int c = list(d, out, &l), i = -1; char ln[260], fresh[800]; if (c < 0) return NO_PATH;
        for (int j = 0; j < c && i < 0; j++) if (same437(long_name(&l[j], ln), part)) i = j;
        for (int j = 0; j < c && i < 0; j++) if (!strcasecmp(l[j].dos, part)) i = j;
        if (i < 0 && (!long_ok(part) || part[0] == '.')) { unlist(l, c); return NO_PATH; }
        marks[depth][0] = strlen(out); marks[depth][1] = dos ? strlen(dos) : 0; marks[depth][2] = lng ? strlen(lng) : 0; depth++;
        size_t at_ = strlen(out); from437(part, fresh, sizeof fresh); if (at_ + strlen(fresh) + 300 > size) { unlist(l, c); return NO_PATH; }
        snprintf(out + at_, size - at_, "/%s", i >= 0 ? l[i].host : fresh);
        if (dos) { if (strlen(dos) > 200) { unlist(l, c); return NO_PATH; } sprintf(dos + strlen(dos), "\\%s", i >= 0 ? l[i].dos : ""); }
        if (lng) { const char *t = i >= 0 ? long_name(&l[i], ln) : part; if (strlen(lng) + strlen(t) > 255) { unlist(l, c); return NO_PATH; } sprintf(lng + strlen(lng), "\\%s", t); }
        *there = i >= 0; unlist(l, c);
    }
    if (dos && !dos[2]) strcat(dos, "\\");
    if (lng && !lng[2]) strcat(lng, "\\");
    char real[1024], root[1024], up[1024]; size_t rn;        // no link leads out
    snprintf(up, sizeof up, "%s", out); if (!*there) { char *k = strrchr(up, '/'); if (k) *k = 0; }
    if (!realpath(up, real) || !realpath(d->root[drive], root) || (rn = strlen(root), strncmp(real, root, rn)) || (real[rn] && real[rn] != '/')) return NO_PATH;
    return 0;
}
static bool like(const char *p, const char *s) {            // * and ? in a long name, either case
    for (; *p; p++, s++) {
        if (*p == '*') { while (*p == '*') p++; if (!*p) return true; for (; *s; s++) if (like(p, s)) return true; return like(p, s); }
        if (!*s) { while (*p == '*') p++; return !*p || !strcmp(p, ".*"); }
        if (*p != '?' && upper437((uint8_t)*p) != upper437((uint8_t)*s)) return false;
    }
    return !*s;
}
static void put_time(uint8_t *p, time_t t, bool dos_kind) {
    if (dos_kind) { put32(p, dos_time(t) | dos_date(t) << 16); put32(p + 4, 0); return; }
    uint64_t v = ((uint64_t)t + 11644473600ull) * 10000000ull; put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32));
}
static bool long_match(const char *pattern, const Name *n) { char ln[260]; return !strcmp(pattern, "*.*") || like(pattern, long_name(n, ln)) || like(pattern, n->dos); }
static void long_next(Machine *m, int slot, int none) {
    Search *s = &m->dos->search[slot]; Name *l; int n = list(m->dos, s->folder, &l), i; uint8_t *o = m->mem + (m->r.seg[ES] & 0xFFFF) * 16 + r16(m, DI);
    if (n < 0) { s->used = false; fail(m, NO_PATH); return; }
    bool top = false; for (int d = 0; d < 26; d++) top |= !strcmp(s->folder, m->dos->root[d]);
    for (i = first_left(s, l, n); i < n + 2; i++) {
        static const Name dots[2] = {{(char *)".", "."}, {(char *)"..", ".."}}; const Name *f = i < 2 ? &dots[i] : &l[i - 2]; char h[1400]; struct stat st;
        if ((i < 2 && top) || !f->dos[0] || !long_match(s->wanted, f)) continue;
        snprintf(h, sizeof h, "%s/%s", s->folder, i < 2 ? "." : f->host);
        if (stat(h, &st) || (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode))) continue;
        int attr = S_ISDIR(st.st_mode) ? 0x10 : 0x20;
        if ((attr & ~(s->attr & 0xFF) & 0x16) || (s->attr >> 8 & 0x10 && attr != 0x10)) continue;      // the low byte allows, the high one demands
        memset(o, 0, 318); put32(o, (uint32_t)attr); bool k = r16(m, SI) == 1;
        put_time(o + 4, st.st_birthtime, k); put_time(o + 12, st.st_atime, k); put_time(o + 20, st.st_mtime, k);
        if (attr != 0x10) { put32(o + 28, (uint32_t)((uint64_t)st.st_size >> 32)); put32(o + 32, (uint32_t)st.st_size); }
        char ln[260]; const char *name = long_name(f, ln); snprintf((char *)o + 44, 260, "%s", name);
        if (strcmp(name, f->dos)) snprintf((char *)o + 304, 14, "%s", f->dos);
        went_past(s, l, i); unlist(l, n); set16(m, CX, 0); return;
    }
    unlist(l, n); if (none == NO_FILE) s->used = false;
    fail(m, none);
}
static void lfn_call(Machine *m) {
    Dos *d = m->dos; char h[1400], h2[1400], a[300], b[300]; bool there, t2; int e; struct stat st; const char *name = name_at(m, DS, DX);
    unsigned f = lo(m, AX);
    switch (f) {
    case 0x0D: break;
    case 0x39: if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL))) fail(m, e); else if (there || mkdir(h, 0755)) fail(m, DENIED); break;
    case 0x3A: if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL)) || !there) fail(m, NO_PATH); else if (rmdir(h)) fail(m, DENIED); break;
    case 0x3B: if ((e = lfn_host(m, name, h, sizeof h, &there, a, NULL)) || !there || stat(h, &st) || !S_ISDIR(st.st_mode) || strlen(a) > 66) fail(m, NO_PATH); else snprintf(d->cwd[a[0] - 'A'], sizeof d->cwd[0], "%s", a + 3); break;
    case 0x41: {                                            // SI 1: with * and ?
        if (r16(m, SI) == 1) {
            const char *last = name; for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') last = q + 1;
            char dir[300]; snprintf(dir, sizeof dir, "%.*s.", (int)(last - name > 250 ? 250 : last - name), name); Name *l; int n, gone = 0;
            if ((e = lfn_host(m, dir, h, sizeof h, &there, NULL, NULL)) || !there || (n = list(d, h, &l)) < 0) { fail(m, NO_PATH); break; }
            for (int i = 0; i < n; i++) if (l[i].dos[0] && long_match(last, &l[i])) { snprintf(h2, sizeof h2, "%s/%s", h, l[i].host); if (!stat(h2, &st) && S_ISREG(st.st_mode) && !unlink(h2)) gone++; }
            unlist(l, n); if (!gone) fail(m, NO_FILE); break;
        }
        if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL))) fail(m, e); else if (!there) fail(m, NO_FILE); else if (stat(h, &st) || !S_ISREG(st.st_mode) || unlink(h)) fail(m, DENIED); break; }
    case 0x43:
        if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL))) { fail(m, e); break; } if (!there || stat(h, &st)) { fail(m, NO_FILE); break; }
        switch (lo(m, BX)) {
        case 0: set16(m, CX, S_ISDIR(st.st_mode) ? 0x10 : 0x20); break; case 1: break;
        case 2: m->r.gpr[DX] = (uint32_t)(st.st_size >> 32); m->r.gpr[AX] = (uint32_t)st.st_size; break;
        case 4: case 6: case 8: { time_t t = lo(m, BX) == 4 ? st.st_mtime : lo(m, BX) == 6 ? st.st_atime : st.st_birthtime; set16(m, CX, dos_time(t)); set16(m, DI, dos_date(t)); set16(m, SI, 0); break; }
        case 3: case 5: case 7: break;
        default: fail(m, BAD_FUNCTION);
        } break;
    case 0x47: { int k = lo(m, DX) ? (int)lo(m, DX) - 1 : d->drive; if (k > 25 || !d->root[k][0]) { fail(m, BAD_DRIVE); break; }
        snprintf(a, sizeof a, "%c:\\%s", 'A' + k, d->cwd[k]); if (lfn_host(m, a, h, sizeof h, &there, NULL, b)) { fail(m, NO_PATH); break; } snprintf((char *)at(m, m->r.seg[DS], r16(m, SI)), 260, "%s", b + 3); break; }
    case 0x4E: {
        const char *last = name; int slot = 0; for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') last = q + 1;
        char dir[300]; snprintf(dir, sizeof dir, "%.*s.", (int)(last - name > 250 ? 250 : last - name), name);
        if ((e = lfn_host(m, dir, h, sizeof h, &there, NULL, NULL)) || !there || strlen(last) > 255) { fail(m, NO_PATH); break; }
        if ((r16(m, CX) & 0xFF) == 8) { fail(m, NO_FILE); break; }
        for (slot = SEARCHES - 1; slot > 0 && d->search[slot].used; slot--) ;       // from the other end than the short calls, which take the oldest
        Search *s = &d->search[slot]; memset(s, 0, sizeof *s); s->used = true; s->stamp = ++d->stamp; s->attr = (int)r16(m, CX); snprintf(s->folder, sizeof s->folder, "%s", h); snprintf(s->wanted, sizeof s->wanted, "%s", last);
        long_next(m, slot, NO_FILE); if (s->used) set16(m, AX, (unsigned)slot + 0x100); break; }
    case 0x4F: { unsigned s = r16(m, BX) - 0x100; if (s >= SEARCHES || !d->search[s].used) { fail(m, BAD_HANDLE); break; } long_next(m, (int)s, NO_MORE); break; }
    case 0xA1: { unsigned s = r16(m, BX) - 0x100; if (s >= SEARCHES || !d->search[s].used) fail(m, BAD_HANDLE); else d->search[s].used = false; break; }
    case 0x56: if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL)) || (e = lfn_host(m, name_at(m, ES, DI), h2, sizeof h2, &t2, NULL, NULL))) fail(m, e);
        else if (!there) fail(m, NO_FILE); else if (t2 && strcasecmp(h, h2)) fail(m, DENIED); else if (!moved(d, h, h2)) fail(m, from_errno()); break;
    case 0x60: if ((e = lfn_host(m, name_at(m, DS, SI), h, sizeof h, &there, a, b))) { fail(m, e); break; }
        if (lo(m, CX) == 1 && !there) { fail(m, NO_FILE); break; } snprintf((char *)at(m, m->r.seg[ES], r16(m, DI)), 261, "%s", lo(m, CX) == 1 ? a : b); break;
    case 0x6C: {
        name = name_at(m, DS, SI); int k = (int)r16(m, BX) & 7; bool make = r16(m, DX) >> 4 & 1; unsigned old = r16(m, DX) & 15; int dev = device(name);
        if (dev) { int n = new_handle(m, dev, -1, ""); if (n < 0) fail(m, NO_HANDLES); else { set16(m, AX, (unsigned)n); set16(m, CX, 1); } break; }
        if ((e = lfn_host(m, name, h, sizeof h, &there, NULL, NULL))) { fail(m, e); break; } if (!there && !make) { fail(m, NO_FILE); break; } if (there && !old) { fail(m, EXISTS); break; }
        if (there && (stat(h, &st) || !S_ISREG(st.st_mode))) { fail(m, DENIED); break; }
        int fd = open(h, (k == 0 && !make ? O_RDONLY : k == 1 ? O_WRONLY : O_RDWR) | (old == 2 ? O_TRUNC : 0) | (make ? O_CREAT : 0) | O_CLOEXEC | O_NOFOLLOW, 0644); if (fd < 0) { fail(m, from_errno()); break; }
        int n = new_handle(m, 0, fd, h); if (n < 0) { close(fd); fail(m, NO_HANDLES); break; } set16(m, AX, (unsigned)n); set16(m, CX, !there ? 2 : old == 2 ? 3 : 1); break; }
    case 0xA0: { char *o = (char *)at(m, m->r.seg[ES], r16(m, DI)); if (r16(m, CX)) snprintf(o, r16(m, CX), "FAT"); set16(m, BX, 0x4002); set16(m, CX, 255); set16(m, DX, 260); set16(m, AX, 0); break; }
    case 0xA6: { File *fl = file(m, r16(m, BX)); uint8_t *o = at(m, m->r.seg[DS], r16(m, DX)); if (!fl || fl->device || fstat(fl->fd, &st)) { fail(m, BAD_HANDLE); break; }
        memset(o, 0, 52); put32(o, 0x20); put_time(o + 4, st.st_birthtime, false); put_time(o + 12, st.st_atime, false); put_time(o + 20, st.st_mtime, false); put32(o + 28, 0x4D49); put32(o + 36, (uint32_t)st.st_size); put32(o + 40, 1); put32(o + 48, (uint32_t)st.st_ino); break; }
    case 0xA7: { uint8_t *s = at(m, m->r.seg[DS], r16(m, SI)), *o = at(m, m->r.seg[ES], r16(m, DI));
        if (!lo(m, BX)) { time_t t = (time_t)((get32(s) | (uint64_t)get32(s + 4) << 32) / 10000000ull - 11644473600ull); set16(m, CX, dos_time(t)); set16(m, DX, dos_date(t)); setlo(m, BX, 1); sethi(m, BX, 0); }
        else { struct tm x = { .tm_sec = (int)(r16(m, CX) & 31) * 2, .tm_min = (int)(r16(m, CX) >> 5 & 63), .tm_hour = (int)(r16(m, CX) >> 11), .tm_mday = (int)(r16(m, DX) & 31), .tm_mon = (int)(r16(m, DX) >> 5 & 15) - 1, .tm_year = (int)(r16(m, DX) >> 9) + 80, .tm_isdst = -1 }; put_time(o, mktime(&x), false); } break; }
    default: set16(m, AX, 0x7100); flag(m, CF, true);
    }
}
