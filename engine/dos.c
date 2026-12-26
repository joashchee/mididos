// Our own DOS: memory blocks, running programs, and files in the host's folders as drives C: and D:.
// Written from the documented INT 21h interface. Nothing can reach above a drive's folder.
#include "inside.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#define FIRST_MCB 0x0100
#define LOW_END 0x0800              // where programs' memory begins, about as with DOS 5 in high memory: some want 600,000 bytes
#define USUAL 0x0FF0                // but only what asks_exactly() finds is loaded there: many packed programs (EXEPACK, PKLITE) unpack wrongly in the first 64 KB (DOS had LOADFIX for them)
#define TOP_SEG 0x9FC0
#define FILES 64
#define SEARCHES 32
#define BLOCKS 32                   // files open by control block
enum { BAD_FUNCTION = 1, NO_FILE, NO_PATH, NO_HANDLES, DENIED, BAD_HANDLE, MCB_GONE, NO_MEMORY, BAD_BLOCK, BAD_FORMAT = 11, BAD_DRIVE = 15, NO_MORE = 18, EXISTS = 80 };
enum { IN = 1, OUT = 2, NUL = 3, EMM = 4 };          // devices; 0 is a file

#define SHELL (FIRST_MCB + 1)
typedef struct { int used, fd, device, owner, mode; char host[1024]; } File;
typedef struct { bool used; char folder[1024], pattern[11], wanted[260], past[260]; int attr, next; unsigned stamp; } Search;      // past: the last one found, by the host's name: files may go meanwhile
typedef struct { bool used; int fd, device; unsigned stamp; } Block;
typedef struct Shell Shell;
typedef struct { char *host; char dos[13]; } Name;
typedef struct Folder { struct Folder *next; char *path; Name *name; int n; } Folder;      // the 8.3 names given in a folder, sorted by the host's
struct Dos {
    Folder *folders;                        // a file keeps its 8.3 name as long as the machine runs
    Shell *shell;                           // our COMMAND.COMs, the running one first (shell.h)
    char root[26][1024]; char cwd[26][128];
    int drive, psp, error, code, code_kind, strategy;
    uint32_t dta;                           // linear
    File file[FILES]; Search search[SEARCHES]; Block block[BLOCKS]; unsigned stamp;
    struct { uint32_t gpr[8], seg[8]; int psp; uint32_t dta; } parent[16]; int depth;
    int running[17];                        // the program started at each depth; a debugger makes others under it
    int extended;                           // the second half of a grey key, still to be read
    bool emptied;                           // 0Ch has emptied the keyboard and waits for its key: asked again, it must not empty it again
    char last[256], line[256]; int line_n;             // buffered input being typed
};

