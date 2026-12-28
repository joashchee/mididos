// The on-screen keyboard, so that the pad alone can type (SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception).
// The logic only: where the cursor is, which layer shows, which keys a press sends. It knows nothing of SDL, so tests/test_pad.sh
// compiles it on its own. pad.cpp drives it from the pad and draws it over the picture.
//
// A grid of 10 columns by 6 rows, four layers; the last row is the same in every layer:
//   abc  digits, letters, - , . / and  \ = [ ] ; ' `
//   ABC  the same with Shift
//   #+=  the shifted symbols
//   fn   F1 to F12, Insert, Delete, Home, End, Page up and down, the arrows
//   last row: Esc Tab Ctl Alt Sft Space Space Bksp Enter Enter. Ctl, Alt and Sft stay down for the next key only.
// In pick mode (the Keymap page choosing a key for a button) A chooses the cell instead of typing it, Ctl, Alt and Sft are choosable keys, and the fn
// layer has three more cells: the mouse's left, right and middle buttons ("Mb1", "Mb2", "Mb3") and "Non" (the button does nothing).
#pragma once

#include <cstdint>
#include <cstring>

#include "keyboard.h"

namespace r3osk {

constexpr int Cols = 10, Rows = 6, Layers = 4;

enum class Act { Left, Right, Up, Down, Home, End, PageUp, PageDown, Type, Delete, Layer, Move, Enter, Close };

struct Cell {
	enum Kind { Blank, Key, Ctrl, Alt, Shift, Mouse, Nothing } kind = Blank;
	int mouse                                                      = 0; // 0 left, 1 right, 2 middle (a Mouse cell)
	uint8_t label[4]                                = {0, 0, 0, 0}; // CP437 codes, as the 8x8 font has them
	PadKey key                                    = NoKey;
	bool shift                                      = false;          // the key is sent with Shift
};

struct Press { // what to send: the key, tapped, with these modifiers down
	PadKey key = NoKey;
	bool shift = false, ctrl = false, alt = false;
};

namespace detail {

struct Symbol {
	char c;
	PadKey key;
	bool shift;
};

inline bool char_key(const char c, PadKey& key, bool& shift)
{
	static const PadKey letters[26] = {RETROK_a, RETROK_b, RETROK_c, RETROK_d, RETROK_e, RETROK_f, RETROK_g, RETROK_h, RETROK_i, RETROK_j, RETROK_k, RETROK_l, RETROK_m,
	                                     RETROK_n, RETROK_o, RETROK_p, RETROK_q, RETROK_r, RETROK_s, RETROK_t, RETROK_u, RETROK_v, RETROK_w, RETROK_x, RETROK_y, RETROK_z};
	static const PadKey digits[10]  = {RETROK_0, RETROK_1, RETROK_2, RETROK_3, RETROK_4, RETROK_5, RETROK_6, RETROK_7, RETROK_8, RETROK_9};
	static const Symbol symbols[]     = {
	        {'!', RETROK_1, true},          {'@', RETROK_2, true},         {'#', RETROK_3, true},       {'$', RETROK_4, true},
	        {'%', RETROK_5, true},          {'^', RETROK_6, true},         {'&', RETROK_7, true},       {'*', RETROK_8, true},
	        {'(', RETROK_9, true},          {')', RETROK_0, true},         {'-', RETROK_MINUS, false},  {'_', RETROK_MINUS, true},
	        {'=', RETROK_EQUALS, false},    {'+', RETROK_EQUALS, true},    {'[', RETROK_LEFTBRACKET, false}, {'{', RETROK_LEFTBRACKET, true},
	        {']', RETROK_RIGHTBRACKET, false}, {'}', RETROK_RIGHTBRACKET, true}, {'\\', RETROK_BACKSLASH, false}, {'|', RETROK_BACKSLASH, true},
	        {';', RETROK_SEMICOLON, false}, {':', RETROK_SEMICOLON, true}, {'\'', RETROK_QUOTE, false}, {'"', RETROK_QUOTE, true},
	        {',', RETROK_COMMA, false},     {'<', RETROK_COMMA, true},     {'.', RETROK_PERIOD, false}, {'>', RETROK_PERIOD, true},
	        {'/', RETROK_SLASH, false},     {'?', RETROK_SLASH, true},     {'`', RETROK_BACKQUOTE, false},  {'~', RETROK_BACKQUOTE, true}};
	shift = false;
	if (c >= 'a' && c <= 'z') {
		key = letters[c - 'a'];
		return true;
	}
	if (c >= 'A' && c <= 'Z') {
		key   = letters[c - 'A'];
		shift = true;
		return true;
	}
	if (c >= '0' && c <= '9') {
		key = digits[c - '0'];
		return true;
	}
	for (const auto& s : symbols) {
		if (s.c == c) {
			key   = s.key;
			shift = s.shift;
			return true;
		}
	}
	return false;
}

inline Cell named(const char* label, const PadKey key, const Cell::Kind kind = Cell::Key)
{
	Cell cell;
	cell.kind = kind;
	cell.key  = key;
	for (int i = 0; i < 3 && label[i]; ++i) {
		cell.label[i] = static_cast<uint8_t>(label[i]);
	}
	return cell;
}

inline Cell typed(const char c)
{
	Cell cell;
	if (c != ' ' && char_key(c, cell.key, cell.shift)) {
		cell.kind     = Cell::Key;
		cell.label[0] = static_cast<uint8_t>(c);
	}
	return cell;
}

// CP437 arrows: 0x18 up, 0x19 down, 0x1b left, 0x1a right
inline Cell function_cell(const int col, const int row)
{
	static const PadKey f[12] = {RETROK_F1, RETROK_F2, RETROK_F3, RETROK_F4, RETROK_F5, RETROK_F6, RETROK_F7, RETROK_F8, RETROK_F9, RETROK_F10, RETROK_F11, RETROK_F12};
	static const char* const f_label[12] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
	if (row == 0) {
		return named(f_label[col], f[col]);
	}
	if (row == 1) {
		switch (col) {
		case 0: return named("F11", RETROK_F11);
		case 1: return named("F12", RETROK_F12);
		case 2: return named("Ins", RETROK_INSERT);
		case 3: return named("Del", RETROK_DELETE);
		case 4: return named("Hom", RETROK_HOME);
		case 5: return named("End", RETROK_END);
		case 6: return named("PgU", RETROK_PAGEUP);
		case 7: return named("PgD", RETROK_PAGEDOWN);
		default: return {};
		}
	}
	if (row == 2) {
		switch (col) {
		case 0: return named("\x18", RETROK_UP);
		case 1: return named("\x19", RETROK_DOWN);
		case 2: return named("\x1b", RETROK_LEFT);
		case 3: return named("\x1a", RETROK_RIGHT);
		default: return {};
		}
	}
	return {};
}

} // namespace detail

inline Cell cell_at(const int layer, const int row, const int col, const bool pick = false)
{
	static const char* const keys[3][5] = {
	        {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm,./", "\\=[];'`:_+"},
	        {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM,./", "\\=[];'`:_+"},
	        {"!@#$%^&*()", "-_=+[]{};:", "'\",.<>/?\\|", "`~        ", "          "},
	};
	if (row == 5) {
		switch (col) {
		case 0: return detail::named("Esc", RETROK_ESCAPE);
		case 1: return detail::named("Tab", RETROK_TAB);
		case 2: return detail::named("Ctl", RETROK_LCTRL, Cell::Ctrl);
		case 3: return detail::named("Alt", RETROK_LALT, Cell::Alt);
		case 4: return detail::named("Sft", RETROK_LSHIFT, Cell::Shift);
		case 5:
		case 6: return detail::named("Spc", RETROK_SPACE);
		case 7: return detail::named("Bks", RETROK_BACKSPACE);
		default: return detail::named("Ent", RETROK_RETURN);
		}
	}
	if (layer == 3) {
		if (pick && row == 3 && col < 4) {
			Cell c = detail::named(col == 0 ? "Mb1" : col == 1 ? "Mb2" : col == 2 ? "Mb3" : "Non", NoKey, col == 3 ? Cell::Nothing : Cell::Mouse);
			c.mouse = col < 3 ? col : 0;
			return c;
		}
		return detail::function_cell(col, row);
	}
	return detail::typed(keys[layer][row][col]);
}

class Osk {
public:
	bool open  = false;
	bool dirty = false; // the picture needs drawing again
	bool top   = false; // shown at the top of the screen, else the bottom
	bool pick  = false; // choosing a key for the Keymap page: A chooses the cell (in `chosen`, `has_chosen`) and types nothing
	bool has_chosen = false;
	Cell chosen;
	int layer = 0, row = 0, col = 0;
	bool shift = false, ctrl = false, alt = false; // held for the next key only

	Cell cell() const { return cell_at(layer, row, col, pick); }

	void toggle()
	{
		open = !open;
		if (open) {
			shift = ctrl = alt = false;
		} else {
			pick = has_chosen = false;
		}
		dirty = true;
	}

	// One action. True when a key is to be sent, described by `out`.
	bool act(const Act what, Press& out)
	{
		dirty = true;
		switch (what) {
		case Act::Left: col = (col + Cols - 1) % Cols; return false;
		case Act::Right: col = (col + 1) % Cols; return false;
		case Act::Up: row = (row + Rows - 1) % Rows; return false;
		case Act::Down: row = (row + 1) % Rows; return false;
		case Act::Home: col = 0; return false;
		case Act::End: col = Cols - 1; return false;
		case Act::PageUp: row = 0; return false;
		case Act::PageDown: row = Rows - 1; return false;
		case Act::Layer: layer = (layer + 1) % Layers; return false;
		case Act::Move: top = !top; return false;
		case Act::Close: open = false; pick = has_chosen = false; shift = ctrl = alt = false; return false;
		case Act::Delete: out = {RETROK_BACKSPACE, false, false, false}; return !pick;
		case Act::Enter: out = {RETROK_RETURN, false, false, false}; return !pick;
		case Act::Type: break;
		}
		const Cell c = cell();
		if (pick) {
			if (c.kind != Cell::Blank) {
				chosen     = c;
				has_chosen = true;
			}
			return false;
		}
		switch (c.kind) {
		case Cell::Blank: return false;
		case Cell::Shift: shift = !shift; return false;
		case Cell::Ctrl: ctrl = !ctrl; return false;
		case Cell::Alt: alt = !alt; return false;
		case Cell::Mouse:
		case Cell::Nothing: return false; // only in pick mode
		case Cell::Key: break;
		}
		out   = {c.key, c.shift || shift, ctrl, alt};
		shift = ctrl = alt = false;
		return true;
	}
};

} // namespace r3osk
