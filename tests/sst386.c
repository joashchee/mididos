// Runs the SingleStepTests of a real 386 (MOO files, gzipped) on the processor alone, each test three ways: the interpreter, the fast path a few instructions at a
// time, and its pre-decoded blocks. A test is some registers and bytes of memory, one instruction and HLT, and what the 386EX made of it.
// sst386 [-g 3|4] [-v] FILE... : a line for each file: its tests, then for each way what is wrong, and in brackets the wrong ones where the 386 took an exception.
// Those are apart for segment limits: tiny386 does not check them in real mode, so 13 (and 12, for the stack) are not taken there.
#include "../engine/cpu.c"
#include <setjmp.h>
#include <zlib.h>

#define MEM (17u << 20)
static u8 *ram; static jmp_buf out_of; static CPUI386 *cpu;
void machine_fault(int code) { longjmp(out_of, code ? code : 1); }
int machine_rest(useconds_t us) { return 0; }
void *bigmalloc(size_t n) { return calloc(1, n); }
static u8 r8(void *o, uword a) { return ram[a % MEM]; }
static u16 r16(void *o, uword a) { return (u16)(r8(o, a) | r8(o, a + 1) << 8); }
static u32 r32(void *o, uword a) { return r16(o, a) | (u32)r16(o, a + 2) << 16; }
static void w8(void *o, uword a, u8 v) { ram[a % MEM] = v; }
static void w16(void *o, uword a, u16 v) { w8(o, a, (u8)v); w8(o, a + 1, (u8)(v >> 8)); }
static void w32(void *o, uword a, u32 v) { w16(o, a, (u16)v); w16(o, a + 2, (u16)(v >> 16)); }
static u8 in8(void *o, int p) { return 0xFF; }
static u16 in16(void *o, int p) { return 0xFFFF; }
static u32 in32(void *o, int p) { return 0xFFFFFFFF; }
static void out8(void *o, int p, u8 v) {}
static void out16(void *o, int p, u16 v) {}
static void out32(void *o, int p, u32 v) {}

