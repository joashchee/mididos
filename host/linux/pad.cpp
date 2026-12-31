/*
 *  mididos: the R36S pad as a DOS keyboard and mouse, with an on-screen keyboard and per-program keymaps.
 *  SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
 *
 *  The pad is read raw, by the button and axis numbers of the unit. Select and Start held for two seconds leave.
 *    - R3 opens an on-screen keyboard over the picture (osk.h);
 *    - L1 + R1 opens a menu over the picture (Keymap, Send F10, On-screen keyboard, Resume);
 *    - L1 + R2 sends `]`, which every ansiapps R36S program takes as "show what the 64x24 layout hides" (the shared mapping);
 *    - the Keymap page changes what the buttons send, for the program that is running, and keeps it in a file that names that
 *      program by the host path of its executable (keymap.h).
 *
 *  MIDIDOS_PAD_MAP names a file of "button = key" lines that replace the defaults (a program folder's r3i6nos-pad.txt).
 *  MIDIDOS_KEYMAPS names the folder of the person's own keymaps; without it the Keymap page says it cannot save.
 *  MIDIDOS_ROOTS names mount points to take off a program's path, colon separated (/roms and /roms2 always are).
 *  MIDIDOS_PAD_SCRIPT (tests) names a file of "ms button N 0|1", "ms axis N value" and "ms shot N 0" lines, and of what a pad cannot do:
 *  "ms key K 0|1" (a libretro key number), "ms move DX DY" and "ms click 0|1|2 0|1" (the mouse), "ms end 0 0" (leave, as Select and Start do).
 */

#include "pad.h"

#include <SDL.h>
#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "font8x8.h" // made at build time from font/ANSICP437.F08: ANSIapps Mono Small, 8x8, code page 437
#include "keyboard.h"
#include "keymap.h"
#include "osk.h"
#include "toast.h"

#define LOG_MSG(...) (fputs("mididos: ", stderr), fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#define LOG_WARNING LOG_MSG

