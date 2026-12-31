# MIDIDOS

**A DOS computer for music.** It runs the sequencers, trackers and players of the DOS years, with the sound cards they expect, and connects them to the MIDI keyboards and instruments of today.

**[On the App Store for iPhone and iPad](https://apps.apple.com/app/mididos/id6846281336)** · [Help](https://scorelessmusic.com/mididos/) · [Music programs that work, with films](https://scorelessmusic.com/mididos/programs/)

<img src="https://raw.githubusercontent.com/joashchee/mididos/ios/docs/shots/dosmusic.png" width="270" alt="DOSmusic, the program that comes with MIDIDOS"> <img src="https://raw.githubusercontent.com/joashchee/mididos/ios/docs/shots/impulse-tracker.png" width="270" alt="Impulse Tracker"> <img src="https://raw.githubusercontent.com/joashchee/mididos/ios/docs/shots/qseq.png" width="270" alt="QSEQ, a MIDI sequencer">

- **Five kinds of sound:** FM (OPL3), Sound Blaster 16, Gravis UltraSound, the PC speaker, and a General MIDI synthesizer
- **MIDI both ways:** a keyboard plays the DOS program, the program plays your instruments, by an MPU-401 or a Sound Blaster's MIDI port
- **Recording:** DOS samplers hear the microphone
- **Your own programs:** send an archive, and it is unpacked and its program found. One DOS program comes with it, DOSmusic

It is made for music. Many games and tools run too ([the others](https://scorelessmusic.com/mididos/programs/others/)), but it has no joystick and no CD drive yet.

## The MIDIDOS engine

A machine, a BIOS and a DOS of our own, with nothing from DOSBox: a 486 with the processor of [tiny386](https://github.com/hchunhui/tiny386) and the FM of [ymfm](https://github.com/aaronsgiles/ymfm), both under the BSD licence and changed by us.
It is on the branch **[`ios`](https://github.com/joashchee/mididos/tree/ios)**, with the app, its tests and the record of nearly 300 programs tried in it.

## What is where

| | |
|---|---|
| [`ios`](https://github.com/joashchee/mididos/tree/ios) | the MIDIDOS engine and the app for iPhone, iPad and Mac |
| `main`, this branch | the host for the R36S handheld under [Pockette](https://github.com/joashchee/pockette), which takes either engine, and the DOSBox engine, for the R36S and to compare with: **[docs/HOST.md](docs/HOST.md)**. How to build it, use it, and what ran on a real R36S |

What changed on this branch is in `CHANGELOG.md`.

## Licences

**The two branches are not under the same licence.** `main` is GPL-2.0-or-later (`LICENSE`, `NOTICE`), and the Linux host's own files may also be combined with the MIDIDOS engine (`LICENSE-EXCEPTION`). The branch `ios` is not open source: all rights reserved, but for the parts by others
(its own `LICENSE` and `NOTICE`). No DOS programs are in this repository.
