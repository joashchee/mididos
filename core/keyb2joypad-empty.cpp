// Replaced by mididos, 2026-12-10, in place of DOSBox Pure's keyb2joypad.cpp: empty tables, so no game is given an automatic
// gamepad mapping. The upstream file holds data from the Keyb2Joypad project that is marked "Used with permission" and has no
// licence that passes on. mididos reads the pad itself and never used it. SPDX-License-Identifier: GPL-2.0-or-later

#include "keyb2joypad.h"

const Bit32u map_keys[MAP_TABLE_SIZE] = { 0 };   // the lookup stops at the first empty slot
const MAPBucket map_buckets[MAP_BUCKETS] = {};
