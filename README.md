# mididos

A DOS host for sound and MIDI, built on the [DOSBox Pure](https://codeberg.org/schelling/dosbox-pure) core. For the R36S
handheld (under [Pockette](https://github.com/joashchee/pockette)). The core also builds for macOS and iOS.

**Early: nothing here has run on a real R36S, iPhone or iPad, and there is no release.**

| Platform | State |
|---|---|
| R36S (Linux, arm64) | a working host (`host/linux`): picture, sound, pad, MIDI out. Runs a full sound benchmark in a container |
| macOS | the core builds, with the recompiler; no app |
| iPadOS, iOS | the core builds, interpreter only; no app |

## Build

Docker (or Colima), for 64-bit ARM Linux:

```sh
scripts/build-linux.sh        # build/linux/mididos and dosbox_pure_libretro.so
tests/test_linux.sh           # runs DOS programs with it, headless, pressing the pad's buttons
tests/test_pad.sh             # the keyboard's and keymaps' logic, on this computer
```

Xcode, for the Apple cores: `scripts/build-core-apple.sh macos` or `ios`.

Pockette's graphics image builds it with `image/build.sh --config dos --mididos <this folder>`.

## Use

```sh
mididos [--midi hw:1,0,0] [--core FILE] [--option KEY=VALUE] FILE.conf
```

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

## Performance

What the R36S has, and whether it is used. **Nothing here is measured on a unit.** The comparison with DOSBox Staging:
`docs/BENCHMARK.md`.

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
| Battery | to measure | the benchmark records watts when the charger is out |

## Licence

GPL-2.0-or-later (`LICENSE`, `NOTICE`). DOSBox Pure is by Bernhard Schelling, on DOSBox by the DOSBox team. No DOS programs,
games, BIOS files or sound banks are included. The name "mididos" and its artwork are reserved.
