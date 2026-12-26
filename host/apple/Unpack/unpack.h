// SPDX-License-Identifier: GPL-2.0-or-later
// Opens the archives of the DOS days, held in memory: ZIP (stored, shrunk, imploded, deflated), LHA and LZH (lh0, lh1, lh4 to lh7), ARJ, ARC, ZOO, and programs that unpack
// themselves and are one of these. Every length is checked, and a file is good only when its checksum is right.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct Unpack Unpack;
typedef struct { const char *name; uint32_t size, stamp; } UnpackFile;           // name: UTF-8, / between folders, never above the folder it is unpacked in; stamp: DOS's date << 16 | time
Unpack *unpack_open(const uint8_t *data, size_t size, const char **why);        // the data must stay. NULL: why, for the person
void unpack_free(Unpack *u);
const char *unpack_kind(const Unpack *u);
bool unpack_runs(const Unpack *u);              // it is also a program: one that unpacks itself
int unpack_count(const Unpack *u);              // files; folders are not told
UnpackFile unpack_file(const Unpack *u, int i);
const char *unpack_read(const Unpack *u, int i, uint8_t *out);                  // out: its size. NULL, or what is wrong