namespace {

using r3map::Action;
using namespace r3map; // Button, B, A, X, Y, L1, ...

constexpr float Dead        = 0.35f; // of an axis's travel
constexpr float StepsASec   = 6.0f;  // the right stick's selection at full
constexpr float PixelsASec  = 120.0f;
constexpr float Increased   = 3.0f; // R1 held: the pointer this much faster
constexpr uint32_t ExitHold = 2000;
constexpr uint32_t TapMs    = 40;

struct Scripted {
	uint32_t at = 0;
	SDL_Event event = {};
	char kind = 0; // k a key, m the mouse moved, c its button, s a stall of so many ms, e the end; else the event
	int a = 0, b = 0;
};

enum class Ui { None, Menu, Keymap }; // what the pad is showing over the picture (the on-screen keyboard is `osk.open`)

constexpr int MenuItems = 4; // Keymap, Send F10, On-screen keyboard, Resume

struct Pad {
	bool ready    = false;
	Keymap keys                                      = {};
	bool held[Buttons]      = {};
	Action sent[Buttons]    = {};   // what a held button pressed, so that its release lets go of the same
	float axis[4]           = {};
	float rest_x = 0.0f, rest_y = 0.0f, steps_x = 0.0f, steps_y = 0.0f;
	uint32_t last = 0, began = 0, both_since = 0;
	std::vector<std::pair<uint32_t, PadKey>> taps = {}; // keys to let go of, and when
	std::vector<Scripted> script                     = {};
	size_t played                                    = 0;
	r3osk::Osk osk                                   = {};
	// the menu and the Keymap page
	Ui ui           = Ui::None;
	int menu_row    = 0;
	int keymap_row  = 0; // an index into Remappable
	int picking_for = -1; // the button the on-screen keyboard is choosing a key for, or -1
	bool armed      = false; // Y pressed once on the Keymap page: "reset all" waits for a second
	bool repaint    = false;
	bool save_failed = false;
	// the program that is running: the host path of its executable, card root off ("shell" at the prompt), and the file of its keymap, if it has one
	std::vector<std::string> running = {};   // programs started and not ended, the last is the one in front
	std::string identity = "shell", keymaps = {}, file = {};
	std::vector<std::string> roots = {};      // extra card mount points to take off a path (R3I6NOS_ROOTS, colon separated)
} pad;

// programs the core says have started (a path) or ended (nothing): it says so on its own thread, the pad takes them on ours
std::mutex programs_lock;
std::vector<std::pair<bool, std::string>> programs_said;

void redraw()
{
	pad.repaint = true;
}

// the system's notices (toast.h), read from a file the system keeps (Pockette's, linked as r3i6nos's folder); MIDIDOS_TOASTS names another
mmtoast::Toasts toasts;
struct ToastFile {
	std::string path = {};
	bool primed      = false;
	long long stamp  = -1;
	uint32_t next    = 0;
	long logged      = 0;
} toast_file;

bool read_toast_file(std::string& text, long long& stamp)
{
	struct stat st;
	text.clear();
	if (stat(toast_file.path.c_str(), &st) != 0) {
		stamp = -1;
		return false;
	}
	stamp = static_cast<long long>(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec + st.st_size;
	std::ifstream file(toast_file.path);
	std::ostringstream all;
	all << file.rdbuf();
	text = all.str();
	return true;
}

// each quarter second: look at the file only when it changed, and let time pass for what shows
void toasts_tick(const uint32_t now)
{
	if (toast_file.primed && !SDL_TICKS_PASSED(now, toast_file.next)) {
		return;
	}
	toast_file.next = now + 250;
	std::string text;
	long long stamp = -1;
	if (!toast_file.primed) {
		const char* named = std::getenv("MIDIDOS_TOASTS");
		toast_file.path   = named && *named ? named : "/run/r3i6nos-hotplug/events";
		read_toast_file(text, stamp);
		toasts.prime(text); // what is there now is history
		toast_file.stamp  = stamp;
		toast_file.primed = true;
		return;
	}
	bool changed = toasts.tick(now);
	struct stat st;
	if (stat(toast_file.path.c_str(), &st) == 0) {
		const long long now_stamp = static_cast<long long>(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec + st.st_size;
		if (now_stamp != toast_file.stamp && read_toast_file(text, stamp)) {
			toast_file.stamp = stamp;
			changed          = toasts.feed(text, now) || changed;
		}
	}
	if (toasts.showing() && toasts.current().number != toast_file.logged) { // so that the run's log says what was shown, and when
		toast_file.logged = toasts.current().number;
		LOG_MSG("notice (%s): %s", toasts.current().error ? "error" : "info", toasts.current().text.c_str());
	}
	if (changed) {
		redraw();
	}
}

bool ui_active()
{
	return pad.ui != Ui::None || pad.osk.open;
}

// what the screen calls the running program
std::string shown_name()
{
	return pad.identity == "shell" ? std::string("DOS prompt") : r3map::base_name(pad.identity);
}

// the file of this program's keymap is the one that names it (never found by its name), and a program with no file has the built-in map
void load_program()
{
	pad.keys.reset_all();
	pad.keys.program.clear();
	pad.file.clear();
	if (pad.keymaps.empty()) {
		return;
	}
	const auto path = r3map::find_file(pad.keymaps, pad.identity);
	if (path.empty()) {
		return;
	}
	std::ifstream file(path);
	if (!file) {
		return;
	}
	for (const auto& line : pad.keys.read(file, true)) {
		LOG_WARNING("PAD: %s: cannot read '%s'", path.c_str(), line.c_str());
	}
	pad.file = path;
	LOG_MSG("PAD: keymap %s for %s", path.c_str(), pad.identity.c_str());
}

// the person's changes for this program go to the card at once, to its own file, never to one that names another program; a failure is shown on the page
void save_keymap()
{
	pad.save_failed = false;
	if (pad.keymaps.empty()) {
		pad.save_failed = true;
		return;
	}
	mkdir(pad.keymaps.c_str(), 0777); // the launcher makes it; this is for a folder taken away meanwhile
	if (pad.file.empty() && pad.keys.any_user()) {
		pad.file = r3map::new_file(pad.keymaps, pad.identity);
	}
	if (pad.file.empty()) {
		return;
	}
	if (!pad.keys.any_user()) {
		std::remove(pad.file.c_str()); // nothing changed any more: no file (it was this program's: it was found by its program line)
		pad.file.clear();
		return;
	}
	std::ofstream file(pad.file, std::ios::trunc);
	file << pad.keys.text(pad.identity);
	file.flush();
	if (!file) {
		pad.save_failed = true;
		LOG_WARNING("PAD: cannot write %s", pad.file.c_str());
	}
}

void read_script(const char* path)
{
	std::ifstream file(path);
	std::string line;
	while (std::getline(file, line)) {
		std::istringstream words(line);
		uint32_t at = 0;
		std::string kind;
		int number = 0, value = 0;
		if (!(words >> at >> kind >> number >> value)) {
			continue;
		}
		Scripted s;
		s.at = at;
		if (kind == "key" || kind == "move" || kind == "click" || kind == "end" || kind == "stall") {
			s.kind = kind[0];
			s.a    = number;
			s.b    = value;
		} else if (kind == "shot") {
			s.event.type      = SDL_USEREVENT;
			s.event.user.code = number;
		} else if (kind == "button") {
			s.event.type           = value ? SDL_JOYBUTTONDOWN : SDL_JOYBUTTONUP;
			s.event.jbutton.button = static_cast<uint8_t>(number);
		} else {
			s.event.type       = SDL_JOYAXISMOTION;
			s.event.jaxis.axis = static_cast<uint8_t>(number);
			s.event.jaxis.value = static_cast<int16_t>(value);
		}
		pad.script.push_back(s);
	}
}

void start()
{
	pad.ready = true;
	pad.began = pad.last = SDL_GetTicks();
	if (const auto path = std::getenv("MIDIDOS_PAD_MAP")) {
		std::ifstream file(path);
		for (const auto& line : pad.keys.read(file, false)) {
			LOG_WARNING("PAD: %s: cannot read '%s'", path, line.c_str());
		}
	}
	if (const auto dir = std::getenv("MIDIDOS_KEYMAPS")) {
		pad.keymaps = dir;
	}
	if (const auto roots = std::getenv("MIDIDOS_ROOTS")) {
		std::stringstream list(roots);
		std::string root;
		while (std::getline(list, root, ':')) {
			pad.roots.push_back(root.empty() || root.back() == '/' ? root : root + "/");
		}
	}
	pad.identity = pad.running.empty() ? "shell" : pad.running.back();
	load_program();
	if (const auto path = std::getenv("MIDIDOS_PAD_SCRIPT")) {
		read_script(path);
	}
	if (SDL_NumJoysticks() > 0 && SDL_JoystickOpen(0)) {
		LOG_MSG("pad: '%s'", SDL_JoystickNameForIndex(0));
	} else {
		LOG_MSG("pad: no joystick found yet");
	}
	SDL_JoystickEventState(SDL_ENABLE);
}

bool increased()
{
	for (int i = 0; i < Buttons; ++i) {
		if (pad.held[i] && pad.keys.map[i].kind == Action::Increase) {
			return true;
		}
	}
	return false;
}

PadKey with_increase(const PadKey k)
{
	if (!increased()) {
		return k;
	}
	switch (k) {
	case RETROK_UP: return RETROK_PAGEUP;
	case RETROK_DOWN: return RETROK_PAGEDOWN;
	case RETROK_LEFT: return RETROK_HOME;
	case RETROK_RIGHT: return RETROK_END;
	default: return k;
	}
}

void tap(const PadKey k)
{
	mm_key(k, true);
	pad.taps.emplace_back(SDL_GetTicks() + TapMs, k);
}

// ---- the on-screen keyboard (r3_osk.h). It takes the D-pad, the right stick, A, B, X, Y, Select, Start and R3 while it shows; L1, R1, L2 and R2 keep
// their jobs, so L2 held types a capital.
bool key_is_held(const PadKey k)
{
	for (int i = 0; i < Buttons; ++i) {
		if (pad.sent[i].kind == Action::Key && pad.sent[i].key == k) {
			return true;
		}
	}
	return false;
}

void send(const r3osk::Press& p)
{
	std::vector<PadKey> mods;
	if (p.ctrl && !key_is_held(RETROK_LCTRL)) {
		mods.push_back(RETROK_LCTRL);
	}
	if (p.alt && !key_is_held(RETROK_LALT)) {
		mods.push_back(RETROK_LALT);
	}
	if (p.shift && !key_is_held(RETROK_LSHIFT)) {
		mods.push_back(RETROK_LSHIFT);
	}
	for (const auto m : mods) {
		mm_key(m, true);
	}
	mm_key(p.key, true);
	const uint32_t at = SDL_GetTicks() + TapMs;
	pad.taps.emplace_back(at, p.key);
	for (const auto m : mods) {
		pad.taps.emplace_back(at, m);
	}
}

// the keyboard chose a key for a button of the Keymap page
void bind_chosen()
{
	const auto c = pad.osk.chosen;
	const int button = pad.picking_for;
	Action a;
	switch (c.kind) {
	case r3osk::Cell::Key:
	case r3osk::Cell::Ctrl:
	case r3osk::Cell::Alt:
	case r3osk::Cell::Shift: a = r3map::key(c.key); break;
	case r3osk::Cell::Mouse: a = r3map::click(c.mouse); break;
	case r3osk::Cell::Nothing: a = {}; break;
	default: return;
	}
	if (button >= 0) {
		pad.keys.set(button, a);
		save_keymap();
	}
	r3osk::Press unused;
	pad.osk.act(r3osk::Act::Close, unused);
	pad.picking_for = -1;
	redraw();
}

void osk_act(const r3osk::Act what)
{
	r3osk::Press p;
	if (pad.osk.act(what, p)) {
		send(p);
	}
	if (pad.osk.pick && pad.osk.has_chosen) {
		bind_chosen();
	}
}

void osk_direction(const PadKey k)
{
	using r3osk::Act;
	switch (k) {
	case RETROK_UP: osk_act(Act::Up); break;
	case RETROK_DOWN: osk_act(Act::Down); break;
	case RETROK_LEFT: osk_act(Act::Left); break;
	case RETROK_RIGHT: osk_act(Act::Right); break;
	case RETROK_PAGEUP: osk_act(Act::PageUp); break;
	case RETROK_PAGEDOWN: osk_act(Act::PageDown); break;
	case RETROK_HOME: osk_act(Act::Home); break;
	case RETROK_END: osk_act(Act::End); break;
	default: break;
	}
}

void osk_button(const int number)
{
	using r3osk::Act;
	switch (number) {
	case Up: osk_direction(with_increase(RETROK_UP)); break;
	case Down: osk_direction(with_increase(RETROK_DOWN)); break;
	case Left: osk_direction(with_increase(RETROK_LEFT)); break;
	case Right: osk_direction(with_increase(RETROK_RIGHT)); break;
	case A: osk_act(Act::Type); break;
	case B: osk_act(Act::Close); pad.picking_for = -1; break; // B ends a pick without a choice
	case X: osk_act(Act::Delete); break;
	case Y: osk_act(Act::Layer); break;
	case Select: osk_act(Act::Move); break;
	case Start: osk_act(Act::Enter); break;
	default: osk_act(Act::Close); pad.picking_for = -1; break;
	}
}

// ---- the menu and the Keymap page

void close_all()
{
	pad.ui          = Ui::None;
	pad.picking_for = -1;
	pad.armed       = false;
	if (pad.osk.open) {
		r3osk::Press unused;
		pad.osk.act(r3osk::Act::Close, unused);
	}
	redraw();
}

void menu_choose()
{
	switch (pad.menu_row) {
	case 0: pad.ui = Ui::Keymap; pad.keymap_row = 0; pad.armed = false; pad.save_failed = false; break;
	case 1: pad.ui = Ui::None; tap(RETROK_F10); break; // the program's own menu, which L1 + R1 used to send
	case 2: pad.ui = Ui::None; pad.osk.toggle(); break;
	default: pad.ui = Ui::None; break;
	}
	redraw();
}

void list_move(int& row, const int count, const PadKey k)
{
	switch (k) {
	case RETROK_UP: row = (row + count - 1) % count; break;
	case RETROK_DOWN: row = (row + 1) % count; break;
	case RETROK_PAGEUP: row = 0; break;
	case RETROK_PAGEDOWN: row = count - 1; break;
	default: return;
	}
	pad.armed = false;
	redraw();
}

void keymap_pick()
{
	pad.picking_for = Remappable[pad.keymap_row];
	pad.osk.toggle(); // opens it, on the first key of the abc layer
	pad.osk.pick  = true;
	pad.osk.layer = pad.osk.row = pad.osk.col = 0;
	redraw();
}

void ui_direction(const PadKey k)
{
	if (pad.osk.open) {
		osk_direction(k);
	} else if (pad.ui == Ui::Menu) {
		list_move(pad.menu_row, MenuItems, k);
	} else if (pad.ui == Ui::Keymap) {
		list_move(pad.keymap_row, 10, k);
	}
}

void ui_button(const int number)
{
	if (pad.osk.open) {
		osk_button(number);
		return;
	}
	if (pad.ui == Ui::Menu) {
		switch (number) {
		case Up: ui_direction(with_increase(RETROK_UP)); break;
		case Down: ui_direction(with_increase(RETROK_DOWN)); break;
		case A: menu_choose(); break;
		case B: pad.ui = Ui::None; redraw(); break;
		default: if (pad.keys.map[number].kind == Action::Osk) { pad.ui = Ui::None; redraw(); } break;
		}
		return;
	}
	// the Keymap page
	if (number != Y) {
		pad.armed = false;
	}
	switch (number) {
	case Up: ui_direction(with_increase(RETROK_UP)); break;
	case Down: ui_direction(with_increase(RETROK_DOWN)); break;
	case A: keymap_pick(); break;
	case X: // this row goes back to what it was without the person's change
		pad.keys.reset(Remappable[pad.keymap_row]);
		save_keymap();
		redraw();
		break;
	case Y: // every row, asked first: a second Y
		if (pad.armed) {
			pad.keys.reset_all();
			save_keymap();
			pad.armed = false;
		} else {
			pad.armed = true;
		}
		redraw();
		break;
	case B: pad.ui = Ui::Menu; redraw(); break;
	default: if (pad.keys.map[number].kind == Action::Osk) { pad.ui = Ui::Menu; redraw(); } break;
	}
}

bool ui_takes(const int number)
{
	if (!ui_active()) {
		return false;
	}
	switch (number) {
	case Up: case Down: case Left: case Right: case A: case B: case X: case Y: case Select: case Start: return true;
	default: return pad.keys.map[number].kind == Action::Osk;
	}
}

void button(const int number, const bool down)
{
	if (number < 0 || number >= Buttons || pad.held[number] == down) {
		return;
	}
	pad.held[number] = down;
	if (down) {
		// L1 and R1 together open the menu (it was F10 until 2026-12-09; the menu sends F10 on request), or close what is open
		if ((number == L1 && pad.held[R1]) || (number == R1 && pad.held[L1])) {
			const int other = number == L1 ? R1 : L1;
			if (pad.sent[other].kind == Action::Key) {
				mm_key(pad.sent[other].key, false);
				pad.sent[other] = {};
			}
			if (ui_active()) {
				close_all();
			} else {
				pad.ui       = Ui::Menu;
				pad.menu_row = 0;
				redraw();
			}
			return;
		}
		// L1 and R2 together send `]` (ansiapps' "show what the layout hides"), instead of Alt and Ctrl; nothing while a menu shows
		if ((number == L1 && pad.held[R2]) || (number == R2 && pad.held[L1])) {
			const int other = number == L1 ? R2 : L1;
			if (pad.sent[other].kind == Action::Key) {
				mm_key(pad.sent[other].key, false);
				pad.sent[other] = {};
			}
			pad.sent[number] = {};
			if (!ui_active()) {
				tap(RETROK_RIGHTBRACKET);
			}
			return;
		}
		if (ui_takes(number)) {
			pad.sent[number] = {};
			ui_button(number);
			return;
		}
		auto action = pad.keys.map[number];
		if (action.kind == Action::Key) {
			action.key = with_increase(action.key);
			mm_key(action.key, true);
		} else if (action.kind == Action::Click) {
			mm_mouse_button(action.click, true);
		} else if (action.kind == Action::Osk) {
			pad.osk.toggle();
		}
		pad.sent[number] = action;
	} else {
		const auto action = pad.sent[number];
		if (action.kind == Action::Key) {
			mm_key(action.key, false);
		} else if (action.kind == Action::Click) {
			mm_mouse_button(action.click, false);
		}
		pad.sent[number] = {};
	}
}

// how far past the dead zone, 0 to 1, keeping the sign
float pushed(const float value)
{
	const float size = std::fabs(value);
	if (size <= Dead) {
		return 0.0f;
	}
	return std::copysign(std::min(1.0f, (size - Dead) / (1.0f - Dead)), value);
}

void sticks(const float seconds)
{
	// the left stick moves the pointer (paused while something shows over the picture)
	const float speed = ui_active() ? 0.0f : PixelsASec * (increased() ? Increased : 1.0f) * seconds;
	pad.rest_x += pushed(pad.axis[0]) * speed;
	pad.rest_y += pushed(pad.axis[1]) * speed;
	const float dx = std::trunc(pad.rest_x), dy = std::trunc(pad.rest_y);
	if (dx != 0.0f || dy != 0.0f) {
		pad.rest_x -= dx;
		pad.rest_y -= dy;
		mm_mouse_move(static_cast<int>(dx), static_cast<int>(dy));
	}
	// the right stick steps the selection, as the D-pad does
	const auto step = [&](float& kept, const float value, const PadKey back, const PadKey forth) {
		const float amount = pushed(value);
		if (amount == 0.0f) {
			kept = 0.0f;
			return;
		}
		if (kept == 0.0f) {
			kept = std::copysign(0.999f, amount); // the first step comes at once
		}
		kept += amount * StepsASec * seconds;
		if (std::fabs(kept) >= 1.0f) {
			const PadKey stepped = with_increase(kept > 0 ? forth : back);
			if (ui_active()) {
				ui_direction(stepped);
			} else {
				tap(stepped);
			}
			kept -= std::copysign(1.0f, kept);
			if (kept == 0.0f) {
				kept = std::copysign(0.001f, amount);
			}
		}
	};
	step(pad.steps_x, pad.axis[2], RETROK_LEFT, RETROK_RIGHT);
	step(pad.steps_y, pad.axis[3], RETROK_UP, RETROK_DOWN);
}

// ---- drawing: a small painter over SDL's renderer, with DOSBox's 8x8 font, scaled to the screen (1.5 screen pixels to a font pixel at 640 wide)

struct Rgb {
	Uint8 r, g, b;
};
constexpr Rgb White = {0xff, 0xff, 0xff}, Soft = {0xc8, 0xd0, 0xe0}, Slate = {0x3a, 0x42, 0x57}, Gold = {0xff, 0xd2, 0x4a}, Green = {0x6f, 0xd0, 0x8c},
              Dark = {0x10, 0x10, 0x10}, Panel = {0x1c, 0x20, 0x2b}, Edge = {0xd8, 0xde, 0xe9}, Red = {0xff, 0x6b, 0x6b};

class Painter {
public:
	explicit Painter(SDL_Renderer* renderer) : r(renderer)
	{
		SDL_RenderGetViewport(r, &saved_view);
		SDL_RenderSetViewport(r, nullptr); // the whole window, not the picture's rectangle
		SDL_RenderGetViewport(r, &view);
		SDL_GetRenderDrawColor(r, &sr, &sg, &sb, &sa);
		SDL_GetRenderDrawBlendMode(r, &blend);
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
		k    = std::max(0.5f, view.w / 640.0f);
		px   = 1.5f * k;
		gw   = static_cast<int>(8 * px);
		gh   = static_cast<int>(8 * px);
		edge = static_cast<int>(8 * k);
	}
	~Painter()
	{
		SDL_SetRenderDrawColor(r, sr, sg, sb, sa);
		SDL_SetRenderDrawBlendMode(r, blend);
		SDL_RenderSetViewport(r, &saved_view);
	}
	Painter(const Painter&) = delete;
	Painter& operator=(const Painter&) = delete;

	void fill(const int x, const int y, const int w, const int h, const Rgb c)
	{
		SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
		const SDL_Rect rect = {x, y, w, h};
		SDL_RenderFillRect(r, &rect);
	}
	void glyph(const int x, const int y, const uint8_t code, const Rgb c)
	{
		SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
		SDL_Rect rects[64];
		int n = 0;
		for (int gy = 0; gy < 8; ++gy) {
			const uint8_t bits = small_font[code * 8 + gy];
			for (int gx = 0; gx < 8; ++gx) {
				if (bits & (0x80 >> gx)) {
					const int x0 = x + static_cast<int>(gx * px), x1 = x + static_cast<int>((gx + 1) * px);
					const int y0 = y + static_cast<int>(gy * px), y1 = y + static_cast<int>((gy + 1) * px);
					rects[n++]   = {x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)};
				}
			}
		}
		if (n) {
			SDL_RenderFillRects(r, rects, n);
		}
	}
	void text(const int x, const int y, const std::string& s, const Rgb c)
	{
		for (size_t i = 0; i < s.size(); ++i) {
			glyph(x + static_cast<int>(i) * gw, y, static_cast<uint8_t>(s[i]), c);
		}
	}
	// a framed panel `w` by `h` pixels, centred across, `from_top` or at the bottom or in the middle; returns its top left corner
	std::pair<int, int> panel(const int w, const int h, const int where /* 0 bottom, 1 top, 2 middle */)
	{
		const int x = view.x + (view.w - w) / 2;
		const int gap = static_cast<int>(4 * k);
		const int y = where == 1 ? view.y + gap : where == 2 ? view.y + (view.h - h) / 2 : view.y + view.h - h - gap;
		fill(x - 2, y - 2, w + 4, h + 4, Edge);
		fill(x, y, w, h, Panel);
		return {x, y};
	}

	float k = 1.0f, px = 1.5f;
	int gw = 12, gh = 12, edge = 8;
	SDL_Rect view = {};

private:
	SDL_Renderer* r;
	SDL_Rect saved_view = {};
	Uint8 sr = 0, sg = 0, sb = 0, sa = 0;
	SDL_BlendMode blend = SDL_BLENDMODE_NONE;
};

struct Line {
	std::string text;
	bool here    = false; // the cursor row
	bool changed = false; // the person's own setting
};

constexpr int ListChars = 38;

// a list in a panel: a title, a line saying which program it is for, rows, two lines of help
void draw_list(Painter& p, const std::string& title, const std::string& sub, const std::vector<Line>& lines, const std::string& help1, const std::string& help2)
{
	const int lh = static_cast<int>(p.gh + 6 * p.k);
	const int rows = static_cast<int>(lines.size());
	const int w = ListChars * p.gw + 2 * p.edge, h = (rows + 4) * lh + 2 * p.edge;
	const auto [x, y] = p.panel(w, h, 2);
	p.text(x + p.edge, y + p.edge / 2, title, White);
	p.text(x + p.edge, y + p.edge / 2 + lh, sub, Soft);
	for (int i = 0; i < rows; ++i) {
		const int ry = y + p.edge + (i + 2) * lh;
		const auto& l = lines[static_cast<size_t>(i)];
		if (l.here) {
			p.fill(x + p.edge / 2, ry - 2, w - p.edge, lh - 2, Gold);
		}
		p.text(x + p.edge, ry + 2, l.text, l.here ? Dark : l.changed ? Green : White);
	}
	p.text(x + p.edge, y + p.edge + (rows + 2) * lh + 2, help1, Soft);
	p.text(x + p.edge, y + p.edge + (rows + 3) * lh + 2, help2, Soft);
}

// the end of a path that does not fit: ".../DOSBOOT/KEEN1/KEEN1.EXE"
std::string path_tail(const std::string& path, const size_t n)
{
	return path.size() <= n ? path : "..." + path.substr(path.size() - (n - 3));
}

std::string padded(const std::string& s, const size_t n)
{
	return s.size() >= n ? s.substr(0, n) : s + std::string(n - s.size(), ' ');
}

void draw_menu(Painter& p)
{
	static const char* const items[MenuItems] = {"Keymap", "Send F10 to the program", "On-screen keyboard", "Resume"};
	std::vector<Line> lines;
	for (int i = 0; i < MenuItems; ++i) {
		lines.push_back({items[i], i == pad.menu_row, false});
	}
	draw_list(p, "Menu: " + shown_name(), path_tail(pad.identity == "shell" ? std::string("the prompt itself") : pad.identity, ListChars), lines, "A choose  B or L1+R1 close", "Select+Start held 2 s: leave");
}

void draw_keymap(Painter& p)
{
	static const char* const names[Buttons] = {"B", "A", "X", "Y", "L1", "R1", "L2", "R2", "Up", "Down", "Left", "Right", "Select", "Start", "L3", "R3", "Fn"};
	std::vector<Line> lines;
	for (int i = 0; i < 10; ++i) {
		const int b = Remappable[i];
		std::string t = padded(names[b], 7) + padded(r3map::action_label(pad.keys.map[b]), 24) + (pad.keys.user[b] ? "*" : " ");
		lines.push_back({t, i == pad.keymap_row, pad.keys.user[b]});
	}
	const std::string help1 = pad.armed ? "Y again: every row back to default" : pad.save_failed ? "NOT SAVED: no writable KEYMAPS folder" : "A change  X row default  Y all";
	draw_list(p, "Keymap: " + shown_name(), "for " + path_tail(pad.identity == "shell" ? std::string("the prompt itself") : pad.identity, ListChars - 4), lines, help1, "B back  * = changed by you");
}

void draw_osk(Painter& p)
{
	const int cw = static_cast<int>(44 * p.k), ch = static_cast<int>(18 * p.k);
	const int pw = r3osk::Cols * cw + 2 * p.edge;
	const int ph = (r3osk::Rows + 3) * ch + 2 * p.edge;
	const auto [x0, y0] = p.panel(pw, ph, pad.osk.top ? 1 : 0);
	static const char* const layer_names[r3osk::Layers] = {"abc", "ABC", "#+=", "fn"};
	std::string head;
	if (pad.osk.pick && pad.picking_for >= 0) {
		static const char* const names[Buttons] = {"B", "A", "X", "Y", "L1", "R1", "L2", "R2", "Up", "Down", "Left", "Right", "Select", "Start", "L3", "R3", "Fn"};
		head = std::string("Key for ") + names[pad.picking_for] + "  layer " + layer_names[pad.osk.layer];
	} else {
		head = std::string("Keyboard  layer ") + layer_names[pad.osk.layer];
	}
	p.text(x0 + p.edge, y0 + p.edge / 2, head, White);
	for (int row = 0; row < r3osk::Rows; ++row) {
		for (int col = 0; col < r3osk::Cols; ++col) {
			const auto cell = r3osk::cell_at(pad.osk.layer, row, col, pad.osk.pick);
			const int x = x0 + p.edge + col * cw, y = y0 + p.edge + (row + 1) * ch;
			const bool here = row == pad.osk.row && col == pad.osk.col;
			const bool held = (cell.kind == r3osk::Cell::Shift && pad.osk.shift) || (cell.kind == r3osk::Cell::Ctrl && pad.osk.ctrl) ||
			                  (cell.kind == r3osk::Cell::Alt && pad.osk.alt);
			if (cell.kind == r3osk::Cell::Blank && !here) {
				continue;
			}
			// the cursor: dark on gold; a modifier that is down: dark on green; the others: white on slate
			const Rgb bg = here ? Gold : held ? Green : Slate;
			const Rgb fg = (here || held) ? Dark : White;
			p.fill(x + 1, y + 1, cw - 2, ch - 2, bg);
			int len = 0;
			while (len < 3 && cell.label[len]) {
				++len;
			}
			const int tx = x + (cw - len * p.gw) / 2, ty = y + (ch - p.gh) / 2;
			for (int i = 0; i < len; ++i) {
				p.glyph(tx + i * p.gw, ty, cell.label[i], fg);
			}
		}
	}
	const int hy = y0 + p.edge + (r3osk::Rows + 1) * ch + 2;
	if (pad.osk.pick) {
		p.text(x0 + p.edge, hy, "A pick this key  Y layer  B cancel", Soft);
		p.text(x0 + p.edge, hy + ch, "fn layer: mouse buttons, or nothing", Soft);
	} else {
		p.text(x0 + p.edge, hy, "A key  X back  Y layer  B close", Soft);
		p.text(x0 + p.edge, hy + ch, "Start Enter  Select top/bottom", Soft);
	}
}

// a notice at the top: one line, cut to the width; an error says how to put it away
void draw_toast(Painter& p)
{
	const auto& t = toasts.current();
	std::string words = t.text;
	if (t.error) {
		words += "  (press a key)";
	}
	const size_t room = static_cast<size_t>(std::max(8, (p.view.w - 6 * p.edge) / p.gw));
	if (words.size() > room) {
		words.resize(room - 3);
		words += "...";
	}
	const int w = static_cast<int>(words.size()) * p.gw + 2 * p.edge, h = p.gh + 2 * p.edge;
	const auto [x, y] = p.panel(w, h, 1);
	p.text(x + p.edge, y + p.edge, words, t.error ? Red : Soft);
}

} // namespace

bool mm_pad_event(const SDL_Event* e)
{
	const SDL_Event& event = *e;
	switch (event.type) {
	case SDL_JOYBUTTONDOWN:
		if (toasts.dismiss(SDL_GetTicks())) { // an error on the screen is dismissed by a button, which is then used up
			LOG_MSG("notice dismissed");
			redraw();
			return true;
		}
		button(event.jbutton.button, true);
		return true;
	case SDL_KEYDOWN:
		if (toasts.dismiss(SDL_GetTicks())) {
			LOG_MSG("notice dismissed");
			redraw();
			return true;
		}
		return false;
	case SDL_JOYBUTTONUP: button(event.jbutton.button, event.type == SDL_JOYBUTTONDOWN); return true;
	case SDL_JOYAXISMOTION:
		if (event.jaxis.axis < 4) {
			pad.axis[event.jaxis.axis] = std::max(-1.0f, event.jaxis.value / 32767.0f);
		}
		return true;
	case SDL_JOYDEVICEADDED: SDL_JoystickOpen(event.jdevice.which); return true;
	case SDL_USEREVENT: mm_screenshot(event.user.code); return true;
	case SDL_JOYHATMOTION:
	case SDL_CONTROLLERAXISMOTION:
	case SDL_CONTROLLERBUTTONDOWN:
	case SDL_CONTROLLERBUTTONUP: return true; // the R36S has no hat, and the pad is read raw
	default: return false;
	}
}

namespace {
void program_changed();
void take_programs()
{
	std::vector<std::pair<bool, std::string>> said;
	{
		const std::lock_guard<std::mutex> hold(programs_lock);
		said.swap(programs_said);
	}
	for (const auto& p : said) {
		if (p.first) {
			if (pad.running.size() < 32) {
				pad.running.push_back(r3map::normalize_identity(p.second, pad.roots));
			}
		} else if (!pad.running.empty()) {
			pad.running.pop_back();
		}
		program_changed();
	}
}
} // namespace

void mm_pad_tick()
{
	if (!pad.ready) {
		start();
	}
	take_programs();
	const uint32_t now = SDL_GetTicks();
	toasts_tick(now);
	while (pad.played < pad.script.size() && now - pad.began >= pad.script[pad.played].at) {
		const Scripted& s = pad.script[pad.played++];
		switch (s.kind) {
		case 'k': mm_key(static_cast<unsigned>(std::max(0, s.a)), s.b); break;
		case 'm': mm_mouse_move(s.a, s.b); break;
		case 'c': mm_mouse_button(s.a, s.b); break;
		case 's': SDL_Delay(static_cast<uint32_t>(std::max(0, s.a))); break; // the loop stands still, as when the screen or a screenshot holds it up
		case 'e':
			LOG_MSG("script: the end");
			mm_quit();
			break;
		default: {
			SDL_Event event = s.event;
			SDL_PushEvent(&event);
		}
		}
	}
	for (size_t i = 0; i < pad.taps.size();) {
		if (SDL_TICKS_PASSED(now, pad.taps[i].first)) {
			mm_key(pad.taps[i].second, false);
			pad.taps.erase(pad.taps.begin() + static_cast<long>(i));
		} else {
			++i;
		}
	}
	if (pad.repaint || pad.osk.dirty) {
		pad.repaint   = false;
		pad.osk.dirty = false;
		mm_repaint(); // something over the picture moved, opened or closed while the picture itself is not changing
	}
	if (now - pad.last >= 8) {
		sticks(std::min(0.1f, (now - pad.last) / 1000.0f));
		pad.last = now;
	}
	if (pad.held[Select] && pad.held[Start]) {
		if (!pad.both_since) {
			pad.both_since = now ? now : 1;
		} else if (now - pad.both_since >= ExitHold) {
			LOG_MSG("Select and Start held: leaving");
			mm_quit();
			pad.both_since = 0;
		}
	} else {
		pad.both_since = 0;
	}
}

namespace {
void program_changed()
{
	if (!pad.ready) {
		return; // start() takes the one in front
	}
	const auto now = pad.running.empty() ? std::string("shell") : pad.running.back();
	if (r3map::same_program(now, pad.identity)) {
		return;
	}
	if (ui_active()) {
		close_all(); // the program the Keymap page was for has changed
	}
	pad.identity = now;
	LOG_MSG("pad: now in %s", now.c_str());
	load_program();
}
} // namespace

// The core says a program starts (the host path of its file, or its DOS path for a drive that is not a folder), or, with nothing,
// that the one in front ends. Called on the core's thread.
void mm_pad_program(const char* path)
{
	const std::lock_guard<std::mutex> hold(programs_lock);
	if (programs_said.size() < 256) {
		programs_said.emplace_back(path != nullptr, path ? path : "");
	}
}

// What is shown over the picture: the on-screen keyboard, the menu or the Keymap page. Called by the renderer just before it presents a frame, and by
// mm_repaint when only that changed.
void mm_pad_draw(SDL_Renderer* renderer)
{
	if (!renderer || (!ui_active() && !toasts.showing())) {
		return;
	}
	Painter painter(renderer);
	if (pad.osk.open) {
		draw_osk(painter);
	} else if (pad.ui == Ui::Menu) {
		draw_menu(painter);
	} else if (ui_active()) {
		draw_keymap(painter);
	}
	if (toasts.showing()) {
		draw_toast(painter);
	}
}

// What shows from the moment the window opens until the program's first picture: the window would be black for seconds otherwise.
void mm_splash_draw(SDL_Renderer* renderer, const double seconds)
{
	if (!renderer) {
		return;
	}
	Painter p(renderer);
	const std::string title = "MIDIDOS";
	char line[64];
	std::snprintf(line, sizeof line, "Starting DOS  %d s", static_cast<int>(seconds));
	const std::string second = line;
	const int w = static_cast<int>(std::max(title.size(), second.size())) * p.gw + 2 * p.edge, h = 3 * p.gh + 2 * p.edge;
	const auto [x, y] = p.panel(w, h, 2);
	p.text(x + (w - static_cast<int>(title.size()) * p.gw) / 2, y + p.edge, title, Gold);
	p.text(x + (w - static_cast<int>(second.size()) * p.gw) / 2, y + p.edge + 2 * p.gh, second, Soft);
}
