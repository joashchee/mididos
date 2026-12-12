// mididos: the cell screen. A DOS program hands over characters and colours; they are drawn with the whole of ANSIapps Mono into
// the picture of VESA mode 101h, so the palette, the retrace and what the host does with the picture stay as they are.
// SPDX-License-Identifier: GPL-2.0-or-later
//
// INT 2Fh:
//   AX=E100h  is it there: AL=FFh, BX=414Eh, DX=1
//   AX=E101h  the screen: AL=0, BH=columns, BL=rows, CH=cell width, CL=cell height
//   AX=E102h  show: EBX=linear address of the cells, below 1 MB; CH=columns, CL=rows; DL bit 0: draw every cell.
//             AL=0; 1: wrong size; 2: not mode 101h; 3: bad address
// A cell is 8 bytes: the code point (4, low byte first), ink, paper, and 2 the program's own (a change redraws the cell).
#include <string.h>
#include "dosbox.h"
#include "dos_inc.h"
#include "mem.h"
#include "regs.h"
#include "vga.h"
#include "../ints/int10.h"
#include "mididos_cells_font.h"

extern void mididos_cells_host(unsigned* cols, unsigned* rows);

enum { MOST = 80 * 30, CELL = 8, WIDE = 640, HIGH = 480 };
static Bit8u given[MOST * CELL], drawn[MOST * CELL];
static Bit32u drawn_from;

static const uint16_t* glyph(Bit32u code, bool large) {
	const uint32_t* codes = large ? font10x20_code : font8x16_code;
	size_t low = 0, high = large ? sizeof(font10x20_code) / sizeof(*codes) : sizeof(font8x16_code) / sizeof(*codes);
	while (low < high) {
		const size_t mid = (low + high) / 2;
		if (codes[mid] == code) return large ? font10x20_rows[mid] : font8x16_rows[mid];
		if (codes[mid] < code) low = mid + 1; else high = mid;
	}
	return NULL;
}

static Bit8u show(Bit32u from, unsigned cols, unsigned rows, bool every) {
	const bool large = cols == 64;
	const unsigned cw = WIDE / cols, ch = HIGH / rows, bytes = cols * rows * CELL;
	const Bitu start = (Bitu)vga.config.real_start * 4, pitch = (Bitu)vga.config.scan_len * 8;
	if (!CurMode || CurMode->mode != 0x101 || vga.mode != M_LIN8 || pitch < WIDE || start + (HIGH - 1) * pitch + WIDE > vga.vmemsize) return 2;
	if (from < 0x500 || from > 0x100000 - bytes) return 3;
	MEM_BlockRead((PhysPt)from, given, bytes);
	if (from != drawn_from) every = true;
	drawn_from = from;
	for (unsigned i = 0; i < cols * rows; i++) {
		const Bit8u* c = given + i * CELL;
		if (!every && !memcmp(c, drawn + i * CELL, CELL)) continue;
		memcpy(drawn + i * CELL, c, CELL);
		const Bit32u code = c[0] | c[1] << 8 | c[2] << 16 | (Bit32u)c[3] << 24;
		const Bit8u ink = c[4], paper = c[5];
		const uint16_t* g = code ? glyph(code, large) : NULL;      // code point 0: an empty cell
		Bit8u* to = vga.mem.linear + start + (i / cols) * ch * pitch + (i % cols) * cw;
		for (unsigned y = 0; y < ch; y++, to += pitch) {
			unsigned bits = g ? g[y] : 0;
			if (code && !g) {                                        // a character the font lacks: a box with a dot
				const unsigned side = 0x8000u >> 1 | 0x8000u >> (cw - 2);
				const unsigned edge = (0xFFFFu >> 1) & (0xFFFFu << (17 - cw));
				bits = (y == 2 || y == ch - 3) ? edge : (y > 2 && y < ch - 3) ? side : 0;
				if (y == ch / 2) bits |= 0x8000u >> (cw / 2);
			}
			for (unsigned x = 0; x < cw; x++) to[x] = (bits & (0x8000u >> x)) ? ink : paper;
		}
	}
	return 0;
}

bool mididos_cells_multiplex(void) {
	if ((reg_ax & 0xFF00) != 0xE100) return false;
	unsigned cols = 80, rows = 30;
	mididos_cells_host(&cols, &rows);
	switch (reg_al) {
	case 0x00: reg_al = 0xFF; reg_bx = 0x414E; reg_dx = 1; return true;
	case 0x01: reg_al = 0; reg_bh = cols; reg_bl = rows; reg_ch = WIDE / cols; reg_cl = HIGH / rows; return true;
	case 0x02: reg_al = (reg_ch != cols || reg_cl != rows) ? 1 : show(reg_ebx, cols, rows, reg_dl & 1); return true;
	}
	return false;
}