enum { CR0, CR3, EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, CS_, DS_, ES_, FS_, GS_, SS_, EIP, EFL, REGS_N = 20 };
static const char *const names[] = {"cr0", "cr3", "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp", "cs", "ds", "es", "fs", "gs", "ss", "eip", "eflags", "dr6", "dr7"};
static const u8 gpr_of[] = {[EAX] = 0, [EBX] = 3, [ECX] = 1, [EDX] = 2, [ESI] = 6, [EDI] = 7, [EBP] = 5, [ESP] = 4};
static const u8 seg_of[] = {[CS_] = SEG_CS, [DS_] = SEG_DS, [ES_] = SEG_ES, [FS_] = SEG_FS, [GS_] = SEG_GS, [SS_] = SEG_SS};
static u32 le(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
typedef struct { const u8 *ram0, *ram1; u32 n0, n1, r0[REGS_N], r1[REGS_N], mask[REGS_N]; int exc; u32 exc_at; char name[80]; u8 hash[20], code[20]; int codes; } Test;
static void regs(const u8 *d, u32 *r) { u32 m = le(d); d += 4; for (int i = 0; i < REGS_N; i++) if (m >> i & 1) { r[i] = le(d); d += 4; } }
static void side(const u8 *p, const u8 *end, u32 *r, u32 *mask, const u8 **m, u32 *mn) {
	for (u32 n; p + 8 <= end; p += 8 + n) {
		n = le(p + 4);
		if (!memcmp(p, "RG32", 4)) regs(p + 8, r);
		if (!memcmp(p, "RM32", 4)) regs(p + 8, mask);
		if (!memcmp(p, "RAM ", 4)) { *mn = le(p + 8); *m = p + 12; }
	}
}
static void parse(const u8 *p, const u8 *end, const u32 *mask, Test *t) {
	memset(t, 0, sizeof *t); memcpy(t->mask, mask, sizeof t->mask); t->exc = -1;
	const u8 *fina = NULL; u32 fn = 0;
	for (u32 n; p + 8 <= end; p += 8 + n) {
		n = le(p + 4); const u8 *d = p + 8;
		if (!memcmp(p, "NAME", 4)) snprintf(t->name, sizeof t->name, "%.*s", (int)le(d), d + 4);
		if (!memcmp(p, "BYTS", 4)) { t->codes = (int)le(d); if (t->codes > 20) t->codes = 20; memcpy(t->code, d + 4, (size_t)t->codes); }
		if (!memcmp(p, "INIT", 4)) side(d, d + n, t->r0, t->mask, &t->ram0, &t->n0);
		if (!memcmp(p, "FINA", 4)) { fina = d; fn = n; }
		if (!memcmp(p, "EXCP", 4)) { t->exc = d[0]; t->exc_at = le(d + 1); }
		if (!memcmp(p, "HASH", 4)) memcpy(t->hash, d, 20);
	}
	memcpy(t->r1, t->r0, sizeof t->r1);
	if (fina) side(fina, fina + fn, t->r1, t->mask, &t->ram1, &t->n1);
}
// 0: right. Else says in `why` what is not
static bool wrong(const Test *t, int way, char *why, size_t size) {
	why[0] = 0;
	for (u32 i = 0; i < t->n0; i++) ram[le(t->ram0 + 5 * i) % MEM] = t->ram0[5 * i + 4];
	cpui386_reset(cpu);
	for (int i = EAX; i <= ESP; i++) cpui386_set_gpr(cpu, gpr_of[i], t->r0[i]);
	for (int i = CS_; i <= SS_; i++) if (!cpui386_load_seg(cpu, seg_of[i], (int)(t->r0[i] & 0xFFFF))) { snprintf(why, size, "a segment does not load"); return true; }
	cpu->next_ip = cpu->ip = t->r0[EIP]; cpu->flags = (t->r0[EFL] & 0x37FD7) | 2; cpu->cc.mask = 0; cpu->ifetch.paddr = 0; pd_ep++;
	int gave = setjmp(out_of), k = 0;
	if (!gave) for (; k < (way ? way == 1 ? 200 : 4 : 200) && !cpu->halt; k++) { if (way == 0) tiny386_step(cpu, 8); else cpui386_step(cpu, way == 1 ? 8 : 1000); }
	size_t n = 0; u32 fl = 0;
	if (gave) n += (size_t)snprintf(why, size, " gave up (%d)", gave);
	else if (!cpu->halt) n += (size_t)snprintf(why, size, " did not halt");
	else {
		fl = cpu_getflags(cpu);
		for (int i = EAX; i <= EFL && n < size; i++) {
			CPUI386_State s; cpui386_get_state(cpu, &s);
			u32 have = i <= ESP ? s.gpr[gpr_of[i]] : i <= SS_ ? s.seg[seg_of[i]] & 0xFFFF : i == EIP ? cpu->next_ip : fl;
			u32 want = i >= CS_ && i <= SS_ ? t->r1[i] & 0xFFFF : t->r1[i], mask = t->mask[i];
			if (i == EFL) mask &= 0x37FD5;
			if ((have ^ want) & mask) n += (size_t)snprintf(why + n, size - n, " %s %x not %x", names[i], have & mask, want & mask);
		}
		for (u32 i = 0; i < t->n1 && n < size; i++) {
			u32 a = le(t->ram1 + 5 * i); u8 mask = 0xFF;
			if (t->exc >= 0 && a - t->exc_at < 2) mask = (u8)(t->mask[EFL] >> 8 * (a - t->exc_at));
			if ((ram[a % MEM] ^ t->ram1[5 * i + 4]) & mask) n += (size_t)snprintf(why + n, size - n, " [%x] %02x not %02x", a, ram[a % MEM], t->ram1[5 * i + 4]);
		}
		// what it should have left alone: the bytes it was given
		for (u32 i = 0; i < t->n0 && n < size; i++) {
			u32 a = le(t->ram0 + 5 * i), j = 0; while (j < t->n1 && le(t->ram1 + 5 * j) != a) j++;
			if (j == t->n1 && ram[a % MEM] != t->ram0[5 * i + 4]) n += (size_t)snprintf(why + n, size - n, " [%x] written", a);
		}
	}
	for (u32 i = 0; i < t->n0; i++) ram[le(t->ram0 + 5 * i) % MEM] = 0;
	for (u32 i = 0; i < t->n1; i++) ram[le(t->ram1 + 5 * i) % MEM] = 0;
	for (u32 a = 0; n && a < 0x110000; a += 4096) { static const u8 none[4096]; if (memcmp(ram + a, none, 4096)) memset(ram + a, 0, 4096); }
	return n > 0;
}
static bool clean(void) { for (u32 a = 0; a < MEM; a += 8) { uint64_t v; memcpy(&v, ram + a, 8); if (v) { memset(ram, 0, MEM); return false; } } return true; }

// What Intel's manual leaves undefined, where the suite's own masks do not say so. The file's name is the opcode with its prefixes. False: the whole result is.
static bool defined(const char *op, Test *t) {
	bool a32 = !strncmp(op, "67", 2); int k = 0;
	for (; k < t->codes && strchr("\x26\x2E\x36\x3E\x64\x65\x66\x67\xF0\xF2\xF3", t->code[k]) && t->code[k]; k++) ;
	k += t->code[k] == 0x0F ? 2 : 1;
	if (a32 && t->code[k] >> 6 != 3 && (t->code[k] & 7) == 4 && (t->code[k + 1] >> 3 & 7) == 4 && t->code[k + 1] >> 6 && strstr(t->name, "[")) return false;       // a scale and no index
	bool wide = false; for (; !strncmp(op, "66", 2) || !strncmp(op, "67", 2); op += 2) wide |= op[1] == '6';
	unsigned c = strtoul(op, NULL, 16), low = c & 0xFF; const char *last = strrchr(t->name, ',');
	unsigned count = last && strcmp(last, ",cl") ? strtoul(last + 1, NULL, 16) : t->r0[ECX] & 0xFF; count &= 31;
	if (strncmp(op, "0F", 2)) {
		if ((c == 0xC0 || c == 0xC1 || c == 0xD2 || c == 0xD3) && count != 1) t->mask[EFL] &= ~0x800u;         // overflow is for shifts by one
		if ((c == 0xC0 || c == 0xD2) && count >= 8) t->mask[EFL] &= ~1u;                                       // and carry for shifts by no more than the size
		if (c == 0x61 && wide) t->mask[ESP] = 0xFFFF;                                                          // POPAD: this 386 takes the upper half of ESP from the stack
		return true;
	}
	if (low == 0xA3 || low == 0xAB || low == 0xB3 || low == 0xBB || low == 0xBA) t->mask[EFL] &= ~0x8D4u;     // carry only
	if (low == 0xBC || low == 0xBD) t->mask[EFL] &= ~0x895u;                                                  // zero only
	if (low == 0xAF) t->mask[EFL] &= ~0xD4u;                                                                  // carry and overflow
	if (low == 0xA4 || low == 0xA5 || low == 0xAC || low == 0xAD) { t->mask[EFL] &= count == 1 ? ~0x10u : ~0x810u; if (!wide && count > 16) return false; }
	return true;
}
// What is left and not worth a change, with how many tests of a file it is
static const struct { const char *op; int most; } known[] = {
	{"0FB2", 1}, {"0FB4", 1}, {"0FB5", 1}, {"C4", 1}, {"FF.3", 1}, {"FF.5", 1},       // a far pointer that lies across the end of its segment
	{"A5", 1}, {"AB", 1},                                                           // REP with 32-bit addresses past 64 KB: a segment limit, met on the way
	{"F6.7", 6},                                                                    // IDIV by a byte: this 386 lets 128 pass as -128
	{"D4", 10},                                                                     // AAM 0: the flags the exception puts by
	{"E5", 5},                                                                      // IN from the 386EX's own ports
};
static int most(const char *op) { for (; !strncmp(op, "66", 2) || !strncmp(op, "67", 2); op += 2) ; size_t n = strcspn(op, "M") - 1; for (size_t i = 0; i < sizeof known / sizeof *known; i++) if (strlen(known[i].op) == n && !strncmp(op, known[i].op, n)) return known[i].most; return 0; }
int main(int argc, char **argv) {
	int gen = 4, i = 1, bad_files = 0; bool all = false; CPU_CB *cb = NULL;
	for (; i < argc && argv[i][0] == '-'; i++) { if (argv[i][1] == 'g') gen = atoi(argv[++i]); else all = true; }
	ram = calloc(1, MEM + 16); cpu = cpui386_new(gen, (char *)ram, MEM, &cb); cpui386_enable_fpu(cpu);
	*cb = (CPU_CB){ .io_read8 = in8, .io_read16 = in16, .io_read32 = in32, .io_write8 = out8, .io_write16 = out16, .io_write32 = out32, .iomem_read8 = r8, .iomem_read16 = r16, .iomem_read32 = r32,
		.iomem_write8 = w8, .iomem_write16 = w16, .iomem_write32 = w32 };
	static u8 *b; size_t room = 64u << 20; b = malloc(room);
	for (; i < argc; i++) {
		gzFile f = gzopen(argv[i], "rb"); size_t n = 0; int k; if (!f) { printf("%s: not there\n", argv[i]); return 2; }
		while ((k = gzread(f, b + n, 1 << 20)) > 0) { n += (size_t)k; if (n + (1 << 20) > room) b = realloc(b, room *= 2); }
		if (k < 0 || n < 16 || memcmp(b, "MOO ", 4)) { printf("%s: cannot be read\n", argv[i]); return 2; }
		gzclose(f);
		const char *base = strrchr(argv[i], '/'); base = base ? base + 1 : argv[i];
		u32 mask[REGS_N]; memset(mask, 0xFF, sizeof mask);
		int tests = 0, bad[3] = {0}, limits[3] = {0}, lets = 0; char first[3][600] = {"", "", ""}, why[400]; bool tidy = true; Test t;
		for (u8 *p = b, *end = b + n; p + 8 <= end; p += 8 + le(p + 4)) {
			if (!memcmp(p, "RM32", 4)) regs(p + 8, mask);
			if (memcmp(p, "TEST", 4)) continue;
			parse(p + 12, p + 8 + le(p + 4), mask, &t); tests++;
			if (t.exc == 6 && (strstr(t.name, "lock") || strstr(t.name, "(bad)"))) { lets++; continue; }      // refused by the 386, let pass by tiny386: LOCK where it may not be, unused forms
			if (!defined(base, &t)) continue;
			if (t.hash[0] == 0x8a && t.hash[1] == 0xbb && t.hash[2] == 0xbc) continue;            // revoked by the suite
			for (int way = 0; way < 3; way++) if (wrong(&t, way, why, sizeof why)) {
				if (t.exc == 13 || t.exc == 12) limits[way]++; else { bad[way]++; if (!first[way][0]) snprintf(first[way], sizeof first[way], "%s:%s%s", t.name, t.exc >= 0 ? " (exception)" : "", why); }
				if (all) printf("  %d %s: exc %d:%s\n", way, t.name, t.exc, why);
			}
		}
		tidy = clean();
		int may = most(base); bool ok = bad[0] <= may && bad[1] <= may && bad[2] <= may && (tidy || limits[0] || lets); bad_files += !ok;
		printf("%s %.*s %d tests, wrong %d %d %d [%d %d %d]%s\n", ok ? "ok" : "BAD", (int)strcspn(base, "M") - 1, base, tests, bad[0], bad[1], bad[2], limits[0], limits[1], limits[2], tidy ? "" : ", wrote elsewhere");
		for (int way = 0; way < 3 && (!ok || all); way++) if (first[way][0] && (!way || strcmp(first[way], first[0]))) printf("    %s: %s\n", (const char *[]){"interpreter", "steps", "blocks"}[way], first[way]);
	}
	return bad_files != 0;
}
