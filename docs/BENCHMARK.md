# Comparing MIDIDOS with DOSBox Staging

The benchmark is IO Checker for DOS's self-run (`IOCHECK /A`; ansiapps, free): nine sound loads, from 14 UltraSound voices to
68 voices over UltraSound, FM, Sound Blaster PCM, the PC speaker and a printer-port DAC. For each it reports its own clock as a
share of real time: **97 % or more means the emulator kept up**.

Pockette's **DOS IO Check** ran it once under DOSBox Staging 0.81.2 and once under MIDIDOS, cooling the unit between them. Since
2026-12-12 Pockette carries only MIDIDOS, so it runs MIDIDOS alone; a new comparison needs DOSBox Staging from elsewhere, set as
below.

## The same for both

S3 SVGA, 16 MB, the ARM64 recompiler, **8000 cycles fixed**, Sound Blaster 16 at 220/7/1/5, FM by DBOPL, UltraSound at
240/5/3, a printer-port DAC, 48 kHz, only the changed rows of the picture uploaded, SDL2 on OpenGL ES, sound to the same ALSA
device with its thread at real-time priority, the same CPU and memory clocks and GPU driver.

## Not the same, and why the result is still worth having

These are what is being compared:

- **Emulator base.** DOSBox Pure grew from DOSBox SVN; DOSBox Staging 0.81.2 has its own mixer, resampler and drawing.
- **Threads.** DOSBox Pure emulates on one thread while the host mixes and draws on another. Staging does most of it on one.
  So compare the **whole process's CPU** (the report's "CPU, one core=100"), not the busiest thread.
- **Patches.** Both have long file names and an on-screen keyboard; they change nothing the benchmark measures. MIDIDOS also
  charges the recompiler a cycle for each element of a repeated copy (`core/rep-cycles.patch`), so at the same 8000 cycles a
  program that copies much memory gets less done under MIDIDOS. The results below are from before that change.
- **What the program is told.** MIDIDOS sets variables that describe the machine (`docs/HOST.md`); DOSBox Staging does not. A program
  that reads them may use less under MIDIDOS, so check that a benchmark's loads are the same under both.
- **Underruns** are counted by each program its own way. Do not compare them.

## Results

**On an R36S** (one run, 2026-12-10, Pockette, CPU at 1416 MHz, a build from before the variables above):

| | DOSBox Staging 0.81.2 | MIDIDOS |
|---|---|---|
| Sound loads kept up | 4 of 9 | **9 of 9** |
| Power | 2.34 W | 2.48 W |
| Peak temperature | 60 C | 70 C |

MIDIDOS sounded much better by ear. It also logged 772 sound underruns, which are still to be looked at.

A second run (2026-12-12, the same unit, a MIDIDOS build of 2026-12-11): 5 of 9 loads for DOSBox Staging, **9 of 9** for MIDIDOS;
2.34 W against 2.54 W, 68 C against 77 C, the whole process 93 % of one core against 112 %. MIDIDOS logged 923 underruns that
could not be heard: Staging's half stuttered, MIDIDOS's was clean.

In a container on an Apple silicon Mac (2026-12-10; software rendering, no real sound card) both engines kept all nine loads
and IO Checker measured the same machine on each (59 redraws a second at 640x480, 24 voices mixable in software), which says
the two get the same cycle budget. It says nothing about speed on the R36S. There MIDIDOS read 98 to 99 %: the container's
dummy sound device takes samples slowly and the host paces itself to the sound.
