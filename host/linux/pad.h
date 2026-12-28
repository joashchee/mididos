// The pad, the on-screen keyboard and the keymaps (pad.cpp), and what they ask of the host (mididos.c).
// SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
#pragma once

#include <SDL.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// what the core calls the environment with when a program starts (data: its path) or ends (data: nothing); core/program-hook.patch
#define MIDIDOS_ENVIRONMENT_PROGRAM (0x20000 /* RETRO_ENVIRONMENT_PRIVATE */ | 1)

// pad.cpp
bool mm_pad_event(const SDL_Event *event);   // true when the event was the pad's and is used up
void mm_pad_tick(void);                      // each look for host events: sticks, taps, the way out
void mm_pad_draw(SDL_Renderer *renderer);    // what shows over the picture, drawn just before a frame is presented
void mm_splash_draw(SDL_Renderer *renderer, double seconds); // the window before the first picture: a name and the seconds so far
void mm_pad_program(const char *path);       // a program starts (its path) or the one in front ends (NULL); any thread

// mididos.c
void mm_key(unsigned key, int down);         // a libretro key number
void mm_mouse_button(int which, int down);   // 0 left, 1 right, 2 middle
void mm_mouse_move(int dx, int dy);
void mm_quit(void);
void mm_repaint(void);                       // present the last picture again: what is over it changed
void mm_screenshot(int n);                   // tests: the next picture presented is saved in MIDIDOS_SHOT_DIR

#ifdef __cplusplus
}
#endif
