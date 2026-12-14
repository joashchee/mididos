# mididos

A DOS host for sound and MIDI, built on the [DOSBox Pure](https://codeberg.org/schelling/dosbox-pure) core. For the R36S
handheld (under [Pockette](https://github.com/joashchee/pockette)), the Mac, iPad and iPhone.

**Early: there is no release. On a real R36S an early build has run a sound benchmark; the on-screen keyboard, the keymaps and
what a program is told about the machine have not run there. Nothing has run on an iPhone or iPad. The Mac app has run
programs without its window; nobody has used its screens yet.**

| Platform | State |
|---|---|
| R36S (Linux, arm64) | a working host (`host/linux`): picture, sound, pad, MIDI in and out. Kept up with all nine loads of a sound benchmark on a unit |
| macOS | an app (`host/apple`), universal, with the recompiler; not released |
| iPadOS, iOS | the same app, interpreter only; compiles, never run |

## Build

Docker (or Colima), for 64-bit ARM Linux:

```sh
scripts/build-linux.sh        # build/linux/mididos, dosbox_pure_libretro.so and LICENCES.txt
tests/test_linux.sh           # runs DOS programs with it, headless, pressing the pad's buttons
tests/test_pad.sh             # the keyboard's and keymaps' logic, on this computer
tests/test_midi.sh            # the MIDI queues and plugging, on this computer
tests/test_report.sh          # what a program is told about the machine, on this computer
tests/test_zip.sh             # the Apple app's unzipping, on a Mac
```

Xcode, for the Apple apps:

```sh
MIDIDOS_UNSIGNED=1 scripts/build-release.sh   # build/release/mididos.app, for this Mac
scripts/build-ios.sh                          # the Xcode project of the iPad and iPhone app (needs XcodeGen)
```

Open a folder, or a zip of one, then choose a program in it (`.EXE`, `.COM` or `.BAT`, with a DOS name). The folder is C:. The Mac's keyboard is
the program's, and its mouse is direct: the DOS pointer is wherever the Mac's is over the picture (a game that turns with
endless mouse movement stops at the picture's edge). On iPad and iPhone a drag moves the mouse, a tap clicks (two fingers: right button), and there is a
keyboard with the keys DOS needs.

How fast is an iPhone or iPad? `scripts/build-speedtest.sh` (Xcode and XcodeGen) makes the project of a small app that runs a
sound benchmark on the device. `tests/test_apple_runner.sh` tries its runner on a Mac.

To test a DOS program of your own on this computer, headless, as the R36S's machine (after the build above):

```sh
scripts/run-dos.sh ~/my-program PROGRAM.EXE /ARGUMENT    # ~/my-program is C:; read what the program wrote there
```

It takes a time limit, other DOSBox settings and scripted pad presses: see the top of the script.

Pockette's graphics image builds it from a pinned commit of this repository (`image/build.sh --config dos`; `--mididos <folder>` takes a
local checkout instead).

## Use

```sh
mididos [--midi hw:1,0,0|none] [--sound-queue MS] [--sound-buffer FRAMES] [--stats FOLDER] [--core FILE] [--option KEY=VALUE] FILE.conf
```

**Sound delay:** 40 ms are queued and the device takes 1024 frames (21 ms) at a time. `--sound-queue` and `--sound-buffer` change
them; shorter is quicker to hear and likelier to crackle. When mididos ends it says how often the sound ran out and why.
`--stats FOLDER` (or `MIDIDOS_STATS_DIR`) also writes the figures for tuning: `run.txt` (queue levels, frame times, idle time, CPU by thread, the clock and heat, MIDI timings, and what to try), `timeline.tsv` (a row a second) and `underruns.tsv`.

**MIDI, both ways:** a USB MIDI device (class-compliant) gets what the DOS program sends to its MPU-401 (port 330h), and
what it plays arrives there, in UART mode with the MPU-401's interrupt (IRQ 9). There is nothing to set, and it may be plugged
in or pulled out while the program runs. A program is told there is MIDI (`AH_SOUND`) only when a device was there at the start.
`--midi` names a device instead, or `none` turns this off. A configuration that chooses a synthesizer of its own (a SoundFont or
ROMs in `midiconfig`) keeps it. Tested with files in place of a device; not yet with a real one.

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
keyboard.** **L1+R1 opens a menu**: Keymap, Send F10 to the program, On-screen keyboard, Resume. **Select and Start held two
seconds leave.**

The Keymap page changes what the D-pad, A, B, X, Y, Select and Start send, for the program that is running. Set `MIDIDOS_KEYMAPS`
to a folder to keep them; each program gets a text file there that names it by its path. `MIDIDOS_PAD_MAP` names a file of
`button = key` lines that replace the defaults.

Long file names work for DOS programs that ask for them (INT 21h AH=71h), in folders mounted from the computer.

## What a program is told about the machine

DOS cannot tell an R36S from a desktop PC, so mididos says. Before the commands in `[autoexec]` it sets `ANSIHOST=1` (the format's
version) and:

| Variable | Says | Example |
|---|---|---|
| `AH_HOST` | what is saying it | `mididos 0.2.1` |
| `AH_DEVICE` | `r36s`, or `unknown` | `r36s` |
| `AH_CYCLES` | the DOSBox cycles; `0` when not a fixed number | `8000` |
| `AH_MEMORY` | megabytes | `16` |
| `AH_SOUND` | the sound there is: `gus,sb16,opl,speaker,lpt,midi` (`midi` only when a MIDI device was there at the start) | `gus,sb16,opl,speaker,lpt` |
| `AH_INPUT` | `pad,touch,mouse,keyboard` | `pad,mouse,keyboard` |
| `AH_LFN` | `1`: long file name calls work | `1` |
| `AH_MIXER` | `0` when there is nothing to spare for mixing sound in software (an R36S at up to 8000 cycles), else `auto` | `0` |
| `AH_CELLS` | the cell screen (below): `64x24` on an R36S, else `80x30` | `64x24` |
| `AH_RATE` | `auto`; left out when `AH_MIXER` is `0` | |

The same is written as `key=value` lines to `ANSIHOST.TXT` in the temporary folder (`/tmp`), or to the file `MIDIDOS_HOST_REPORT`
names, with the board's name, cores and clock added.

## The cell screen

A DOS program can hand mididos characters and colours and have them drawn with the whole of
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

What the R36S has, and whether it is used. **Only the comparison with DOSBox Staging has been measured on a unit**
(`docs/BENCHMARK.md`); the rows below have not been measured one by one.

| Considered | State | Why |
|---|---|---|
| Real-time priority | used under Pockette | its launcher sets `SCHED_FIFO` on SDL's sound thread only; never the emulation thread |
| More cores | partly used | DOSBox Pure emulates on one thread; the host draws and queues sound on another. To try: pinning, measured per thread first |
| The CPU's instructions | used | `-mcpu=cortex-a35` and the ARM64 recompiler; never `-march=native` |
| GPU | used | SDL2's OpenGL ES renderer; only changed rows are uploaded. To try: the palette lookup in a shader |
| Video decoder, 2D engine | not used | nothing to decode; the mainline kernel has no RGA |
| Runtime and build | to try | link-time and profile-guided optimisation (`-O2` today, as DOSBox Pure's own build) |
| Memory | as is | about 210 MB peak in a container; to measure on a unit |
| Storage | as is | the program runs from the card |
| Battery | measured once | 2.48 W in the sound benchmark, against 2.34 W for DOSBox Staging |

## Licence

Whoever passes a build on passes its `LICENCES.txt` and its source with it: `scripts/build-source.sh` makes the source archive,
the core included with our changes.

GPL-2.0-or-later (`LICENSE`, `NOTICE`). DOSBox Pure is by Bernhard Schelling, on DOSBox by the DOSBox team. No DOS programs,
games, BIOS files or sound banks are included. The name "mididos" and its artwork are reserved.
