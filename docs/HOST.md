# The R36S host, and the DOSBox engine

What this branch, `main`, holds: a thin Linux program (`host/linux`) that loads a DOS engine and gives it a screen, sound, the handheld's pad and MIDI. It takes either of two engines:

- **the MIDIDOS engine**, of the branch [`ios`](https://github.com/joashchee/mididos/tree/ios), which the app is made of;
- **the DOSBox engine**, [DOSBox Pure](https://codeberg.org/schelling/dosbox-pure) with a few changes (`NOTICE`): what Pockette carries on the R36S today, and what the other is compared with.

There is an older Mac app with the DOSBox engine here too (`host/apple`). It was never released; MIDIDOS for the Mac is made from the branch `ios`.

## State

**Version 0.7.0. There is nothing to download yet: build it from source.** What changed is in `CHANGELOG.md`.

| Platform | State |
|---|---|
| R36S (`host/linux`) | works: picture, sound, pad, MIDI in and out, a built-in synthesizer. Pockette's DOS engine |
| macOS 13 or later (`host/apple`) | an app, universal, with the recompiler. It has run programs without its window; its screens have not been checked by a person |

**On a real R36S so far:** the sound benchmark, all nine loads kept up in both runs (`docs/BENCHMARK.md`); MIDI both ways with one USB device
(0.2.1); the built-in synthesizer started, with no sound dropouts logged (0.3.0); and the host with the MIDIDOS engine (2026-12-30), fast enough, with short gaps in the sound in some runs.
**Not yet there:** 0.4.0 and later with the DOSBox engine, and any music program with a MIDI device. The on-screen keyboard, the keymaps, the cell screen and
what a program is told about the machine were tested on a computer only.

## Build

Docker (or Colima), for 64-bit ARM Linux:

```sh
scripts/build-linux.sh        # build/linux: mididos, dosbox_pure_libretro.so, the sound bank and LICENCES.txt
tests/test_linux.sh           # runs DOS programs with it, headless, pressing the pad's buttons
tests/test_pad.sh             # the keyboard's and keymaps' logic, on this computer
tests/test_midi.sh            # the MIDI queues and plugging, on this computer
tests/test_report.sh          # what a program is told about the machine, on this computer
tests/test_perf.sh            # the figures of a run (--stats), on this computer
tests/test_sound_apart.sh     # the sound goes on while the picture stands still (needs a build for the MIDIDOS engine and that engine)
tests/test_synth.sh           # the built-in synthesizer, on this computer (needs Rust)
sh tests/test_compat.sh       # the list of programs tried is well formed and up to date
tests/test_archives.sh        # the Mac app's unpacking of old archives, on a Mac
tests/test_drives.sh          # the Mac app's own C: and D:, on a Mac
tests/test_apple_runner.sh    # the Mac app's runner, on a Mac
```

GitHub builds the Linux host and runs its tests (Linux, pad, MIDI, report, synthesizer) at each push (`.github/workflows/test.yml`).

**For the MIDIDOS engine** (the branch `ios`) the host is built without DOSBox Pure, in the same container: `make host SYNTH=1 ENGINE=1 OUT=build/linux-engine`.
It looks for `mididos_libretro.so`, which that branch makes (`make -C host/libretro`), beside itself. `LICENSE-EXCEPTION` allows the two to be combined,
and `scripts/check-engine-build.sh` checks such a build.

Xcode, for the Mac app:

```sh
MIDIDOS_UNSIGNED=1 scripts/build-release.sh   # build/release/mididos.app, for this Mac
                                              # MIDIDOS_SHIPPED=FOLDER: with the DOS program in shipped/PIN, from that folder
```

The app keeps two drives: C: (`DOSBOOT`) for programs and D: (`DOSDATA`) for what is made with them; Show Drives in Finder opens them. An archive
(ZIP, LZH, ARJ, ARC, ZOO, or a program that unpacks itself and is one of these; `host/apple/Unpack`) gets a folder of its own on C:. A folder of yours can be opened too: it is C: where it is, with the same D:. Then choose a program
(`.EXE`, `.COM` or `.BAT`, with a DOS name). The Mac's keyboard is
the program's, and its mouse is direct: the DOS pointer is wherever the Mac's is over the picture (a game that turns with
endless mouse movement stops at the picture's edge).

To test a DOS program of your own on this computer, headless, as the R36S's machine (after the build above):

```sh
scripts/run-dos.sh ~/my-program PROGRAM.EXE /ARGUMENT    # ~/my-program is C:; read what the program wrote there
```

It takes a time limit, other DOSBox settings and scripted pad presses: see the top of the script.

Pockette's graphics image builds it from a pinned commit of this repository (`image/build.sh --config dos`; `--mididos <folder>` takes a
local checkout instead).

## Use

```sh
mididos [--midi hw:1,0,0|none] [--synth none] [--soundfont FILE|none] [--sound-queue MS] [--sound-buffer FRAMES]
        [--stats FOLDER] [--core FILE] [--option KEY=VALUE]... FILE.conf
mididos --version
```

**Sound delay:** 40 ms are queued and the device takes 1024 frames (21 ms) at a time. `--sound-queue` and `--sound-buffer` change
them; shorter is quicker to hear and likelier to crackle. When MIDIDOS ends it says how often the sound ran out and why.
`--stats FOLDER` (or `MIDIDOS_STATS_DIR`) also writes the figures for tuning: `run.txt` (queue levels, frame times, idle time, CPU by thread, the clock and heat, MIDI timings, how loud the sound was and for how long there was any, and what to try), `timeline.tsv` (a row a second) and `underruns.tsv`.

**Sound apart from the pictures:** the MIDIDOS engine lets its sound be fetched at any time, so a thread of its own keeps `--sound-queue` milliseconds of it ready, and a picture that takes long (the screen, a screenshot) cannot empty it.
The DOSBox engine gives its sound with each picture, and is queued as before. `--sound with-pictures` (or `MIDIDOS_SOUND=with-pictures`) does so with either, to compare.

**Cores:** a host built for the MIDIDOS engine gives the emulating thread a core of its own when there are three or more; `--cores off` (or `MIDIDOS_CORES=off`)
leaves it to the system.

The window shows a name and the seconds until the program's first picture. The system's notices (headphones, USB, the data card, power) show over the picture from the file `/run/r3i6nos-hotplug/events` (`MIDIDOS_TOASTS` names another): lines of a rising number, `info` or `error`, and the text; those there at the start are not shown, an info notice lasts 3 s, and an error stays until a key or button, which is used up.

**MIDI, both ways:** a USB MIDI device (class-compliant) gets what the DOS program sends to its MPU-401 (port 330h), and
what it plays arrives there with the MPU-401's interrupt (IRQ 9), in UART mode and, for old sequencers that record that way, in intelligent mode. There is nothing to set, and it may be plugged
in or pulled out while the program runs. `--midi` names a device instead, or `none` turns MIDI off. A configuration that chooses a
synthesizer of its own (a SoundFont or ROMs in `midiconfig`) keeps it. Tested with files in place of a device, and on
an R36S with one real device (an M-VAVE FM-1, 2026-12-12, version 0.2.1, a DOS test program); not yet with a music program there.

**A built-in General MIDI synthesizer** plays what the program sends while no device takes it, so MIDI music sounds with nothing
plugged in. It is [Neumetik MIDI](../vendor/neumetik-midi) (MIT) playing **Fluid (R3) GM** (MIT, Frank Wen and others), a sampled
General MIDI bank. The bank is read on a thread of its own at low priority while the program starts (148 MB, 152 MB in memory);
until it is in, Neumetik's own synthesized instruments play, and they fill in anything the bank lacks. `--soundfont FILE` (or
`MIDIDOS_SOUNDFONT`) plays another SoundFont or DLS bank, `--soundfont none` only Neumetik's own. MIDIDOS looks for
`FluidR3_GM.sf2` beside the core, then in `/usr/share/mididos`. The synthesizer renders on its own thread, about 37 ms ahead,
which adds that much to the MIDI's delay; a device plugged in takes over and the synthesizer stops its notes. `--synth none`
leaves it out. It is built with `make SYNTH=1` (Rust), which also fetches the bank at a pinned hash (`soundfont/PIN`,
`scripts/fetch-soundfont.sh`); `scripts/build-linux.sh` does. A build without it is as before. It has
started on an R36S (2026-12-17, version 0.3.0: the bank was in after about 2 s, no sound dropouts logged); nobody has listened to it there yet.

**Its level** is set so that the reference song, `STRIVING.MID` (which plays hot), peaks at 0.98 of full scale: 0.874 through a
bank, 0.866 through Neumetik's own instruments, measured by `host/synth/examples/level.rs`. `tests/test_synth.sh` checks it
when `MIDIDOS_CORPUS` names a folder with `mid/STRIVING.MID` (the song is not distributed here; the script has its hash), and
reports the cost. A song hotter than it, or MIDI over the program's own sound, can pass full scale: **a limiter** then turns the sum
down smoothly instead of cutting it off, both sides alike, and lets go over about 150 ms. Sound that fits is not touched. It looks 2 ms ahead, so with
the synthesizer on all sound is 2 ms later. The log says how long it worked and how far down it went. For a unit: `make level SYNTH=1` (in the build container) makes `mididos-level`; run `mididos-level SONG.MID
FluidR3_GM.sf2` there for the song's cost on its processor.

`FILE.conf` is a DOSBox configuration. Start from `config/r36s.conf` and add:

```
[autoexec]
mount c "/path/to/the/program"
c:
PROGRAM.EXE
exit
```

On the R36S's pad: D-pad arrows, A Enter, B Esc, X Backspace, Y Tab, L1 Alt, L2 Shift, R2 Ctrl, Fn F1, R1 with the D-pad Page up
and down, Home and End; the left stick is the mouse, Select and L3 its left button, Start its right. **R3 opens an on-screen
keyboard.** **L1+R1 opens a menu**: Keymap, Send F10 to the program, On-screen keyboard, Resume. **L1+R2 sends `]`**, which
ansiapps' programs take as "show what the small screen hides". **Select and Start held two seconds leave.**

The Keymap page changes what the D-pad, A, B, X, Y, Select and Start send, for the program that is running. Set `MIDIDOS_KEYMAPS`
to a folder to keep them; each program gets a text file there that names it by its path.

### A program's own keymap

A program can ship the buttons it wants in a file named `r3i6nos-pad.txt` in its folder. Pockette hands that file to MIDIDOS for
whatever runs from the folder; by hand, `MIDIDOS_PAD_MAP` names it. It is plain text, one button a line:

```
# My program: A plays, B stops, Select opens Settings
a = space
b = esc
select = f2
start = enter
x = osk
```

- **Buttons:** `a b x y l1 r1 l2 r2 up down left right select start l3 r3 fn`.
- **What a button sends:** a key, `mouse-left`, `mouse-right`, `mouse-middle`, `osk` (the on-screen keyboard), `increase` (what R1
  does: the D-pad sends Page up, Page down, Home and End, and the pointer moves faster) or `none`. Keys: `a`-`z`, `0`-`9`, `f1`-`f12`,
  `esc enter space tab backspace up down left right home end pgup pgdn insert delete lshift lctrl lalt minus equals comma period
  slash backslash semicolon quote lbracket rbracket grave`.
- Case and spaces do not matter, `#` starts a comment, a button left out keeps its default, and a line that cannot be read is
  skipped and logged.
- It is one map for the whole program, not one per screen: a program that wants different buttons on different screens reads the
  keys it gets.
- The chords stay as they are whatever the file says: L1+R1 the menu, L1+R2 `]`, Select and Start held to leave.
- A person's own changes on the Keymap page come on top of the file, button by button, and can be undone back to it.

Long file names work for DOS programs that ask for them (INT 21h AH=71h), in folders mounted from the computer.

## What works

`docs/COMPATIBILITY.md` lists the DOS programs that have been tried with this version, what happened and what was not tried: nine MIDI programs in detail (Cakewalk 3.0 and 5.00,
BeatMaster, Composer's Work Bench, QSEQ, KaraDos, GSPLAY and others), and a survey of 89 more that were only started. All were tried on a computer set up as an R36S, none of them on
a real one. It is made from `compat/programs.tsv` and `compat/survey.tsv`; `compat/README.md` says how a row is written. The app for iPhone and iPad has
[a list of its own](https://github.com/joashchee/mididos/blob/ios/docs/COMPATIBILITY.md). Programs are not provided: bring your own.

## What a program is told about the machine

DOS cannot tell an R36S from a desktop PC, so MIDIDOS says. Before the commands in `[autoexec]` it sets `ANSIHOST=1` (the format's
version) and:

| Variable | Says | Example |
|---|---|---|
| `AH_HOST` | what is saying it | `mididos 0.7.0` |
| `AH_DEVICE` | `r36s`, or `unknown` | `r36s` |
| `AH_CYCLES` | the DOSBox cycles; `0` when not a fixed number | `8000` |
| `AH_MEMORY` | megabytes | `16` |
| `AH_SOUND` | the sound there is: `gus,sb16,opl,speaker,lpt,midi` (`midi` when the built-in synthesizer is on or a MIDI device was there at the start) | `gus,sb16,opl,speaker,lpt` |
| `AH_INPUT` | `pad,touch,mouse,keyboard` | `pad,mouse,keyboard` |
| `AH_LFN` | `1`: long file name calls work | `1` |
| `AH_MIDIIN` | `1` when a MIDI device that plays was there at the start: what it plays reaches the MPU-401 (330h, UART mode, IRQ 9); else `0` | `0` |
| `AH_SOUNDIN` | `0`: a program that records from the Sound Blaster gets silence | `0` |
| `AH_MIXER` | `0` when there is nothing to spare for mixing sound in software (an R36S at up to 8000 cycles), else `auto` | `0` |
| `AH_CELLS` | the cell screen (below): `64x24` on an R36S, else `80x30` | `64x24` |
| `AH_RATE` | `auto`; left out when `AH_MIXER` is `0` | |

The same is written as `key=value` lines to `ANSIHOST.TXT` in the temporary folder (`/tmp`), or to the file `MIDIDOS_HOST_REPORT`
names, with the board's name, cores and clock added.

## The cell screen

A DOS program can hand MIDIDOS characters and colours and have them drawn with the whole of
[ANSIapps Mono](https://github.com/joashchee/ansiapps-mono-font): 64 by 24 cells of 10x20 on an R36S, 80 by 30 cells of 8x16
everywhere else, both 640x480 in 256 colours. It sets VESA mode 101h (its palette is the colours) and calls INT 2Fh:

| AX | In | Out |
|---|---|---|
| `E100h`, is it there | | `AL=FFh`, `BX=414Eh`, `DX=1` |
| `E101h`, the screen | | `AL=0`, `BH` columns, `BL` rows, `CH` cell width, `CL` cell height |
| `E102h`, show | `EBX` linear address of the cells (below 1 MB), `CH` columns, `CL` rows, `DL` bit 0: draw every cell | `AL=0`; 1 wrong size, 2 not mode 101h, 3 bad address |

A cell is 8 bytes, row after row: the code point (4 bytes), ink, paper (palette numbers), and 2 bytes of the program's own.
Only cells that changed are drawn, so set `DL` bit 0 after setting a mode. A code point the font lacks draws as a box, and 0
as an empty cell. Tested in a container (`tests/test_linux.sh`), not on a unit.

## Performance

What the R36S has, and whether it is used, with the DOSBox engine unless a row says otherwise. Measured on a unit: the comparison with DOSBox Staging
(`docs/BENCHMARK.md`), and the MIDIDOS engine's speed under this host, 45 million instructions a second at 1416 MHz (2026-12-30). The rows below have not been measured one by one.

| Considered | State | Why |
|---|---|---|
| Real-time priority | used under Pockette | its launcher sets `SCHED_FIFO` on SDL's sound thread only; never the emulation thread. The built-in synthesizer's thread runs at normal priority: to try only if `--stats` shows it late |
| More cores | partly used | DOSBox Pure emulates on one thread; the host draws and queues sound on another; the built-in synthesizer renders on a third, so the emulation thread only adds its samples. To try: pinning, measured per thread first. The synthesizer's cost on a unit is not measured (`--stats` lists its thread, `mididos-synth`). With the MIDIDOS engine the emulating thread has a core to itself and the synthesizer renders on two (tested in a container only) |
| The CPU's instructions | used | `-mcpu=cortex-a35` and the ARM64 recompiler; never `-march=native` |
| GPU | used | SDL2's OpenGL ES renderer; only changed rows are uploaded. To try: the palette lookup in a shader |
| Video decoder, 2D engine | not used | nothing to decode; the mainline kernel has no RGA |
| Runtime and build | to try | link-time and profile-guided optimisation (`-O2` today, as DOSBox Pure's own build) |
| Memory | as is | about 210 MB peak in a container, and 152 MB more for the synthesizer's bank, read at every start; to measure on a unit |
| Storage | as is | the program runs from the card. The bank's 148 MB are read at every start, at low priority: about 2.3 s at the 65 MB/s measured on the first card slot, 8 s at the second's 18 MB/s (estimated, not timed on a unit) |
| Battery | measured twice | 2.48 and 2.54 W in the sound benchmark, against 2.34 W for DOSBox Staging both times |

## Licence

Whoever passes a build on passes its `LICENCES.txt` and its source with it: `scripts/build-source.sh` makes the source archive,
the core included with our changes.

GPL-2.0-or-later (`LICENSE`, `NOTICE`); the Linux host's own files may also be combined with the engine of the branch `ios`, which is not under
the GPL (`LICENSE-EXCEPTION`). DOSBox Pure is by Bernhard Schelling, on DOSBox by the DOSBox team. No DOS programs,
games, BIOS files or sound banks are in this repository. A build may come with two things fetched at their pinned hashes: the Fluid (R3) GM sound bank (MIT, `soundfont/PIN`)
and, in the Mac app, one DOS program, DOSmusic, a work of its own (`shipped/PIN`, `NOTICE`). The name "MIDIDOS" and its artwork are reserved.
