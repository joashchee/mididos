// COMMAND.COM, our own: a part of dos.c. It is there when a program starts COMMAND.COM and no such file is on its drive. The program in memory only
// says INT 2Eh again and again; each time one line is done here. Batch files, the usual inner commands, programs along PATH, < > >> and |.
#include <fnmatch.h>


typedef struct Batch { char *text, *at; char args[10][128]; int shifted; bool loop; struct Batch *under; } Batch;           // loop: made by FOR, a line for each round
struct Shell { int psp; Batch *batch; bool prompt, echo, once, asked, paused; int code; char line[256]; struct Shell *under; int saved[2]; char *rest; int pipe; };         // what handles 0 and 1 were; after a |: what comes, and what it will read

static void out_text(Machine *m, const char *s) { for (; *s; s++) put_out(m, 1, (uint8_t)*s); }
static void out_line(Machine *m, const char *s) { out_text(m, s); out_text(m, "\r\n"); }
static char *env_of(Machine *m) { return (char *)at(m, get16(at(m, (unsigned)m->dos->psp, 0x2C)), 0); }
static const char *env_get(Machine *m, const char *name) {
    size_t n = strlen(name);
    if (!get16(at(m, (unsigned)m->dos->psp, 0x2C))) return "";
    for (const char *e = env_of(m); *e; e += strlen(e) + 1) if (!strncasecmp(e, name, n) && e[n] == '=') return e + n + 1;
    return "";
}
static bool env_set(Machine *m, const char *name, const char *value) {
    unsigned seg = get16(at(m, (unsigned)m->dos->psp, 0x2C)); char all[4096]; size_t n = 0, k = strlen(name);
    if (!seg) return false;
    size_t room = get16(mcb(m, seg - 1) + 3) * 16u;
    for (const char *e = env_of(m); *e; e += strlen(e) + 1) if (strncasecmp(e, name, k) || e[k] != '=') { size_t l = strlen(e) + 1; if (n + l < sizeof all) { memcpy(all + n, e, l); n += l; } }
    if (*value) { if (n + k + strlen(value) + 3 > room || n + k + strlen(value) + 3 > sizeof all) return false; n += (size_t)sprintf(all + n, "%s=%s", name, value) + 1; for (char *c = all + n - strlen(value) - k - 2; *c != '='; c++) *c = (char)upper437((uint8_t)*c); }
    all[n++] = 0;
    memcpy(env_of(m), all, n);
    return true;
}
static void batch_end(Shell *s) { Batch *b = s->batch; if (!b) return; s->batch = b->under; free(b->text); free(b); }
static bool batch_start(Machine *m, Shell *s, const char *name, const char *args) {
    char h[1200]; bool there; struct stat st;
    if (host(m, name, h, sizeof h, &there) || !there || stat(h, &st) || !S_ISREG(st.st_mode) || st.st_size > 1 << 20) return false;
    FILE *f = fopen(h, "rb"); if (!f) return false;
    Batch *b = calloc(1, sizeof *b); b->text = calloc(1, (size_t)st.st_size + 1); size_t got = fread(b->text, 1, (size_t)st.st_size, f); fclose(f);
    b->text[got] = 0; char *end = strchr(b->text, 26); if (end) *end = 0;
    b->at = b->text; snprintf(b->args[0], 128, "%s", name);
    for (int i = 1; i < 10; i++) { while (*args && strchr(" ,;=\t", *args)) args++; int k = 0; while (*args && !strchr(" ,;=\t", *args)) { if (k < 127) b->args[i][k++] = *args; args++; } }
    b->under = s->batch; s->batch = b;
    return true;
}
static bool batch_line(Machine *m, Shell *s, char *out, size_t size) {          // the next, its %1 and %NAME% put in
    Batch *b = s->batch; char raw[512]; size_t n = 0, k = 0;
    if (!*b->at) return false;
    while (*b->at && *b->at != '\n') { if (*b->at != '\r' && n < sizeof raw - 1) raw[n++] = *b->at; b->at++; }
    if (*b->at) b->at++;
    raw[n] = 0;
    for (char *p = raw; *p && k < size - 1; p++) {
        if (*p != '%') { out[k++] = *p; continue; }
        if (p[1] == '%') { out[k++] = '%'; p++; continue; }
        if (p[1] >= '0' && p[1] <= '9') { int i = p[1] - '0' + b->shifted; p++; k += (size_t)snprintf(out + k, size - k, "%s", i < 10 ? b->args[i] : ""); if (k > size - 1) k = size - 1; continue; }
        char *e = strchr(p + 1, '%'); if (!e) continue;
        *e = 0; k += (size_t)snprintf(out + k, size - k, "%s", env_get(m, p + 1)); if (k > size - 1) k = size - 1; p = e;
    }
    out[k] = 0;
    return true;
}
static bool batch_goto(Shell *s, const char *label) {
    while (s->batch && s->batch->loop) batch_end(s);
    Batch *b = s->batch; if (!b) return false;
    while (*label == ':' || *label == ' ') label++;
    size_t n = strcspn(label, " \t");
    for (char *p = b->text; *p;) {
        char *q = p; while (*q == ' ' || *q == '\t') q++;
        if (*q == ':' && !strncasecmp(q + 1, label, n) && strchr(" \t\r\n", q[1 + n])) { while (*p && *p != '\n') p++; b->at = *p ? p + 1 : p; return true; }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    return false;
}
// each file a pattern names, in its folder; false when the folder is not there
static bool each_file(Machine *m, const char *pattern, bool folders, void (*f)(Machine *, const char *host_name, const char *dos, struct stat *, void *), void *o) {
    char dir[160], h[1200], p[11], full_[1400]; bool there; Name *l; struct stat st; const char *b = pattern;
    for (const char *q = pattern; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    snprintf(dir, sizeof dir, "%.*s.", (int)(b - pattern), pattern);
    if (host(m, dir, h, sizeof h, &there) || !there) return false;
    to11(*b ? b : "*.*", p); int n = list(m->dos, h, &l); if (n < 0) return false;
    for (int i = 0; i < n; i++) { if (!l[i].dos[0] || !fits(p, l[i].dos)) continue; snprintf(full_, sizeof full_, "%s/%s", h, l[i].host); if (!stat(full_, &st) && (S_ISREG(st.st_mode) || (folders && S_ISDIR(st.st_mode)))) f(m, full_, l[i].dos, &st, o); }
    unlist(l, n);
    return true;
}
static void dir_one(Machine *m, const char *h, const char *dos, struct stat *st, void *o) {
    char t[100]; struct tm k; localtime_r(&st->st_mtime, &k); const char *e = strchr(dos, '.'); int n = e ? (int)(e - dos) : (int)strlen(dos);
    if (S_ISDIR(st->st_mode)) snprintf(t, sizeof t, "%-8.*s %-3s  <DIR>       %02d-%02d-%02d %2d:%02d", n, dos, e ? e + 1 : "", k.tm_mon + 1, k.tm_mday, k.tm_year % 100, k.tm_hour, k.tm_min);
    else snprintf(t, sizeof t, "%-8.*s %-3s %12lld  %02d-%02d-%02d %2d:%02d", n, dos, e ? e + 1 : "", (long long)st->st_size, k.tm_mon + 1, k.tm_mday, k.tm_year % 100, k.tm_hour, k.tm_min);
    out_text(m, t); char ln[260]; Name f = {.host = strrchr(h, '/') + 1}; snprintf(f.dos, sizeof f.dos, "%s", dos); const char *l = long_name(&f, ln);                 // and its long name, when it is another
    if (strcmp(l, dos)) { out_text(m, "  "); snprintf(t, sizeof t, "%.36s", l); out_text(m, t); }
    out_line(m, ""); ++*(int *)o;
}
static void count_one(Machine *m, const char *h, const char *dos, struct stat *st, void *o) { (void)m; (void)h; (void)dos; (void)st; ++*(int *)o; }
static void del_one(Machine *m, const char *h, const char *dos, struct stat *st, void *o) { (void)m; (void)dos; (void)st; if (!unlink(h)) ++*(int *)o; }
typedef struct { const char *to; int n; } Copy;
static bool copy_to(Machine *m, const char *from, const char *dos_to, bool add) {
    char h[1200]; bool there; struct stat a, b;
    if (host(m, dos_to, h, sizeof h, &there) || (there && (stat(h, &b) || !S_ISREG(b.st_mode) || (!stat(from, &a) && a.st_ino == b.st_ino && a.st_dev == b.st_dev)))) return false;
    int i = open(from, O_RDONLY | O_NOFOLLOW), o = open(h, O_WRONLY | O_CREAT | (add ? O_APPEND : O_TRUNC) | O_NOFOLLOW, 0644); char buf[16384]; ssize_t n = -1;
    if (i >= 0 && o >= 0) while ((n = read(i, buf, sizeof buf)) > 0) if (write(o, buf, (size_t)n) != n) { n = -1; break; }
    if (i >= 0) close(i);
    if (o >= 0) close(o);
    return !n;
}
static void copy_one(Machine *m, const char *h, const char *dos, struct stat *st, void *o) {
    Copy *c = o; char to[200], t[1200]; bool there; struct stat s; (void)st;
    bool folder = !host(m, c->to, t, sizeof t, &there) && there && !stat(t, &s) && S_ISDIR(s.st_mode);
    size_t n = strlen(c->to); if (n > 100) return;
    if (folder) snprintf(to, sizeof to, "%s%s%s", c->to, n && !strchr("\\/:", c->to[n - 1]) ? "\\" : "", dos); else snprintf(to, sizeof to, "%s", c->to);
    if (copy_to(m, h, to, false)) { out_line(m, dos); c->n++; }
}
static char *word(char **p) { while (**p && strchr(" \t,;=", **p)) ++*p; char *w = *p; while (**p && !strchr(" \t,;=", **p)) ++*p; if (**p) *(*p)++ = 0; return w; }

static bool find_file(Machine *m, const char *name, char *out, size_t size) {
    static const char *const ends[] = {".COM", ".EXE", ".BAT"}; const char *path = env_get(m, "PATH"), *b = name; char h[1200], t[200]; bool there; struct stat st;
    for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    if (!*b || strchr(b, '*') || strchr(b, '?')) return false;
    for (bool first = true;; first = false) {
        char dir[130] = "";
        if (!first) { if (b != name) return false; while (*path == ';') path++; if (!*path) return false; size_t n = strcspn(path, ";"); snprintf(dir, sizeof dir, "%.*s%s", (int)(n > 120 ? 120 : n), path, path[n - 1] == '\\' ? "" : "\\"); path += n; }
        for (int i = 0; i < 3; i++) {
            if (strchr(b, '.')) { if (i) break; snprintf(t, sizeof t, "%s%s", dir, name); } else snprintf(t, sizeof t, "%s%s%s", dir, name, ends[i]);
            if (!host(m, t, h, sizeof h, &there) && there && !stat(h, &st) && S_ISREG(st.st_mode)) { snprintf(out, size, "%s", t); return true; }
        }
    }
}
static bool find_program(Machine *m, const char *name, char *out, size_t size) {
    if (find_file(m, name, out, size)) return true;
    const char *b = name; for (const char *q = name; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    if (strcasecmp(b, "COMMAND") && strcasecmp(b, "COMMAND.COM")) return false;
    snprintf(out, size, "C:\\COMMAND.COM");                         // ours: load() has it
    return true;
}
typedef struct { char v, dir[130]; const char *go; char *text; size_t n; } For;
static void for_round(Machine *m, const char *h, const char *dos, struct stat *st, void *o) {       // the command with this round's name in it; a % is doubled, for the batch it goes into
    For *f = o; (void)m; (void)h; (void)st; size_t most = strlen(f->go) * (strlen(f->dir) + strlen(dos) + 2) + 2;
    if (f->n + most > 1 << 20) return;
    f->text = realloc(f->text, f->n + most); char *q = f->text + f->n;
    for (const char *p = f->go; *p; p++) if (*p == '%' && p[1] == f->v) { q += sprintf(q, "%s%s", f->dir, dos); p++; } else { if (*p == '%') *q++ = '%'; *q++ = *p; }
    *q++ = '\n'; *q = 0; f->n = (size_t)(q - f->text);
}
// one command. True: a program was started, and the shell goes on when it is done.
static bool run_line(Machine *m, Shell *s, char *line) {
    Dos *d = m->dos; char *p = line, h[1200], t[200]; bool there; int n = 0;
    while (*p == ' ' || *p == '\t' || *p == '@') p++;
    if (!*p || *p == ':') return false;
    if (p[1] == ':' && isalpha((unsigned char)*p) && !p[2 + strspn(p + 2, " ")]) { int k = (int)upper((unsigned char)*p) - 'A'; if (d->root[k][0]) d->drive = k; else out_line(m, "Invalid drive specification"); return false; }
    char *c = p; while (*p && !strchr(" \t,;=/.\\:+[]\"", *p)) p++;
    size_t k = (size_t)(p - c); char verb[16] = ""; if (k < sizeof verb) { memcpy(verb, c, k); verb[k] = 0; } char *rest = p; while (*rest == ' ' || *rest == '\t') rest++;
    size_t e = strlen(rest); while (e && rest[e - 1] == ' ') rest[--e] = 0;
    bool file_ = *p == '.' && isalnum((unsigned char)p[1]) && strcasecmp(verb, "ECHO") && strcasecmp(verb, "CD");       // MKDIR.EXE is a program
#define IS(w) (!file_ && !strcasecmp(verb, w) && !(*p == ':' || (*p == '\\' && strcasecmp(verb, "CD"))))
    if (IS("REM")) return false;
    if (IS("ECHO")) { if (!strcasecmp(rest, "OFF")) s->echo = false; else if (!strcasecmp(rest, "ON")) s->echo = true; else if (*p == '.' || *p == ':') out_line(m, p + 1); else out_line(m, *rest ? rest : s->echo ? "ECHO is on" : "ECHO is off"); return false; }
    if (IS("CLS")) { CPUI386_State keep = m->r; set16(m, AX, (unsigned)m->mode); bios_call(m, 0x10); m->r = keep; return false; }
    if (IS("HELP")) { out_line(m, "Type a program's name to run it. C: holds programs, D: what you make.\r\n\r\nDIR      what is in a folder        CD       go to a folder\r\nTYPE     show a text file           COPY     copy files\r\nDEL      delete files               REN      rename a file\r\nMD, RD   make, remove a folder      CLS      clear the screen\r\nSET      the environment            PATH     where programs are looked for\r\nVER      the version                EXIT     leave\r\n\r\nF3 or the up arrow brings the last line back."); return false; }
    if (IS("VER")) { out_line(m, "MIDIDOS, DOS 5.00"); return false; }
    if (IS("EXIT")) { while (s->batch) batch_end(s); s->once = true; s->prompt = false; return false; }
    if (IS("SHIFT")) { Batch *b = s->batch; while (b && b->loop) b = b->under; if (b) b->shifted++; return false; }
    if (IS("GOTO")) { if (!batch_goto(s, rest)) { out_line(m, "Label not found"); batch_end(s); } return false; }
    if (IS("PAUSE")) { out_text(m, "Press any key to continue . . ."); s->paused = true; return false; }
    if (IS("SET")) { char *q = strchr(rest, '='); if (!*rest) for (const char *v = env_of(m); *v; v += strlen(v) + 1) out_line(m, v); else if (q) { *q = 0; if (!env_set(m, rest, q + 1)) out_line(m, "Out of environment space"); } return false; }
    if (IS("PATH")) { if (*rest == '=') rest++; if (*rest) env_set(m, "PATH", rest); else { out_text(m, "PATH="); out_line(m, env_get(m, "PATH")); } return false; }
    if (IS("PROMPT") || IS("BREAK") || IS("VERIFY") || IS("LH") || IS("LOADHIGH")) { if ((upper((unsigned char)*verb)) != 'L') return false; memmove(line, rest, strlen(rest) + 1); return run_line(m, s, line); }
    if (IS("CALL")) { char *w = rest; size_t q = strcspn(w, " \t"); snprintf(t, sizeof t, "%.*s", (int)(q > 120 ? 120 : q), w); char f[200];
        if (find_program(m, t, f, sizeof f) && strlen(f) > 4 && !strcasecmp(f + strlen(f) - 4, ".BAT")) { batch_start(m, s, f, w + q); return false; }
        memmove(line, rest, strlen(rest) + 1); return run_line(m, s, line); }
    if (IS("IF")) {
        bool no = false, yes; if (!strncasecmp(rest, "NOT ", 4)) { no = true; rest += 4; while (*rest == ' ') rest++; }
        if (!strncasecmp(rest, "ERRORLEVEL", 10)) { rest += 10; char *w = word(&rest); yes = s->code >= atoi(w); }
        else if (!strncasecmp(rest, "EXIST ", 6)) { rest += 6; char *w = word(&rest); if (device(w) == NUL) { snprintf(t, sizeof t, "%.*s.", (int)(strlen(w) - 3 > 150 ? 150 : strlen(w) - 3), w); struct stat st; yes = !host(m, t, h, sizeof h, &there) && there && !stat(h, &st) && S_ISDIR(st.st_mode); } else { each_file(m, w, false, count_one, &n); yes = n > 0; } }
        else { char *q = strstr(rest, "=="); if (!q) { out_line(m, "Syntax error"); return false; } *q = 0; char *a = rest; size_t l = strlen(a); while (l && a[l - 1] == ' ') a[--l] = 0; rest = q + 2; while (*rest == ' ') rest++; char *w = rest; while (*rest && *rest != ' ') rest++; if (*rest) *rest++ = 0; yes = !strcmp(a, w); }
        if (yes == no) return false;
        memmove(line, rest, strlen(rest) + 1); return run_line(m, s, line);
    }
    if (IS("FOR")) {                                        // FOR %x IN (a b *.TXT) DO command: its rounds become a batch of their own
        char v = rest[0] == '%' ? rest[1] : 0, *open_ = strchr(rest, '('), *close_ = open_ ? strchr(open_, ')') : NULL, *go = close_ ? close_ + 1 : NULL;
        if (!v || !go || strncasecmp(rest + 2 + strspn(rest + 2, " "), "IN", 2)) { out_line(m, "Syntax error"); return false; }
        go += strspn(go, " "); if (strncasecmp(go, "DO ", 3)) { out_line(m, "Syntax error"); return false; }
        *close_ = 0; For all = {.v = v, .go = go + 3 + strspn(go + 3, " ")}; char *a = open_ + 1, *w;
        while (*(w = word(&a))) {
            all.dir[0] = 0;
            if (!strchr(w, '*') && !strchr(w, '?')) { for_round(m, "", w, NULL, &all); continue; }
            const char *q = w; for (const char *z = w; *z; z++) if (*z == '\\' || *z == '/' || *z == ':') q = z + 1;
            snprintf(all.dir, sizeof all.dir, "%.*s", (int)(q - w), w); each_file(m, w, false, for_round, &all);
        }
        if (!all.text) return false;
        Batch *b = calloc(1, sizeof *b); b->text = b->at = all.text; b->loop = true; b->under = s->batch; s->batch = b; return false;
    }
    if (IS("CD") || IS("CHDIR")) {
        if (*p == '\\' || *p == '.') rest = p;
        if (!*rest) { snprintf(t, sizeof t, "%c:\\%s", 'A' + d->drive, d->cwd[d->drive]); out_line(m, t); return false; }
        int dr; struct stat st; if (host(m, rest, h, sizeof h, &there) || !there || stat(h, &st) || !S_ISDIR(st.st_mode) || full(m, rest, &dr, t, sizeof t)) out_line(m, "Invalid directory"); else snprintf(d->cwd[dr], sizeof d->cwd[0], "%s", t);
        return false;
    }
    if (IS("MD") || IS("MKDIR")) { if (host(m, rest, h, sizeof h, &there) || there || mkdir(h, 0755)) out_line(m, "Unable to create directory"); return false; }
    if (IS("RD") || IS("RMDIR")) { if (host(m, rest, h, sizeof h, &there) || !there || rmdir(h)) out_line(m, "Invalid path, not directory,\r\nor directory not empty"); return false; }
    if (IS("DIR")) { char *w = *rest && *rest != '/' ? word(&rest) : (char *)"*.*"; struct stat st; char f[160];
        if (!host(m, w, h, sizeof h, &there) && there && !stat(h, &st) && S_ISDIR(st.st_mode)) { snprintf(f, sizeof f, "%.120s\\*.*", w); w = f; }
        if (!each_file(m, w, true, dir_one, &n) || !n) out_line(m, "File not found"); else { snprintf(t, sizeof t, "%9d file(s)", n); out_line(m, t); } return false; }
    if (IS("TYPE")) { FILE *f; int b; if (host(m, rest, h, sizeof h, &there) || !there || !(f = fopen(h, "rb"))) { out_line(m, "File not found"); return false; } for (int i = 0; i < 1 << 20 && (b = fgetc(f)) != EOF && b != 26; i++) put_out(m, 1, b); fclose(f); return false; }
    if (IS("DEL") || IS("ERASE")) { char *w = word(&rest); each_file(m, w, false, del_one, &n); if (!n) out_line(m, "File not found"); return false; }
    if (IS("REN") || IS("RENAME")) { char *a = word(&rest), *b = word(&rest), h2[1200]; bool t2; const char *q = a; for (const char *z = a; *z; z++) if (*z == '\\' || *z == ':') q = z + 1; snprintf(t, sizeof t, "%.*s%s", (int)(q - a), a, b);
        if (!*b || host(m, a, h, sizeof h, &there) || !there || host(m, t, h2, sizeof h2, &t2) || t2 || !moved(m->dos, h, h2)) out_line(m, "Duplicate file name or file not found"); return false; }
    if (IS("COPY")) { char *a, *b = (char *)"."; do a = word(&rest); while (*a == '/'); char *w; while (*(w = word(&rest))) if (*w != '/') { b = w; break; } Copy cp = {b, 0};
        if (strchr(a, '+')) {                               // one after another into one file, which without a name is the first
            bool into = strcmp(b, "."); char *next; struct stat st;
            for (bool first = true; a; a = next, first = false) {
                next = strchr(a, '+'); if (next) *next++ = 0;
                if (first && !into) { b = a; cp.n = 1; continue; }
                if (!host(m, a, h, sizeof h, &there) && there && !stat(h, &st) && S_ISREG(st.st_mode) && copy_to(m, h, b, !first)) { out_line(m, a); cp.n = 1; }
            }
        } else each_file(m, a, false, copy_one, &cp); snprintf(t, sizeof t, "%9d file(s) copied", cp.n); out_line(m, t); return false; }
#undef IS
    // a program, or a batch file, which takes this one's place
    char f[200]; p = c; while (*p && !strchr(" \t,;=/", *p)) p++; k = (size_t)(p - c); snprintf(t, sizeof t, "%.*s", (int)(k > 120 ? 120 : k), c);
    if (!find_program(m, t, f, sizeof f)) { out_line(m, "Bad command or file name"); return false; }
    size_t l = strlen(f);
    if (l > 4 && !strcasecmp(f + l - 4, ".BAT")) { Batch *was = s->batch; if (batch_start(m, s, f, p) && was) { s->batch->under = was->under; free(was->text); free(was); } return false; }
    uint8_t tail[128] = {0}; int q = snprintf((char *)tail + 1, 126, "%s", p); if (q > 125) q = 125; tail[0] = (uint8_t)q; tail[1 + q] = 13;
    fcb_words(m, at(m, (unsigned)s->psp, 0), (const char *)tail + 1);
    uint8_t *block = at(m, (unsigned)s->psp, 0xC0);         // in the shell's own first 256 bytes
    memcpy(at(m, (unsigned)s->psp, 0x80), tail, 64); memset(block, 0, 14); put16(block + 2, 0x80); put16(block + 4, (unsigned)s->psp); put16(block + 6, 0x5C); put16(block + 8, (unsigned)s->psp); put16(block + 10, 0x6C); put16(block + 12, (unsigned)s->psp);
    if (q > 62) { block = at(m, (unsigned)s->psp, 0x200); memcpy(at(m, (unsigned)s->psp, 0x180), tail, 128); memset(block, 0, 14); put16(block + 2, 0x180); put16(block + 4, (unsigned)s->psp); put16(block + 6, 0x5C); put16(block + 8, (unsigned)s->psp); put16(block + 10, 0x6C); put16(block + 12, (unsigned)s->psp); }
    d->code = 0; int err = load(m, f, 0, block, NULL, NULL);
    if (err) { snprintf(t, sizeof t, "%s cannot be started (DOS error %d)", f, err); out_line(m, t); return false; }
    return true;
}
static void unredirect(Machine *m, Shell *s) {
    for (int k = 0; k < 2; k++) if (s->saved[k] >= 0) { uint8_t *j = at(m, (unsigned)s->psp, 0x18u + (unsigned)k); if (*j < FILES && m->dos->file[*j].used) let_go(&m->dos->file[*j]); *j = (uint8_t)s->saved[k]; s->saved[k] = -1; }
}
static void stand_in(Machine *m, Shell *s, int k, unsigned handle) {      // for handle 0 or 1; the last one named counts
    uint8_t *j = at(m, (unsigned)s->psp, 0x18);
    if (s->saved[k] < 0) s->saved[k] = j[k]; else if (j[k] < FILES) let_go(&m->dos->file[j[k]]);
    j[k] = j[handle]; j[handle] = 0xFF;
}
static char *outside(char *p, const char *which) { for (bool in = false; *p; p++) { if (*p == '"') in = !in; if (!in && strchr(which, *p)) return p; } return NULL; }       // the first of these not in quotes
static bool redirect(Machine *m, Shell *s, char *line) {     // takes <, > and >> out of the line; false: it is not to be done
    for (char *g, name[130]; (g = outside(line, "<>"));) {
        bool in = *g == '<', add = !in && g[1] == '>'; char *n = g + 1 + add; while (*n == ' ') n++;
        size_t k = strcspn(n, " \t<>|"); snprintf(name, sizeof name, "%.*s", (int)(k > 120 ? 120 : k), n); memmove(g, n + k, strlen(n + k) + 1);
        CPUI386_State keep = m->r; uint8_t f[2]; memcpy(f, m->mem + m->frame + 4, 2);
        flag(m, CF, false); open_file(m, name, in ? O_RDONLY : O_WRONLY | (add ? O_APPEND : O_TRUNC), !in, false, NULL);
        unsigned h_ = r16(m, AX); bool bad = get16(m->mem + m->frame + 4) & CF; m->r = keep; memcpy(m->mem + m->frame + 4, f, 2);
        if (bad) { out_line(m, in ? "File not found" : "File creation error"); return false; }
        stand_in(m, s, !in, h_);
    }
    return true;
}
static int nameless(void) {                                 // a file of the host's that nobody sees, for a pipe
    const char *t = getenv("TMPDIR"); char name[1024]; snprintf(name, sizeof name, "%s/pipeXXXXXX", t && *t ? t : "/tmp");
    int fd = mkstemp(name); if (fd >= 0) unlink(name);
    return fd;
}
static void pipe_end(Machine *m, Shell *s, int k) {
    int fd = k ? dup(s->pipe) : s->pipe, h = -1; if (!k) lseek(fd, 0, SEEK_SET);
    if (fd >= 0 && (h = new_handle(m, 0, fd, "")) < 0) close(fd);
    if (h >= 0) stand_in(m, s, k, (unsigned)h);
    if (!k) s->pipe = -1;
}
// INT 2Eh from our COMMAND.COM: zero flag for once more, else AL the exit code
static void shell_step(Machine *m) {
    Dos *d = m->dos; Shell *s = d->shell;
    if (!s || s->psp != d->psp) {                           // a new one: its command line says what it is for
        const uint8_t *t = at(m, (unsigned)d->psp, 0x80); char a[130]; int n = t[0] > 126 ? 126 : t[0]; memcpy(a, t + 1, (size_t)n); a[n] = 0;
        s = calloc(1, sizeof *s); s->psp = d->psp; s->under = d->shell; s->echo = true; s->saved[0] = s->saved[1] = s->pipe = -1; d->shell = s;
        char *c = strstr(a, "/C"); if (!c) c = strstr(a, "/c"); char *k = strstr(a, "/K"); if (!k) k = strstr(a, "/k");
        if (c) { s->once = true; snprintf(s->line, sizeof s->line, "%s", c + 2); s->asked = true; } else { s->prompt = true; if (!d->depth) out_line(m, "MIDIDOS. HELP lists the commands, EXIT leaves."); if (k) { snprintf(s->line, sizeof s->line, "%s", k + 2); s->asked = true; } }
    } else if (d->code_kind || d->code) { s->code = d->code; }
    flag(m, ZF, true);
    if (s->paused) { if (key_in(m) < 0) { m->wait = true; return; } d->extended = 0; out_line(m, ""); s->paused = false; return; }
    unredirect(m, s);
    char line[512];
    bool fed = s->rest != NULL;
    if (fed) { snprintf(line, sizeof line, "%s", s->rest); free(s->rest); s->rest = NULL; }
    else if (s->asked) { s->asked = false; snprintf(line, sizeof line, "%s", s->line); }
    else if (s->batch) {
        if (!batch_line(m, s, line, sizeof line)) { batch_end(s); return; }
        char *p = line; while (*p == ' ') p++;
        if (s->echo && *p && *p != '@' && *p != ':') { char t[600]; snprintf(t, sizeof t, "%c:\\%s>%s", 'A' + d->drive, d->cwd[d->drive], line); out_line(m, t); }
    } else if (s->prompt) {
        if (!s->line[0]) { char t[200]; snprintf(t, sizeof t, "\r\n%c:\\%s>", 'A' + d->drive, d->cwd[d->drive]); out_text(m, t); s->line[0] = 1; s->echo = true; }
        if (!read_line(m, 126)) { m->wait = true; return; }
        out_line(m, ""); snprintf(line, sizeof line, "%.*s", d->line_n, d->line); d->line_n = 0; s->line[0] = 0;
    } else { flag(m, ZF, false); setlo(m, AX, (unsigned)s->code); d->shell = s->under; free(s->rest); free(s); return; }
    if (fed) pipe_end(m, s, 0);
    char *bar = outside(line, "|"), *verb = line + strspn(line, " @\t");
    bool rounds = !strncasecmp(verb, "FOR ", 4);            // each round has them for itself
    if (bar && !rounds && *verb != ':' && strncasecmp(verb, "REM", 3)) { *bar = 0; s->rest = strdup(bar + 1); if ((s->pipe = nameless()) >= 0) pipe_end(m, s, 1); }
    if (*verb == ':' || !strncasecmp(verb, "REM", 3)) return;
    if (!rounds && !redirect(m, s, line)) return;
    int was = d->code; d->code_kind = 0; d->code = 0;
    if (!run_line(m, s, line)) { d->code = was; s->code = was ? was : s->code; }
}
static void shells_free(Dos *d) { while (d->shell) { Shell *s = d->shell; while (s->batch) batch_end(s); if (s->pipe >= 0) close(s->pipe); free(s->rest); d->shell = s->under; free(s); } }