static unsigned upper(unsigned c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static void fail(Machine *m, int e) { m->dos->error = e; set16(m, AX, (unsigned)e); flag(m, CF, true); }
static int from_errno(void) { return errno == ENOENT ? NO_FILE : errno == ENOTDIR ? NO_PATH : errno == EEXIST ? EXISTS : errno == EMFILE ? NO_HANDLES : DENIED; }

#include "cp437.h"

// ---- names. A host name that is not 8.3 gets one, NAME~1, by its place among those like it in its folder,
// and keeps it while the machine runs: another file's going must not hand its name on to the next.
static bool plain83(const char *s) {
    int n = 0, e = -1;
    if (*s == '.') return false;
    for (; *s; s++) {
        if (*s == '.') { if (e >= 0) return false; e = 0; continue; }
        if ((unsigned char)*s <= ' ' || *s == 127 || (unsigned char)*s == 255 || strchr("\"*+,/:;<=>?[\\]|", *s)) return false;
        if (e >= 0) { if (++e > 3) return false; } else if (++n > 8) return false;
    }
    return n > 0;
}
// the host's name as DOS has it, when it is 8.3 in code page 437
static bool own83(const char *host, char out[13]) {
    char t[260]; if (!to437(host, t, sizeof t) || !plain83(t)) return false;
    int k = 0; for (; t[k]; k++) out[k] = (char)upper437((uint8_t)t[k]);
    out[k] = 0; return true;
}
static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void unlist(Name *l, int n) { for (int i = 0; i < n; i++) free(l[i].host); free(l); }
static void remember(Dos *d, Folder *f, const char *folder, const Name *l, int n) {
    Name *k = NULL; int c = 0; char own[13];
    for (int i = 0; i < n; i++) if (l[i].dos[0] && !own83(l[i].host, own)) { k = realloc(k, sizeof *k * (size_t)(c + 1)); k[c] = l[i]; k[c++].host = strdup(l[i].host); }
    if (!f) { if (!c) return; f = calloc(1, sizeof *f); f->path = strdup(folder); f->next = d->folders; d->folders = f; }
    unlist(f->name, f->n); f->name = k; f->n = c;
}
static bool moved(Dos *d, const char *from, const char *to) {      // renames; a folder's files keep their names
    if (rename(from, to)) return false;
    size_t n = strlen(from);
    for (Folder *f = d->folders; f; f = f->next) if (!strncmp(f->path, from, n) && (!f->path[n] || f->path[n] == '/')) {
        size_t all = strlen(to) + strlen(f->path + n) + 1; char *p = malloc(all); snprintf(p, all, "%s%s", to, f->path + n); free(f->path); f->path = p;
    }
    return true;
}
static int list(Dos *dos, const char *folder, Name **out) {       // "." files are left out; without a DOS nothing is remembered
    DIR *d = opendir(folder); struct dirent *e; char **v = NULL; int n = 0;
    if (!d) return -1;
    while ((e = readdir(d))) if (e->d_name[0] != '.') { v = realloc(v, sizeof *v * (size_t)(n + 1)); v[n++] = strdup(e->d_name); }
    closedir(d);
    if (n) qsort(v, (size_t)n, sizeof *v, by_name);
    Name *l = calloc((size_t)n + 1, sizeof *l);
    Folder *was = dos ? dos->folders : NULL; while (was && strcmp(was->path, folder)) was = was->next;
    for (int i = 0; i < n; i++) { l[i].host = v[i]; own83(v[i], l[i].dos); }
    for (int i = 0, k = 0; was && i < n; i++) {             // both are sorted
        int c = -1; while (k < was->n && (c = strcmp(was->name[k].host, v[i])) < 0) k++;
        if (k == was->n) break;
        if (c || l[i].dos[0]) continue;
        bool taken = false; for (int j = 0; j < n && !taken; j++) taken = !strcmp(l[j].dos, was->name[k].dos);
        if (!taken) strcpy(l[i].dos, was->name[k].dos);
    }
    for (int i = 0; i < n; i++) {
        if (l[i].dos[0]) continue;
        char stem[7] = "", ext[4] = ""; int s = 0, x = 0;
        const char *dot = strrchr(v[i], '.');
        for (const char *p = v[i]; *p && p != dot && s < 6; p++) if (isalnum((unsigned char)*p) || *p == '_' || *p == '-') stem[s++] = (char)upper((unsigned char)*p);
        if (dot) for (const char *p = dot + 1; *p && x < 3; p++) if (isalnum((unsigned char)*p)) ext[x++] = (char)upper((unsigned char)*p);
        if (!s) strcpy(stem, "FILE");
        for (int k = 1; k < 1000; k++) {
            char t[13]; bool taken = false;
            snprintf(t, sizeof t, "%.*s~%d%s%s", k > 99 ? 4 : k > 9 ? 5 : 6, stem, k, x ? "." : "", ext);
            for (int j = 0; j < n && !taken; j++) taken = !strcmp(l[j].dos, t);
            if (!taken) { strcpy(l[i].dos, t); break; }
        }
    }
    if (dos) remember(dos, was, folder, l, n);
    free(v); *out = l;
    return n;
}
bool machine_letters(const char *text) { size_t n = strlen(text) + 1; char *t = malloc(n + 1); bool ok = to437(text, t, n + 1); free(t); return ok; }
void machine_names(const char *folder, void (*each)(void *, const char *, const char *), void *user) {
    Name *l; int n = list(NULL, folder, &l);
    if (n < 0) return;
    for (int i = 0; i < n; i++) if (l[i].dos[0]) { char t[40]; from437(l[i].dos, t, sizeof t); each(user, l[i].host, t); }
    unlist(l, n);
}

// A DOS path as a full one without the drive ("GAME\FILE.TXT"), then as the host's. The last part need not be there.
static int device(const char *s) {
    const char *b = s; for (; *s; s++) if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    size_t n = strcspn(b, ".: ");
    if (n == 8 && !strncasecmp(b, "EMMXXXX0", 8)) return EMM;
    if (n == 3 && !strncasecmp(b, "NUL", 3)) return NUL;
    if (n == 3 && !strncasecmp(b, "CON", 3)) return IN | OUT << 4;
    return 0;
}
static int full(Machine *m, const char *s, int *drive, char *out, size_t size) {
    Dos *d = m->dos; char part[64]; size_t n = 0;
    *drive = d->drive;
    if (s[0] && s[1] == ':') { *drive = (int)upper((unsigned char)s[0]) - 'A'; s += 2; }
    if (*drive < 0 || *drive > 25 || !d->root[*drive][0]) return NO_PATH;
    out[0] = 0;
    if (*s != '\\' && *s != '/') snprintf(out, size, "%s", d->cwd[*drive]);
    n = strlen(out);
    while (*s) {
        size_t k = 0;
        while (*s == '\\' || *s == '/') s++;
        while (*s && *s != '\\' && *s != '/') { if (k < sizeof part - 1) part[k++] = (char)upper437((uint8_t)*s); s++; }
        while (k && part[k - 1] == ' ') k--;
        part[k] = 0;
        if (!k || !strcmp(part, ".")) continue;
        if (!strcmp(part, "..")) { while (n && out[n - 1] != '\\') n--; if (n) n--; out[n] = 0; continue; }
        if (k > 1 && part[k - 1] == '.') part[--k] = 0;
        char *dot = strchr(part, '.');                      // 8.3, as DOS cuts it
        if (dot && dot > part) { char *q = dot; while (q > part && q[-1] == ' ') q--; if (q > part && q != dot) { memmove(q, dot, strlen(dot) + 1); dot = q; } }   // "HIGHSC  .CDM": padded, as in a control block
        if (dot) { char e[5]; snprintf(e, sizeof e, "%.4s", dot); if (dot - part > 8) dot = part + 8; strcpy(dot, e); } else part[8] = 0;
        if (n + strlen(part) + 2 > size || n + strlen(part) + 2 > 128) return NO_PATH;
        n += (size_t)snprintf(out + n, size - n, "%s%s", n ? "\\" : "", part);
    }
    return 0;
}
static int host(Machine *m, const char *dos, char *out, size_t size, bool *there) {      // *there: the last part exists
    int drive, e; char p[160], *s = p;
    if ((e = full(m, dos, &drive, p, sizeof p))) return e;
    snprintf(out, size, "%s", m->dos->root[drive]);
    *there = true;
    while (*s) {
        char *end = strchr(s, '\\'); Name *l; int n, i;
        if (end) *end = 0;
        if (!*there || (n = list(m->dos, out, &l)) < 0) return NO_PATH;
        for (i = 0; i < n && strcmp(l[i].dos, s); i++) ;
        size_t at_ = strlen(out); char fresh[64]; from437(s, fresh, sizeof fresh);
        snprintf(out + at_, size - at_, "/%s", i < n ? l[i].host : fresh);
        *there = i < n;
        unlist(l, n);
        if (!end) break;
        s = end + 1;
        if (!*there) return NO_PATH;
    }
    // a link that leads out of the drive is not followed
    char real[1024], root[1024], up[1024];
    snprintf(up, sizeof up, "%s", out);
    if (!*there) { char *k = strrchr(up, '/'); if (k) *k = 0; }
    size_t rn;
    if (!realpath(up, real) || !realpath(m->dos->root[drive], root) || (rn = strlen(root), strncmp(real, root, rn)) || (real[rn] && real[rn] != '/')) return NO_PATH;
    return 0;
}

// ---- memory: a chain of 16-byte headers: 'M' or 'Z' at the end, owner, paragraphs
static uint8_t *mcb(Machine *m, unsigned s) { return at(m, s, 0); }
static bool chain_ok(const uint8_t *b) { return b[0] == 'M' || b[0] == 'Z'; }
static void join(Machine *m) {
    for (unsigned s = FIRST_MCB;;) {
        uint8_t *b = mcb(m, s); if (b[0] != 'M') return;
        unsigned n = s + get16(b + 3) + 1; uint8_t *c = mcb(m, n);
        if (!get16(b + 1) && chain_ok(c) && !get16(c + 1)) { b[0] = c[0]; put16(b + 3, get16(b + 3) + get16(c + 3) + 1u); } else s = n;
    }
}
static void cut(Machine *m, unsigned s, unsigned want) {    // leaves `want`, the rest free
    uint8_t *b = mcb(m, s); unsigned size = get16(b + 3);
    if (size <= want) return;
    uint8_t *c = mcb(m, s + want + 1);
    memset(c, 0, 16); c[0] = b[0]; put16(c + 3, size - want - 1); b[0] = 'M'; put16(b + 3, want);
}
static unsigned take(Machine *m, unsigned want, unsigned owner, unsigned *most) {
    unsigned best = 0, size = 0;
    join(m); *most = 0;
    for (unsigned s = FIRST_MCB;; s += get16(mcb(m, s) + 3) + 1u) {
        uint8_t *b = mcb(m, s); unsigned n = get16(b + 3);
        if (!chain_ok(b)) return 0;
        if (!get16(b + 1)) {
            if (n > *most) *most = n;
            int how = m->dos->strategy & 3;
            if (n >= want && (!best || how == 2 || (how == 1 && n < size))) { best = s; size = n; }
        }
        if (b[0] == 'Z') break;
    }
    if (!best) return 0;
    if ((m->dos->strategy & 3) == 2 && size > want) { cut(m, best, size - want - 1); best += size - want; } else cut(m, best, want);
    put16(mcb(m, best) + 1, owner);
    return best + 1;
}

// ---- files
static uint8_t *jft(Machine *m) { uint8_t *p = at(m, (unsigned)m->dos->psp, 0); return at(m, get16(p + 0x36), get16(p + 0x34)); }
static unsigned jft_size(Machine *m) { return get16(at(m, (unsigned)m->dos->psp, 0x32)); }
static File *file(Machine *m, unsigned h) {
    if (h >= jft_size(m) || jft(m)[h] >= FILES) return NULL;
    File *f = &m->dos->file[jft(m)[h]];
    return f->used ? f : NULL;
}
static int new_handle(Machine *m, int device_, int fd, const char *name) {
    unsigned h; int f;
    for (h = 0; h < jft_size(m) && jft(m)[h] != 0xFF; h++) ;
    for (f = 0; f < FILES && m->dos->file[f].used; f++) ;
    if (h == jft_size(m) || f == FILES) return -1;
    m->dos->file[f] = (File){ .used = 1, .fd = fd, .device = device_, .owner = m->dos->psp };
    snprintf(m->dos->file[f].host, sizeof m->dos->file[f].host, "%s", name);
    jft(m)[h] = (uint8_t)f;
    return (int)h;
}
static void let_go(File *f) { if (--f->used == 0 && !f->device) close(f->fd); }
static void open_file(Machine *m, const char *name, int flags, bool create, bool fresh, int *action) {
    char h[1200]; bool there; int e, fd, dev = device(name); struct stat st;
    if (dev) { int n = new_handle(m, dev, -1, ""); if (n < 0) { fail(m, NO_HANDLES); return; } set16(m, AX, (unsigned)n); return; }
    size_t len = strlen(name); if (len && (name[len - 1] == '\\' || name[len - 1] == '/')) { fail(m, NO_PATH); return; }        // "SUB\" is no file: PKUNZIP makes the folder when it hears so
    if ((e = host(m, name, h, sizeof h, &there))) { fail(m, e); return; }
    if (!there && !create) { fail(m, NO_FILE); return; }
    if (there && fresh) { fail(m, EXISTS); return; }
    if (there && !stat(h, &st) && !S_ISREG(st.st_mode)) { fail(m, DENIED); return; }
    fd = open(h, flags | O_CLOEXEC | (create ? O_CREAT : 0) | O_NOFOLLOW, 0644);
    if (fd < 0) { fail(m, from_errno()); return; }
    int n = new_handle(m, 0, fd, h);
    if (n < 0) { close(fd); fail(m, NO_HANDLES); return; }
    if (action) *action = !there ? 2 : flags & O_TRUNC ? 3 : 1;
    set16(m, AX, (unsigned)n);
}
static unsigned dos_time(time_t t) { struct tm k; localtime_r(&t, &k); return (unsigned)(k.tm_hour << 11 | k.tm_min << 5 | k.tm_sec / 2); }
static unsigned dos_date(time_t t) { struct tm k; localtime_r(&t, &k); return k.tm_year < 80 ? 0x21u : (unsigned)((k.tm_year - 80) << 9 | (k.tm_mon + 1) << 5 | k.tm_mday); }

// ---- searching
static void to11(const char *s, char *o) {
    memset(o, ' ', 11);
    if (s[0] == '.') { for (int i = 0; s[i] && i < 2; i++) o[i] = '.'; return; }
    for (int i = 0; *s && *s != '.'; s++) { if (*s == '*') { while (i < 8) o[i++] = '?'; } else if (i < 8) o[i++] = (char)upper437((uint8_t)*s); }
    if (*s == '.') { s++; for (int i = 8; *s; s++) { if (*s == '*') { while (i < 11) o[i++] = '?'; } else if (i < 11) o[i++] = (char)upper437((uint8_t)*s); } }
}
static bool fits(const char *pattern, const char *name) { char n[11]; to11(name, n); for (int i = 0; i < 11; i++) if (pattern[i] != '?' && pattern[i] != n[i]) return false; return true; }
static int first_left(Search *s, const Name *l, int n) {      // where the search goes on: 0 and 1 are "." and "..", then the list
    int i = s->next > 2 ? 2 : s->next;
    if (i == 2 && *s->past) while (i < n + 2 && strcmp(l[i - 2].host, s->past) <= 0) i++;
    return i;
}
static void went_past(Search *s, const Name *l, int i) { s->next = i + 1; if (i >= 2) snprintf(s->past, sizeof s->past, "%s", l[i - 2].host); }
static int match(Machine *m, Search *s, char *found, struct stat *st) {      // the next one's attributes; -1: no more, -2: the folder is gone
    Name *l; int n = list(m->dos, s->folder, &l), i;
    if (n < 0) { s->used = false; return -2; }
    int drive_root = 0; for (int d = 0; d < 26; d++) drive_root |= !strcmp(s->folder, m->dos->root[d]);
    for (i = first_left(s, l, n); i < n + 2; i++) {         // "." and ".." first, but in a drive's root
        const char *name = i == 0 ? "." : i == 1 ? ".." : l[i - 2].dos; char h[1400];
        if (i < 2 && drive_root) continue;
        if (!*name || !fits(s->pattern, name)) continue;
        snprintf(h, sizeof h, "%s/%s", s->folder, i < 2 ? "." : l[i - 2].host);
        if (stat(h, st)) continue;
        int attr = S_ISDIR(st->st_mode) ? 0x10 : 0x20;
        if (attr == 0x10 && !(s->attr & 0x10)) continue;
        if (attr != 0x10 && !S_ISREG(st->st_mode)) continue;
        strcpy(found, name); went_past(s, l, i); unlist(l, n);
        return attr;
    }
    unlist(l, n); s->used = false;
    return -1;
}
static void next_match(Machine *m, int slot, int none) {
    Search *s = &m->dos->search[slot]; uint8_t *dta = m->mem + m->dos->dta; char name[13]; struct stat st; int attr = match(m, s, name, &st);
    if (attr < 0) { fail(m, attr == -2 ? NO_PATH : none); return; }
    dta[0] = 3; memcpy(dta + 1, s->pattern, 11); dta[12] = (uint8_t)s->attr; put16(dta + 13, (unsigned)slot); put16(dta + 15, s->stamp & 0xFFFF);
    dta[21] = (uint8_t)attr; put16(dta + 22, dos_time(st.st_mtime)); put16(dta + 24, dos_date(st.st_mtime));
    put32(dta + 26, attr == 0x10 ? 0 : (uint32_t)st.st_size); memset(dta + 30, 0, 13); strcpy((char *)dta + 30, name);
    set16(m, AX, 0);
}
static Search *new_search(Dos *d) {                         // a free one, or the oldest
    int slot = 0;
    for (int i = 0; i < SEARCHES; i++) { if (!d->search[i].used) { slot = i; break; } if (d->search[i].stamp < d->search[slot].stamp) slot = i; }
    memset(&d->search[slot], 0, sizeof d->search[slot]);
    return &d->search[slot];
}
static void find_first(Machine *m, const char *path) {
    Dos *d = m->dos; char dir[160], h[1200]; bool there; int e;
    const char *b = path; for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    snprintf(dir, sizeof dir, "%.*s.", (int)(b - path), path);
    if ((e = host(m, dir, h, sizeof h, &there)) || !there) { fail(m, NO_PATH); return; }
    if ((r16(m, CX) & 0x3F) == 8) { fail(m, NO_MORE); return; }                         // a volume label: none
    Search *s = new_search(d);
    s->used = true; s->stamp = ++d->stamp; s->attr = (int)r16(m, CX); snprintf(s->folder, sizeof s->folder, "%s", h); to11(b, s->pattern);
    next_match(m, (int)(s - d->search), NO_FILE);
}

static const uint8_t SHELL_COM[8] = { 0xCD, 0x2E, 0x74, 0xFC, 0xB4, 0x4C, 0xCD, 0x21 };      // again: int 2Eh; jz again; mov ah,4Ch; int 21h
// ---- programs
static unsigned make_env(Machine *m, const char *const *more, unsigned from, const char *program) {
    char e[4096]; size_t n = 0; unsigned most;
    if (from) { const char *p = (const char *)at(m, from, 0); while (*p && n + strlen(p) + 1 < sizeof e - 200) { size_t k = strlen(p) + 1; memcpy(e + n, p, k); n += k; p += k; } }
    else for (int i = 0; more && more[i]; i++) { size_t k = strlen(more[i]) + 1; if (n + k < sizeof e - 200) { memcpy(e + n, more[i], k); n += k; } }
    if (!n) e[n++] = 0;
    e[n++] = 0; e[n++] = 1; e[n++] = 0;
    n += (size_t)snprintf(e + n, 150, "%s", program) + 1;
    unsigned s = take(m, (unsigned)(n + 15) / 16, 8, &most);
    if (s) memcpy(at(m, s, 0), e, n);
    return s;
}
static void make_psp(Machine *m, unsigned seg, unsigned parent, unsigned env, unsigned end) {
    uint8_t *p = at(m, seg, 0), *old = at(m, parent, 0);
    memset(p, 0, 256);
    p[0] = 0xCD; p[1] = 0x20; put16(p + 2, end); p[5] = 0xCB;
    memcpy(p + 0x0A, m->mem + 0x22 * 4, 12);
    put16(p + 0x16, parent); memset(p + 0x18, 0xFF, 20); put16(p + 0x2C, env); put16(p + 0x32, 20); put16(p + 0x34, 0x18); put16(p + 0x36, seg);
    put16(p + 0x38, 0xFFFF); put16(p + 0x3A, 0xFFFF); p[0x50] = 0xCD; p[0x51] = 0x21; p[0x52] = 0xCB;
    memset(p + 0x5D, ' ', 11); memset(p + 0x6D, ' ', 11); p[0x81] = 13;
    if (parent != seg) {
        const uint8_t *t = at(m, get16(old + 0x36), get16(old + 0x34));
        for (int i = 0; i < 20; i++) if (t[i] < FILES && m->dos->file[t[i]].used) { p[0x18 + i] = t[i]; m->dos->file[t[i]].used++; }
    } else { p[0x18] = p[0x1C] = 0; p[0x19] = p[0x1A] = p[0x1B] = 1; m->dos->file[0].used += 2; m->dos->file[1].used += 3; }
}
// A program whose header asks for an exact amount of memory, not for all there is, asks for the rest itself and may count it: it gets what lies low
// too, as with DOS 5. Not when it is packed by PKLITE or EXEPACK.
static bool asks_exactly(int fd, const uint8_t *head, uint32_t start, uint32_t size) {
    uint8_t b[800]; uint32_t tail = size < 600 ? size : 600;
    if (get16(head + 10) != get16(head + 12) || get16(head + 12) == 0xFFFF) return false;
    ssize_t n = pread(fd, b, 128, 28), k = pread(fd, b + 128, tail, (off_t)(start + size - tail));
    if (n != 128 || k != (ssize_t)tail) return false;
    for (uint32_t i = 0; i + 6 <= 128 + tail; i++) if (!memcmp(b + i, "PKLITE", 6) || !memcmp(b + i, "PKlite", 6) || !memcmp(b + i, "Packed", 6)) return false;
    return true;
}
// loads and enters a program (kind 0), only loads it (1), or an overlay (3)
static void fcb_words(Machine *m, uint8_t *psp, const char *s);
static int load(Machine *m, const char *name, int kind, uint8_t *block, const char *const *env, const uint8_t *tail) {
    Dos *d = m->dos; char h[1200], path[160]; bool there = false; int e, drive, fd = -1; uint8_t head[28]; struct stat st; unsigned most; ssize_t got = 0;
    const char *last = name; for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') last = q + 1;
    e = host(m, name, h, sizeof h, &there);
    bool ours = (e || !there) && kind != 3 && !strcasecmp(last, "COMMAND.COM");
    memset(head, 0, sizeof head); memset(&st, 0, sizeof st);
    if (ours) { st.st_size = 0x200; name = "C:\\COMMAND.COM"; }        // there wherever it is asked for
    else {
        if (e) return e;
        if (!there) return NO_FILE;
        fd = open(h, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return from_errno();
        if (fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); return DENIED; }
        got = read(fd, head, sizeof head);
    }
    bool exe = got >= 24 && ((head[0] == 'M' && head[1] == 'Z') || (head[0] == 'Z' && head[1] == 'M'));
    uint32_t start = exe ? get16(head + 8) * 16u : 0, size = exe ? get16(head + 4) * 512u - (get16(head + 2) ? 512u - get16(head + 2) : 0) : (uint32_t)st.st_size;
    if (exe && size > (uint32_t)st.st_size) size = (uint32_t)st.st_size;
    if (size < start || (!exe && size > 0xFF00) || !size) { close(fd); return BAD_FORMAT; }
    size -= start;
    unsigned image, base, psp = 0, envseg = 0;
    if (kind == 3) { image = get16(block); base = get16(block + 2); }
    else {
        full(m, name, &drive, path + 3, sizeof path - 3); path[0] = (char)('A' + drive); path[1] = ':'; path[2] = '\\';
        unsigned from = block ? get16(block) : 0;
        if (block && !from) from = get16(at(m, (unsigned)d->psp, 0x2C));
        // the memory below USUAL is the program's too, but kept in a block of its own until it ends
        bool low = ours || (exe && asks_exactly(fd, head, start, size));
        unsigned below = 0; join(m);
        for (unsigned s = FIRST_MCB; !low && s < USUAL && chain_ok(mcb(m, s)); s += get16(mcb(m, s) + 3) + 1u) {
            uint8_t *b = mcb(m, s); if (!get16(b + 1) && s + get16(b + 3) > USUAL) { cut(m, s, USUAL - s - 1); put16(b + 1, 8); below = s; }
            if (b[0] == 'Z') break;
        }
        if (!(envseg = make_env(m, env, from, path))) { if (below) put16(mcb(m, below) + 1, 0); if (fd >= 0) close(fd); return NO_MEMORY; }
        unsigned need = 16 + (size + 15) / 16 + (exe ? get16(head + 10) : 16), want = ours ? 0x100 : exe ? 16 + (size + 15) / 16 + get16(head + 12) : 0xFFFF;
        take(m, 0xFFFF, 8, &most);
        if (most < need) { put16(mcb(m, envseg - 1) + 1, 0); if (below) put16(mcb(m, below) + 1, 0); if (fd >= 0) close(fd); return NO_MEMORY; }
        if (want > most || want < need) want = most;
        psp = take(m, want, 8, &most); image = base = psp + 16;
        if (below) put16(mcb(m, below) + 1, psp);
        put16(mcb(m, psp - 1) + 1, psp); put16(mcb(m, envseg - 1) + 1, psp);
        const char *b = strrchr(path, '\\') + 1; for (int i = 0; i < 8; i++) mcb(m, psp - 1)[8 + i] = (uint8_t)(*b && *b != '.' ? *b++ : 0);
        make_psp(m, psp, (unsigned)d->psp, envseg, psp + want);
        uint8_t *p = at(m, psp, 0);
        if (block) { const uint8_t *t = at(m, get16(block + 4), get16(block + 2)); memcpy(p + 0x80, t, 128);
            memcpy(p + 0x5C, at(m, get16(block + 8), get16(block + 6)), 16); memcpy(p + 0x6C, at(m, get16(block + 12), get16(block + 10)), 16); }
        else if (tail) { memcpy(p + 0x80, tail, 128); fcb_words(m, p, (const char *)tail + 1); }
    }
    uint32_t lin = image * 16;
    if (ours) { memset(m->mem + lin, 0, size); memcpy(m->mem + lin, SHELL_COM, sizeof SHELL_COM); }
    else if (lin + size > 0xA0000 || pread(fd, m->mem + lin, size, start) != (ssize_t)size) { close(fd); return BAD_FORMAT; }
    // DOS reads whole blocks of 512 and does not look at how much of the last one the header counts: some protections and packers have their data there (Scream Tracker 2)
    if (exe && kind != 3 && get16(head + 2)) {
        uint32_t whole = get16(head + 4) * 512u - start, room = (get16(mcb(m, psp - 1) + 3) + psp) * 16u - lin; if (whole > room) whole = room;
        if (whole > size && pread(fd, m->mem + lin + size, whole - size, start + size) < 0) { close(fd); return from_errno(); }
    }
    if (exe) for (unsigned i = 0, n = get16(head + 6); i < n; i++) {
        uint8_t r[4];
        if (pread(fd, r, 4, get16(head + 24) + i * 4) != 4) break;
        uint32_t a = lin + get16(r + 2) * 16u + get16(r);
        if (a + 2 <= 0xA0000) put16(m->mem + a, get16(m->mem + a) + base);
    }
    if (fd >= 0) close(fd);
    if (kind == 3) return 0;
    unsigned ss = exe ? image + get16(head + 14) : psp, sp = exe ? get16(head + 16) : ours ? 0xFFE : 0xFFFE, cs = exe ? image + get16(head + 22) : psp, ip = exe ? get16(head + 20) : 0x100;
    if (!exe) put16(at(m, ss, sp), 0);
    if (kind == 1) { put16(at(m, ss, sp - 2), 0); put16(block + 14, sp - 2); put16(block + 16, ss); put16(block + 18, ip); put16(block + 20, cs); }
    else {
        if (d->depth == 16) return NO_MEMORY;
        memcpy(d->parent[d->depth].gpr, m->r.gpr, sizeof m->r.gpr); memcpy(d->parent[d->depth].seg, m->r.seg, sizeof m->r.seg);
        d->parent[d->depth].psp = d->psp; d->parent[d->depth++].dta = d->dta;
        uint8_t *f = at(m, ss, sp - 6);                      // the stub's IRET goes into the program
        put16(f, ip); put16(f + 2, cs); put16(f + 4, 0x0202);
        for (int i = 0; i < 8; i++) set16(m, i, 0);
        set16(m, SP, sp - 6); set16(m, CX, 0xFF); set16(m, DX, psp); set16(m, SI, ip); set16(m, BP, 0x91C);
        m->r.seg[SS] = ss; m->r.seg[DS] = m->r.seg[ES] = psp;
        m->frame = ss * 16 + ((sp - 6) & 0xFFFF);
    }
    if (kind == 1) memcpy(at(m, psp, 0x0A), m->mem + m->frame, 4);         // it ends where it was asked for, unless the debugger says otherwise
    else d->running[d->depth] = (int)psp;
    d->psp = (int)psp; d->dta = psp * 16 + 0x80;
    return 0;
}
static void leave(Machine *m, int code, int kind, unsigned keep) {
    Dos *d = m->dos; unsigned psp = (unsigned)d->psp; uint8_t *p = at(m, psp, 0);
    if (kind != 3) {
        for (unsigned h = 0; h < jft_size(m); h++) { File *f = file(m, h); if (f) let_go(f); }
        for (unsigned s = FIRST_MCB; chain_ok(mcb(m, s)); s += get16(mcb(m, s) + 3) + 1u) { if (get16(mcb(m, s) + 1) == psp) put16(mcb(m, s) + 1, 0); if (mcb(m, s)[0] == 'Z') break; }
        join(m);
    } else cut(m, psp - 1, keep);
    memcpy(m->mem + 0x22 * 4, p + 0x0A, 12);
    d->code = code; d->code_kind = kind;
    unsigned under = get16(p + 0x16);
    if ((int)psp != d->running[d->depth] && (int)under == d->running[d->depth]) {      // a debugger's program: back to the debugger at the address it gave, on the stack of its last call
        const uint8_t *q = at(m, under, 0); unsigned ss = get16(q + 0x30), sp = get16(q + 0x2E); uint8_t *f = at(m, ss, sp);
        memcpy(f, m->mem + 0x22 * 4, 4); put16(f + 4, 0x0202);
        d->psp = (int)under; m->r.seg[SS] = ss; set16(m, SP, sp); m->r.seg[DS] = m->r.seg[ES] = under; m->frame = ss * 16 + sp;
        return;
    }
    if (!d->depth) { m->exit_code = code; m->ended = true; m->wait = true; return; }
    d->depth--;
    memcpy(m->r.gpr, d->parent[d->depth].gpr, sizeof m->r.gpr); memcpy(m->r.seg, d->parent[d->depth].seg, sizeof m->r.seg);
    d->psp = d->parent[d->depth].psp; d->dta = d->parent[d->depth].dta;
    m->frame = (m->r.seg[SS] & 0xFFFF) * 16 + r16(m, SP);
    flag(m, CF, false);                                               // and the one that started it goes on
}
bool dos_start(Machine *m, const char *program, const char *arguments) {
    char ours[300], given[300];                             // in DOS's letters from here on
    if (to437(program, ours, sizeof ours)) program = ours;
    if (arguments && to437(arguments, given, sizeof given)) arguments = given;
    Dos *d = m->dos; uint8_t tail[128] = {0}; const char *c = strrchr(program, '\\'), *asked = program; size_t pl = strlen(program);
    int n = arguments && *arguments ? snprintf((char *)tail + 1, 126, " %s", arguments) : 0;
    if (pl > 4 && !strcasecmp(program + pl - 4, ".BAT")) { n = snprintf((char *)tail + 1, 126, " /C %s %s", program, arguments ? arguments : ""); program = "C:\\COMMAND.COM"; }
    if (n > 125) n = 125;
    tail[0] = (uint8_t)n; tail[1 + n] = 13;
    if (asked[0] && asked[1] == ':') d->drive = (int)upper((unsigned char)asked[0]) - 'A';
    if (d->drive < 0 || d->drive > 25 || !d->root[d->drive][0]) { say(m, "%s: that drive is not there", asked); return false; }
    d->cwd[d->drive][0] = 0;
    if (c && c > asked + 2) snprintf(d->cwd[d->drive], sizeof d->cwd[0], "%.*s", (int)(c - asked - 3), asked + 3);
    cpui386_get_state(m->cpu, &m->r);
    CPUI386_State was = m->r;
    int e = load(m, program, 0, NULL, m->setup.env, tail);
    if (e) { say(m, "%s cannot be started (DOS error %d)", program, e); return false; }
    d->depth = 0; d->running[0] = d->psp;
    for (int i = 0; i < 8; i++) if (m->r.gpr[i] != was.gpr[i]) cpui386_set_gpr(m->cpu, i, m->r.gpr[i]);
    for (int i = 0; i < 6; i++) if (i != CS) cpui386_load_seg(m->cpu, i, (int)m->r.seg[i]);
    memcpy(m->mem + 0xFFFF0, "\xCF", 1);                     // the processor's first instruction: IRET into the program
    return true;
}

// ---- the calls
static const char *name_at(Machine *m, int seg, int reg) { return (const char *)at(m, m->r.seg[seg], r16(m, reg)); }
static int key(Machine *m) {                                 // -1: none yet
    Dos *d = m->dos; int k;
    if (d->extended) { k = d->extended; d->extended = 0; return k; }
    if ((k = bios_key(m, true)) < 0) return -1;
    if (!(k & 255) || (k & 255) == 0xE0) { d->extended = k >> 8; return 0; }
    return k & 255;
}
static bool read_line(Machine *m, int most) {                // true when Enter was pressed
    Dos *d = m->dos; int k;
    while ((k = key(m)) >= 0) {
        if (k == 0) {                                        // F3 and the up arrow: the line before
            int x = key(m); d->extended = 0;
            if ((x == 0x3D || x == 0x48) && d->last[0]) { while (d->line_n) { d->line_n--; bios_putc(m, 8); bios_putc(m, ' '); bios_putc(m, 8); } for (const char *q = d->last; *q && d->line_n < most; q++) { d->line[d->line_n++] = *q; bios_putc(m, (uint8_t)*q); } }
            continue;
        }
        if (k == 27) { while (d->line_n) { d->line_n--; bios_putc(m, 8); bios_putc(m, ' '); bios_putc(m, 8); } continue; }
        if (k == 13) { if (d->line_n) snprintf(d->last, sizeof d->last, "%.*s", d->line_n, d->line); return true; }
        if (k == 8) { if (d->line_n) { d->line_n--; bios_putc(m, 8); bios_putc(m, ' '); bios_putc(m, 8); } continue; }
        if (d->line_n < most && d->line_n < 254) { d->line[d->line_n++] = (char)k; bios_putc(m, k); }
    }
    return false;
}
static void put_out(Machine *m, unsigned h, int c) {
    File *f = file(m, h);
    if (f && !f->device) { uint8_t b = (uint8_t)c; if (write(f->fd, &b, 1) != 1) return; }
    else if (f && f->device != NUL) bios_putc(m, c);
}
// What programs read by the key and line calls comes from handle 0, which COMMAND.COM may have put on a file (<, a pipe). At its end: Ctrl-Z.
static File *typed(Machine *m) { File *f = file(m, 0); return f && (!f->device || f->device == NUL) ? f : NULL; }
static bool typed_left(File *f) { struct stat st; return !f->device && !fstat(f->fd, &st) && lseek(f->fd, 0, SEEK_CUR) < st.st_size; }
static int key_in(Machine *m) { File *f = typed(m); uint8_t b; return !f ? key(m) : !f->device && read(f->fd, &b, 1) == 1 ? b : 26; }
static bool line_in(Machine *m, int most) {
    Dos *d = m->dos; File *f = typed(m); uint8_t b;
    if (!f) return read_line(m, most);
    for (d->line_n = 0; !f->device && read(f->fd, &b, 1) == 1 && b != 13;) if (b != 10 && d->line_n < most && d->line_n < 254) { d->line[d->line_n++] = (char)b; put_out(m, 1, b); }
    return true;
}
static void to_memory(Machine *m, uint32_t to, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; i++) if (to + i >= 0xA0000 && to + i < 0xC0000) vga_mem_write(m->vga, (uint32_t)(to + i - 0xA0000), b[i]); else m->mem[to + i] = b[i];
}
static void read_file(Machine *m) {
    File *f = file(m, r16(m, BX)); unsigned n = r16(m, CX); uint32_t to = m->r.seg[DS] * 16 + r16(m, DX);
    if (!f) { fail(m, BAD_HANDLE); return; }
    if (f->device == NUL) { set16(m, AX, 0); return; }
    if (f->device) {
        if (!read_line(m, 126)) { m->wait = true; return; }
        bios_putc(m, 13); bios_putc(m, 10);
        Dos *d = m->dos; d->line[d->line_n++] = 13; d->line[d->line_n++] = 10;
        if (n > (unsigned)d->line_n) n = (unsigned)d->line_n;
        memcpy(m->mem + to, d->line, n); d->line_n = 0; set16(m, AX, n); return;
    }
    if (to + n > m->mem_size) { fail(m, DENIED); return; }
    if (to + n > 0xA0000 && to < 0xC0000) {                  // straight into video memory
        uint8_t *b = malloc(n); ssize_t k = read(f->fd, b, n);
        if (k > 0) to_memory(m, to, b, (size_t)k);
        free(b); if (k < 0) fail(m, DENIED); else set16(m, AX, (unsigned)k); return;
    }
    ssize_t k = read(f->fd, m->mem + to, n);
    if (k < 0) fail(m, DENIED); else set16(m, AX, (unsigned)k);
}
static void write_file(Machine *m) {
    File *f = file(m, r16(m, BX)); unsigned n = r16(m, CX); const uint8_t *p = at(m, m->r.seg[DS], r16(m, DX));
    if (!f) { fail(m, BAD_HANDLE); return; }
    if (f->device) { if (f->device != NUL) for (unsigned i = 0; i < n; i++) bios_putc(m, p[i]); set16(m, AX, n); return; }
    if (!n) { off_t a = lseek(f->fd, 0, SEEK_CUR); if (ftruncate(f->fd, a)) fail(m, DENIED); else set16(m, AX, 0); return; }
    ssize_t k = write(f->fd, p, n);
    if (k < 0) { if (errno == ENOSPC) set16(m, AX, 0); else fail(m, DENIED); } else set16(m, AX, (unsigned)k);
}
static void directory(Machine *m, int what) {
    char h[1200]; bool there; int e; const char *s = name_at(m, DS, DX); struct stat st;
    if ((e = host(m, s, h, sizeof h, &there))) { fail(m, NO_PATH); return; }
    if (what == 0x39) { if (there || mkdir(h, 0755)) fail(m, DENIED); return; }
    if (!there || stat(h, &st) || !S_ISDIR(st.st_mode)) { fail(m, NO_PATH); return; }
    if (what == 0x3A) { if (rmdir(h)) fail(m, DENIED); return; }
    int drive; char p[160]; full(m, s, &drive, p, sizeof p); snprintf(m->dos->cwd[drive], sizeof m->dos->cwd[0], "%s", p);
}
#include "lfn.h"
#include "fcb.h"
static void int21(Machine *m) {
    Dos *d = m->dos; unsigned f = hi(m, AX), most; int k; char h[1200], h2[1200]; bool there; struct stat st; File *fl;
    if (f >= 0x2F) flag(m, CF, false);
    if (f != 0x50 && f != 0x51 && f != 0x62) { uint8_t *p = at(m, (unsigned)d->psp, 0); put16(p + 0x2E, r16(m, SP)); put16(p + 0x30, m->r.seg[SS]); }     // DOS keeps them there too
    switch (f) {
    case 0x00: leave(m, 0, 0, 0); break;
    case 0x01: case 0x07: case 0x08: if ((k = key_in(m)) < 0) { m->wait = true; break; } setlo(m, AX, (unsigned)k); if (f == 1) put_out(m, 1, k); break;
    case 0x02: put_out(m, 1, (int)lo(m, DX)); setlo(m, AX, lo(m, DX)); break;
    case 0x05: break;
    case 0x06:
        if (lo(m, DX) != 0xFF) { put_out(m, 1, (int)lo(m, DX)); setlo(m, AX, lo(m, DX)); break; }
        k = typed(m) && !typed_left(typed(m)) ? -1 : key_in(m); flag(m, ZF, k < 0); setlo(m, AX, k < 0 ? 0 : (unsigned)k); break;
    case 0x09: for (const char *s = name_at(m, DS, DX); *s != '$'; s++) put_out(m, 1, (uint8_t)*s); setlo(m, AX, '$'); break;
    case 0x0A: { uint8_t *b = at(m, m->r.seg[DS], r16(m, DX)); if (!line_in(m, b[0] - 1)) { m->wait = true; break; }
        b[1] = (uint8_t)d->line_n; memcpy(b + 2, d->line, (size_t)d->line_n); b[2 + d->line_n] = 13; d->line_n = 0; put_out(m, 1, 13); break; }
    case 0x0B: setlo(m, AX, typed(m) ? (typed_left(typed(m)) ? 0xFF : 0) : d->extended || bios_key(m, false) >= 0 ? 0xFF : 0); break;
    case 0x0C: if (!d->emptied) { while (!typed(m) && bios_key(m, true) >= 0) ; d->extended = 0; } k = (int)lo(m, AX);
        if (k == 1 || k == 6 || k == 7 || k == 8 || k == 10) { sethi(m, AX, (unsigned)k); int21(m); } else setlo(m, AX, 0);
        d->emptied = m->wait; break;
    case 0x0D: break;
    case 0x0E: if (lo(m, DX) < 26 && d->root[lo(m, DX)][0]) d->drive = (int)lo(m, DX); setlo(m, AX, 26); break;
    case 0x19: setlo(m, AX, (unsigned)d->drive); break;
    case 0x1A: d->dta = m->r.seg[DS] * 16 + r16(m, DX); break;
    case 0x25:
        if (!lo(m, AX) && (m->r.seg[DS] & 0xFFFF) != ROM_SEG) { put16(at(m, ROM_SEG, DIVIDE_TARGET), r16(m, DX)); put16(at(m, ROM_SEG, DIVIDE_TARGET + 2), m->r.seg[DS]); break; }    // ours looks first (bios.c)
        if (!lo(m, AX)) put32(at(m, ROM_SEG, DIVIDE_TARGET), 0);
        put16(m->mem + lo(m, AX) * 4, r16(m, DX)); put16(m->mem + lo(m, AX) * 4 + 2, m->r.seg[DS]); break;
    case 0x26: memcpy(at(m, r16(m, DX), 0), at(m, (unsigned)d->psp, 0), 256); break;
    case 0x29: set16(m, SI, r16(m, SI) + (unsigned)fcb_name(m, name_at(m, DS, SI), at(m, m->r.seg[ES], r16(m, DI)), lo(m, AX), &most)); setlo(m, AX, most); break;
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x21: case 0x22: case 0x23: case 0x24: case 0x27: case 0x28: fcb_call(m, f); break;
    case 0x2A: { time_t t = time(NULL); struct tm x; localtime_r(&t, &x); set16(m, CX, (unsigned)x.tm_year + 1900); set16(m, DX, (unsigned)((x.tm_mon + 1) << 8 | x.tm_mday)); setlo(m, AX, (unsigned)x.tm_wday); break; }
    case 0x2C: { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); struct tm x; localtime_r(&t.tv_sec, &x); set16(m, CX, (unsigned)(x.tm_hour << 8 | x.tm_min)); set16(m, DX, (unsigned)(x.tm_sec << 8 | t.tv_nsec / 10000000)); break; }
    case 0x2B: case 0x2D: setlo(m, AX, 0xFF); break;                  // the device's own clock is not set
    case 0x2E: break;
    case 0x2F: m->r.seg[ES] = d->dta >> 4 & 0xF000; set16(m, BX, d->dta - m->r.seg[ES] * 16); if (d->dta - m->r.seg[ES] * 16 > 0xFFFF) { m->r.seg[ES] = d->dta >> 4; set16(m, BX, d->dta & 15); } break;
    case 0x30: set16(m, AX, 0x0005); set16(m, BX, 0xFF00); set16(m, CX, 0); break;
    case 0x31: leave(m, (int)lo(m, AX), 3, r16(m, DX)); break;
    case 0x33: k = (int)lo(m, AX); if (k == 0 || k == 1) setlo(m, DX, 0); else if (k == 5) setlo(m, DX, 3); else if (k == 6) { set16(m, BX, 0x0005); set16(m, DX, 0); } break;
    case 0x34: m->r.seg[ES] = 0x0060; set16(m, BX, 0x01); break;
    case 0x35:
        if (!lo(m, AX) && get32(at(m, ROM_SEG, DIVIDE_TARGET))) { set16(m, BX, get16(at(m, ROM_SEG, DIVIDE_TARGET))); m->r.seg[ES] = get16(at(m, ROM_SEG, DIVIDE_TARGET + 2)); break; }
        set16(m, BX, get16(m->mem + lo(m, AX) * 4)); m->r.seg[ES] = get16(m->mem + lo(m, AX) * 4 + 2); break;
    case 0x36: { struct statvfs v; k = lo(m, DX) ? (int)lo(m, DX) - 1 : d->drive;
        if (k > 25 || !d->root[k][0] || statvfs(d->root[k], &v)) { set16(m, AX, 0xFFFF); break; }
        unsigned long long left = (unsigned long long)v.f_bavail * v.f_frsize / 32768; set16(m, AX, 64); set16(m, CX, 512); set16(m, DX, 0xFFFE); set16(m, BX, left > 0xFFFE ? 0xFFFE : (unsigned)left); break; }
    case 0x37: if (lo(m, AX) == 0) setlo(m, DX, '/'); setlo(m, AX, 0); break;
    case 0x38: { uint8_t *b = at(m, m->r.seg[DS], r16(m, DX)); if (r16(m, DX) == 0xFFFF) break; memset(b, 0, 34); b[2] = '$'; b[7] = ','; b[9] = '.'; b[11] = '-'; b[13] = ':'; b[16] = 2; put16(b + 18, STUB(0x1C)); put16(b + 20, ROM_SEG); b[22] = ','; set16(m, BX, 1); set16(m, AX, 1); break; }
    case 0x39: case 0x3A: case 0x3B: directory(m, (int)f); break;
    case 0x3C: open_file(m, name_at(m, DS, DX), O_RDWR | O_TRUNC, true, false, NULL); break;
    case 0x5B: open_file(m, name_at(m, DS, DX), O_RDWR | O_TRUNC, true, true, NULL); break;
    case 0x3D: k = (int)lo(m, AX) & 7; if (k > 2) { fail(m, 12); break; } open_file(m, name_at(m, DS, DX), k == 0 ? O_RDONLY : k == 1 ? O_WRONLY : O_RDWR, false, false, NULL); break;
    case 0x6C: { int act = 0; k = (int)r16(m, BX) & 7; bool make = r16(m, DX) >> 4 & 1; unsigned old = r16(m, DX) & 15;
        open_file(m, name_at(m, DS, SI), (k == 0 && !make ? O_RDONLY : k == 1 ? O_WRONLY : O_RDWR) | (old == 2 ? O_TRUNC : 0), make, old == 0, &act); if (act) set16(m, CX, (unsigned)act); break; }
    case 0x3E: if (!(fl = file(m, r16(m, BX)))) { fail(m, BAD_HANDLE); break; } let_go(fl); jft(m)[r16(m, BX)] = 0xFF; break;
    case 0x3F: read_file(m); break;
    case 0x40: write_file(m); break;
    case 0x41: if ((k = host(m, name_at(m, DS, DX), h, sizeof h, &there))) { fail(m, k); break; } if (!there) fail(m, NO_FILE); else if (stat(h, &st) || S_ISDIR(st.st_mode) || unlink(h)) fail(m, DENIED); break;
    case 0x42: { if (!(fl = file(m, r16(m, BX)))) { fail(m, BAD_HANDLE); break; } if (fl->device) { set16(m, AX, 0); set16(m, DX, 0); break; }
        if (lo(m, AX) > 2) { fail(m, BAD_FUNCTION); break; }
        off_t a = lseek(fl->fd, (int32_t)(r16(m, CX) << 16 | r16(m, DX)), lo(m, AX) == 0 ? SEEK_SET : lo(m, AX) == 1 ? SEEK_CUR : SEEK_END);
        if (a < 0) { fail(m, 25); break; } set16(m, AX, (unsigned)a & 0xFFFF); set16(m, DX, (unsigned)(a >> 16)); break; }
    case 0x43: if ((k = host(m, name_at(m, DS, DX), h, sizeof h, &there))) { fail(m, k); break; } if (!there || stat(h, &st)) { fail(m, NO_FILE); break; }
        if (!lo(m, AX)) { set16(m, CX, S_ISDIR(st.st_mode) ? 0x10 : 0x20); set16(m, AX, r16(m, CX)); } break;
    case 0x44: k = (int)lo(m, AX);
        if (k == 8 || k == 9 || k == 14) { unsigned dr = lo(m, BX) ? lo(m, BX) - 1 : (unsigned)d->drive; if (dr > 25 || !d->root[dr][0]) { fail(m, BAD_DRIVE); break; } if (k == 8) set16(m, AX, 1); else if (k == 9) set16(m, DX, 0); else setlo(m, AX, 0); break; }
        if (k == 13) {                                      // a disk's parameters: a fixed disk of 1023 cylinders, 16 heads and 63 sectors
            unsigned dr = lo(m, BX) ? lo(m, BX) - 1 : (unsigned)d->drive; if (dr > 25 || !d->root[dr][0]) { fail(m, BAD_DRIVE); break; }
            if (r16(m, CX) != 0x0860) { fail(m, BAD_FUNCTION); break; }
            uint8_t *p = at(m, m->r.seg[DS], r16(m, DX)); memset(p + 1, 0, 37);                                                     // its first byte is the program's
            p[1] = 5; p[2] = 1; put16(p + 4, 1023);
            put16(p + 7, 512); p[9] = 32; put16(p + 10, 1); p[12] = 2; put16(p + 13, 512); p[17] = 0xF8; put16(p + 18, 252); put16(p + 20, 63); put16(p + 22, 16); put32(p + 24, 63); put32(p + 28, 1023u * 16 * 63 - 63);
            break;
        }
        if (k > 7) { fail(m, BAD_FUNCTION); break; }
        if (!(fl = file(m, r16(m, BX)))) { fail(m, BAD_HANDLE); break; }
        if (k == 0) { set16(m, DX, fl->device == NUL ? 0x80C4 : fl->device == EMM ? 0xC080 : fl->device ? 0x80D3 : 0x0002); set16(m, AX, r16(m, DX)); } else if (k == 1) break;
        else if (k == 6) setlo(m, AX, fl->device ? (bios_key(m, false) >= 0 ? 0xFF : 0) : 0xFF); else if (k == 7) setlo(m, AX, 0xFF); else if (k == 2 && fl->device == EMM) set16(m, AX, 0); else fail(m, BAD_FUNCTION);
        break;
    case 0x45: case 0x46: {
        if (!(fl = file(m, r16(m, BX)))) { fail(m, BAD_HANDLE); break; } unsigned to = r16(m, CX);
        if (f == 0x45) { for (to = 0; to < jft_size(m) && jft(m)[to] != 0xFF; to++) ; if (to == jft_size(m)) { fail(m, NO_HANDLES); break; } set16(m, AX, to); }
        else { if (to >= jft_size(m)) { fail(m, BAD_HANDLE); break; } if (to == r16(m, BX)) break; File *o = file(m, to); if (o) let_go(o); }
        jft(m)[to] = jft(m)[r16(m, BX)]; fl->used++; break; }
    case 0x47: k = lo(m, DX) ? (int)lo(m, DX) - 1 : d->drive; if (k > 25 || !d->root[k][0]) { fail(m, BAD_DRIVE); break; } snprintf((char *)at(m, m->r.seg[DS], r16(m, SI)), 64, "%s", d->cwd[k]); set16(m, AX, 0x0100); break;
    case 0x48: { unsigned s = take(m, r16(m, BX), (unsigned)d->psp, &most); if (!s) { set16(m, BX, most); fail(m, NO_MEMORY); } else set16(m, AX, s); break; }
    case 0x49: { unsigned s = (m->r.seg[ES] & 0xFFFF) - 1; if (!chain_ok(mcb(m, s))) { fail(m, BAD_BLOCK); break; } put16(mcb(m, s) + 1, 0); break; }
    case 0x4A: { unsigned s = (m->r.seg[ES] & 0xFFFF) - 1, want = r16(m, BX); uint8_t *b = mcb(m, s); if (!chain_ok(b)) { fail(m, BAD_BLOCK); break; }
        unsigned owner = get16(b + 1); put16(b + 1, 8); join(m);
        if (b[0] == 'M' && want > get16(b + 3)) { uint8_t *c = mcb(m, s + get16(b + 3) + 1u); if (chain_ok(c) && !get16(c + 1)) { b[0] = c[0]; put16(b + 3, get16(b + 3) + get16(c + 3) + 1u); } }
        put16(b + 1, owner); if (want > get16(b + 3)) { set16(m, BX, get16(b + 3)); fail(m, NO_MEMORY); break; } cut(m, s, want); join(m); break; }
    case 0x4B: k = (int)lo(m, AX); if (k != 0 && k != 1 && k != 3) { fail(m, BAD_FUNCTION); break; } { char p[128]; snprintf(p, sizeof p, "%s", name_at(m, DS, DX)); if (getenv("MACHINE_TRACE")) { const uint8_t *b_ = at(m, m->r.seg[ES], r16(m, BX)), *t_ = at(m, get16(b_ + 4), get16(b_ + 2)); fprintf(stderr, "starts %s with %.*s\n", p, t_[0], (const char *)t_ + 1); } if ((k = load(m, p, k, at(m, m->r.seg[ES], r16(m, BX)), NULL, NULL))) fail(m, k); } break;
    case 0x4C: leave(m, (int)lo(m, AX), 0, 0); break;
    case 0x4D: set16(m, AX, (unsigned)(d->code | d->code_kind << 8)); d->code = d->code_kind = 0; break;
    case 0x4E: find_first(m, name_at(m, DS, DX)); break;
    case 0x4F: { const uint8_t *t = m->mem + d->dta; unsigned s = get16(t + 13); if (s >= SEARCHES || !d->search[s].used || (d->search[s].stamp & 0xFFFF) != get16(t + 15)) fail(m, NO_MORE); else next_match(m, (int)s, NO_MORE); break; }
    case 0x50: d->psp = (int)r16(m, BX); break;
    case 0x51: case 0x62: set16(m, BX, (unsigned)d->psp); break;
    case 0x52: m->r.seg[ES] = 0x0060; set16(m, BX, 0x26); break;
    case 0x54: setlo(m, AX, 0); break;
    case 0x55: { unsigned n = r16(m, DX); make_psp(m, n, (unsigned)d->psp, get16(at(m, (unsigned)d->psp, 0x2C)), r16(m, SI)); d->psp = (int)n; break; }
    case 0x56: { bool t2; if ((k = host(m, name_at(m, DS, DX), h, sizeof h, &there)) || (k = host(m, name_at(m, ES, DI), h2, sizeof h2, &t2))) { fail(m, k); break; }
        if (!there) fail(m, NO_FILE); else if (t2 && strcmp(h, h2)) fail(m, DENIED); else if (!moved(d, h, h2)) fail(m, from_errno()); break; }
    case 0x57: if (!(fl = file(m, r16(m, BX)))) { fail(m, BAD_HANDLE); break; } k = (int)lo(m, AX);        // 4 to 7, Windows 95's: the last use and the making, which are given and not set
        if (k > 7 || k == 2 || k == 3) { fail(m, BAD_FUNCTION); break; }
        if (!(k & 1)) { time_t t = time(NULL); if (!fl->device && !fstat(fl->fd, &st)) t = st.st_mtime; set16(m, CX, dos_time(t)); set16(m, DX, dos_date(t)); }
        else if (k == 1 && !fl->device) { struct tm x = { .tm_sec = (int)(r16(m, CX) & 31) * 2, .tm_min = (int)(r16(m, CX) >> 5 & 63), .tm_hour = (int)(r16(m, CX) >> 11), .tm_mday = (int)(r16(m, DX) & 31), .tm_mon = (int)(r16(m, DX) >> 5 & 15) - 1, .tm_year = (int)(r16(m, DX) >> 9) + 80, .tm_isdst = -1 };
            struct timespec w[2]; w[0].tv_sec = w[1].tv_sec = mktime(&x); w[0].tv_nsec = w[1].tv_nsec = 0; futimens(fl->fd, w); } break;
    case 0x58: if (lo(m, AX) == 0) set16(m, AX, (unsigned)d->strategy); else if (lo(m, AX) == 1) d->strategy = (int)r16(m, BX); else if (lo(m, AX) == 2) setlo(m, AX, 0); else fail(m, BAD_FUNCTION); break;
    case 0x59: set16(m, AX, (unsigned)d->error); set16(m, BX, 0x0101); sethi(m, CX, 1); break;
    case 0x5A: { char *p = (char *)at(m, m->r.seg[DS], r16(m, DX)); size_t n = strlen(p); if (n && p[n - 1] != '\\' && p[n - 1] != '/') p[n++] = '\\';
        for (k = 0; k < 1000; k++) { snprintf(p + n, 13, "TMP%05X", (unsigned)(++d->stamp * 7919u) & 0xFFFFF); if (host(m, p, h, sizeof h, &there) || !there) break; } open_file(m, p, O_RDWR, true, true, NULL); break; }
    case 0x60: { int dr; char p[160]; if ((k = full(m, name_at(m, DS, SI), &dr, p, sizeof p))) { fail(m, k); break; } sprintf((char *)at(m, m->r.seg[ES], r16(m, DI)), "%c:\\%.120s", 'A' + dr, p); set16(m, AX, 0); break; }
    case 0x63: m->r.seg[DS] = 0x0060; set16(m, SI, 0); setlo(m, AX, 0); break;
    case 0x5C: break;                                                 // file locking: one machine, one program
    case 0x5D: case 0x5E: case 0x5F: fail(m, BAD_FUNCTION); break;    // no network
    case 0x65: fail(m, NO_FILE); break;
    case 0x66: set16(m, BX, 437); set16(m, DX, 437); break;
    case 0x67: { unsigned n = r16(m, BX); if (n > 255) { fail(m, NO_HANDLES); break; } if (n <= jft_size(m)) break;
        unsigned s = take(m, (n + 15) / 16, (unsigned)d->psp, &most); if (!s) { fail(m, NO_MEMORY); break; } uint8_t *t = at(m, s, 0), *p = at(m, (unsigned)d->psp, 0);
        memset(t, 0xFF, n); memcpy(t, jft(m), jft_size(m)); put16(p + 0x32, n); put16(p + 0x34, 0); put16(p + 0x36, s); break; }
    case 0x68: case 0x6A: if ((fl = file(m, r16(m, BX)))) { if (!fl->device) fsync(fl->fd); } else fail(m, BAD_HANDLE); break;
    case 0x71: lfn_call(m); break;
    case 0xFF: break;                                       // DOS/32A asks whether another of it is there
    default: say(m, "DOS call %02Xh is not there", f); setlo(m, AX, 0); if (f >= 0x2F) fail(m, BAD_FUNCTION);
    }
}
#include "shell.h"
void dos_call(Machine *m, int n) {
    switch (n) {
    case 0x2E: shell_step(m); break;
    case 0x20: leave(m, 0, 0, 0); break;
    case 0x21: int21(m); break;
    case 0x27: leave(m, 0, 3, (r16(m, DX) + 15) / 16); break;
    case 0x28: break;
    case 0x29: bios_putc(m, (int)lo(m, AX)); break;
    }
}
Dos *dos_new(Machine *m) {
    Dos *d = calloc(1, sizeof *d);
    d->drive = 2;
    snprintf(d->root[2], sizeof d->root[2], "%s", m->setup.drive_c ? m->setup.drive_c : ".");
    if (m->setup.drive_d) snprintf(d->root[3], sizeof d->root[3], "%s", m->setup.drive_d);
    d->file[0] = (File){ .used = 1, .fd = -1, .device = IN };
    d->file[1] = (File){ .used = 1, .fd = -1, .device = OUT };
    uint8_t *b = m->mem + FIRST_MCB * 16;
    // the command interpreter's place: a block that owns itself, as programs that look for their first parent expect
    b[0] = 'M'; put16(b + 1, SHELL); put16(b + 3, LOW_END - FIRST_MCB - 1); memcpy(b + 8, "COMMAND", 7);
    b = m->mem + LOW_END * 16;
    b[0] = 'Z'; put16(b + 1, 0); put16(b + 3, TOP_SEG - LOW_END - 1);
    put16(m->mem + 0x600 + 0x24, FIRST_MCB);                          // just below the list of lists: the first block
    static const uint8_t nul[] = { 0xFF, 0xFF, 0xFF, 0xFF, 4, 0x80, 0x5A, 0, 0x5A, 0, 'N', 'U', 'L', ' ', ' ', ' ', ' ', ' ', 0xCB };
    m->mem[0x626 + 0x21] = 26; memcpy(m->mem + 0x626 + 0x22, nul, sizeof nul);          // in the list of lists: the drives' number, and the device drivers, of which NUL is the first and the only one
    m->dos = d;
    make_psp(m, SHELL, SHELL, 0, LOW_END); d->psp = SHELL; d->dta = SHELL * 16 + 0x80;
    return d;
}
void dos_free(Dos *d) { if (!d) return; shells_free(d);
    while (d->folders) { Folder *f = d->folders; d->folders = f->next; unlist(f->name, f->n); free(f->path); free(f); }
    for (int i = 0; i < FILES; i++) if (d->file[i].used && !d->file[i].device) close(d->file[i].fd);
    for (int i = 0; i < BLOCKS; i++) if (d->block[i].used && !d->block[i].device) close(d->block[i].fd);
    free(d); }
