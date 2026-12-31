# Changelog

## Not released yet

- **The MIDIDOS engine is not in this repository any more** (it was the branch `ios` until 2026-12-31). What is here, the R36S host and the DOSBox engine, stays under the GPL. The exception for the host's own files says the same as before without naming a branch.
- **Sound no longer waits for the pictures**, with the MIDIDOS engine: a thread of its own fetches it. On a real R36S 98 % of the gaps in the sound came within 0.15 s of a screenshot, as the queue was filled once a picture only.
  `--sound with-pictures` is the old way. In a container, with the pictures standing still seven times for up to 0.4 s: no silent moment, over a hundred before. Not on a unit yet.
  A script of a run can say `stall MS 0` for that.
- The front page is about MIDIDOS and says where each part is; how to build and use the R36S host is in `docs/HOST.md` now.
- The name is written MIDIDOS wherever a person reads it.
- **A run can be scripted whole** (`MIDIDOS_PAD_SCRIPT`, for tests): keys (`key K 0|1`), the mouse (`move DX DY`, `click B 0|1`) and the end (`end 0 0`) beside the pad's buttons and the
  screenshots. **The run's figures say what was heard:** the loudest of the sound and for how long there was any, in `run.txt`, and each second's loudest in `timeline.tsv` (a last column).
  With the MIDIDOS engine `run.txt` said "the emulating thread 0.0 %" when the program had ended by itself (seen on a unit): mended. Tested in a container, not on a unit.
- **The Linux host for the MIDIDOS engine uses the processor's cores** (`make host ENGINE=1`): on three or more, the emulating thread has one to itself, and the
  threads of the sound and the picture share the others; they go before other programs, none at real-time priority. The synthesizer's voices are rendered on
  two cores; the sound is the same, bit for bit. `--cores off` or `MIDIDOS_CORES=off` leaves it to the system. The run's figures are those of the thread that
  really emulates. A build for DOSBox Pure is as before. Tested in a container, not on a unit.
- **A smooth bar on the cell screen no longer jumps:** six of the letters it is drawn with, the left eighth blocks U+2589 to U+258B and U+258D to U+258F, had
  their widths the wrong way round, in both sizes. Taken from ANSIapps Mono, where it was mended; nothing else in the letters has changed. The cell screen's
  test looks at them now. Tested in a container, not on a unit.

## 0.7.0 (2026-12-29, not released)

- **The Linux host can be made for the MIDIDOS engine** of the branch `ios` (`make host ENGINE=1`): it says so, and looks for `mididos_libretro.so` beside itself.
  `scripts/licences-engine.sh` writes the notices of such a build, and `scripts/check-engine-build.sh` refuses one with anything of DOSBox Pure in it, or
  with something that its notices do not name. A build for DOSBox Pure is as before.
- **The on-screen keyboard, the menu and the notices are drawn with ANSIapps Mono Small**, our own 8x8 letters, in place of DOSBox's. The Linux host has
  nothing of DOSBox Pure in it now and is built without its source. Seen in pictures at 640x480, not on a unit.
- **An exception to the licence of the Linux host's own files** (`LICENSE-EXCEPTION`): they may be combined with the MIDIDOS engine of the branch `ios`,
  which is not under the GPL. Nothing changes for DOSBox Pure and what is taken from it.
- **A file keeps the date a DOS program sets on it** (INT 21h AX=5701h) in a mounted folder, and COPY keeps the date of what it copies. Before, both were
  given the time they were written. Tested on a computer, not on a unit.
- **The Mac app's self-test and the test runner no longer call it a failure** when a program ends before its first picture; the Linux host never did. The
  app still says that the program ended at once.

## 0.6.1 (2026-12-27, not released)

- **Building only; the programs do as in 0.6.0.** The core is made again whenever one of our changes to it is changed: some were not looked at, and a
  source tree already unpacked kept the older version of a patch. The Linux and Mac builds can run at once, and a Linux build no longer makes the Mac
  core be built again.

## 0.6.0 (2026-12-27, not released)

- **Recording in the MPU-401's intelligent mode**, which old sequencers such as Cakewalk 3.0 need: what arrives through MIDI in reaches the program with its
  time, alone or while tracks play, and is passed on to MIDI out (MIDI THRU) as the program asks. Before, they played and recorded nothing. Also data in
  stop mode, stand-by, measure ends, and the system messages a program asks for. Not done: following MIDI clock or tape, starting by a MIDI Start from
  outside, and the metronome's sound. Tested on a computer with notes sent in by a file, not with a real keyboard.
- **No false MIDI Stop from programs that play by the MPU-401's intelligent mode**, such as Cakewalk 3.0: the mark that ends each track (FCh) went out
  as a MIDI Stop, which could halt a drum machine or sequencer that follows it. The program's own Start and Stop still go out.

## 0.5.0 (2026-12-27, not released)

- **The Mac's direct download has a bundle identifier of its own**, `com.scorelessmusic.mididos.direct`, so that it can stand beside the App Store's app.
  A copy built before this has its settings (speed, MIDI device, chosen folder) under the old one: they are to be set again. The drives stay where they are.
- **The Mac app has two drives of its own**, made at the first start: C: for programs and D: for what is made with them. An archive is unpacked
  into a folder on C:, with a name DOS can type. A folder chosen is still used where it is, as C:, with the same D: beside it. "Show Drives in
  Finder" opens them.
- **The Mac app opens the archives of the DOS days**: ZIP (also shrunk and imploded ones), LZH, ARJ, ARC and ZOO, and programs that unpack
  themselves and are one of these. Every file is checked against its checksum before anything is written.
- **DOSmusic comes with the Mac app** (free of charge, by ANSI Apps), on C: at the first start, so there is something to play at once.
- **A program is told that there is no sound input** (`AH_SOUNDIN=0`), by the Linux host and the Mac app: the core's Sound Blaster gives silence
  to a program that records. Before, nothing was said.
- **No VESA**, a setting of the Mac app: programs get a plain VGA (`machine = vgaonly`) in place of the S3 card, for old games that show a
  black screen with it, such as Get Saddam. With the Linux host the same is `machine = vgaonly` in the `.conf`.

## 0.4.1 (2026-12-26, not released)

- **A big chord keeps its notes** in the built-in synthesizer (Neumetik MIDI synced again): with every voice in use, notes that started at the
  same instant used to take each other's voices. Drums struck twice at once no longer stack up either, so the reference song's peaks are lower,
  and the synthesizer is about 2 dB louder through a sound bank (0.8 dB through its own instruments) for the same 0.98 of full scale. Measured
  on a Mac; not heard, not on a unit.
- **A limiter instead of clipping** when the built-in synthesizer and the program's own sound together pass full scale: the sum is turned down
  smoothly before the loud moment comes. Sound that fits comes out bit for bit as before, 2 ms later. A 100 Hz note at 1.5 times full scale:
  distortion -57 dB, where clipping gave -16. Measured on a Mac and in a container; not heard, and its cost on a unit is not measured.
- `tests/test_synth.sh` now fails when a General MIDI check or one of the synthesizer's own tests does; before, it only said so.
- **Where the source is:** `LICENCES.txt` gives its web address, and the Apple app's Licences screen links to it.
- The source archive marks every file of the core that MIDIDOS changes, found by comparing with the original; `sblaster.cpp` was missed before.

## 0.4.0 (2026-12-17, not released)

- **System Exclusive in through the MPU-401's intelligent mode**: after a program gives command 97h (EXCLUSIVE TO HOST : ON, Roland's MPU-401 Technical Reference Manual) a SysEx message that arrives through MIDI in reaches it as the MPU-401's mark FFh and the message; 96h turns it off. GetIt! can now receive SysEx dumps. Recording (timing bytes) is still not done. Tested with a small DOS program and GetIt!; not on a unit.
- `MIDIDOS_TRACE_MPU=1` says on stderr every command a DOS program gives the MPU-401, and in which mode, for finding what a program needs.
- **The Sound Blaster's MIDI UART mode** (DSP commands 34h to 37h) in the core, both ways: bytes written to the DSP reach MIDI out, and MIDI that arrives is read from it with the Sound Blaster's interrupt. DOS sequencers that use the Sound Blaster's MIDI port this way (QSEQ) played nothing before. Tested in a container with a small DOS program and with QSEQ; not on a unit.
- **A list of DOS programs tried with MIDIDOS** (`docs/COMPATIBILITY.md`, made from `compat/programs.tsv`): each entry says what was tried, on a real R36S or a computer, with which MIDIDOS, and what was not tried. It starts with GSPLAY.
- **The window is not black while a program starts**: from the moment it opens until the program's first picture it shows the name and
  the seconds so far. Tested in a container; not seen on a unit.
- **The system's notices show over the picture** (headphones, USB, the data card, power): one line at the top, read from the file the system
  keeps (`/run/r3i6nos-hotplug/events`, or `MIDIDOS_TOASTS`; lines of `number<TAB>info|error<TAB>text`). What was in it at the start is
  history and is not shown; an info notice lasts 3 s; an error stays until a key or pad button, which is used up. Tested in a container
  (`toast.h` has its own test); not seen on a unit.
- The log has times: `window open`, `core opened`, `program loaded` and `picture WxH at N s` in seconds since start, and each line from the core
  says when. It says where a slow start goes.

## 0.3.0 (2026-12-14, not released)

- **A built-in General MIDI synthesizer** in the Linux host (on the R36S once Pockette builds it so): what a DOS program sends to MIDI plays with nothing plugged in,
  on Neumetik MIDI with the Fluid (R3) GM sound bank, which comes with it and is read while the program starts. A USB MIDI
  device plugged in takes over. `--soundfont FILE|none` chooses another bank or none; `--synth none` leaves the synthesizer out;
  built with `make SYNTH=1`. Its level is as loud as it can be without the reference song `STRIVING.MID` reaching full scale
  (it peaks at 0.98). Tested in a container and on a Mac; not heard on a unit.
- A DOS program is told whether MIDI input is there: `AH_MIDIIN` (`1` when a device that plays was there at the start).
- **L1+R2 sends `]`**, which ansiapps' programs take as "show what the small screen hides".
- The README says how a program ships its own pad keymap (`r3i6nos-pad.txt` in its folder).
- **The Mac app's mouse is direct**: the DOS pointer follows the Mac's over the picture, where the Mac's own pointer is hidden.
- iPad and iPhone: the core is now told to read the mouse as a mouse, so that a drag moves the pointer (its own choice there
  was a touchpad mode that read nothing the app sends). Not run on a device.
- **The cell screen**: a DOS program hands over characters and colours (INT 2Fh, `README.md`) and MIDIDOS draws them with all
  of ANSIapps Mono, 64x24 on an R36S and 80x30 elsewhere; `AH_CELLS` says which. Tested in a container at both sizes, pixel by
  pixel against the font; not run on a unit or in the Apple app.
- A 640x480 picture is shown only at whole multiples of its size on a computer, iPad or iPhone, so lines stay even.
- **Figures for tuning**: `--stats FOLDER` (or `MIDIDOS_STATS_DIR`) writes `run.txt`, `timeline.tsv` and `underruns.tsv`: sound queue
  levels and the gaps between sound batches, frame times (median, 95 %, 99 %), how much the loop was idle, wake-up lateness, each
  thread's CPU and scheduling policy, the CPU clock, memory clock and heat, how many repeated string elements the recompiler
  charged, MIDI bytes, write times and the wait of an incoming byte; then a list of what to try. The report logic is tested
  (`tests/test_perf.sh`); built for Linux and run in a container with `tests/test_linux.sh` (dummy sound, so no real underruns); **not run on a unit**.

- An app for the Mac, iPad and iPhone: open a folder or a zip and choose a program, with sound, keyboard, mouse or touch, and MIDI both
  ways. The Mac app has been run without its window only; the iPad and iPhone app has not been run.
- On a Mac with Apple silicon the recompiler works: it crashed before, and now also runs under Apple's hardened runtime.
- Every build carries a licences file (`LICENCES.txt`), and `scripts/build-source.sh` makes the source archive that goes
  with a release.
- When it ends, MIDIDOS says how often the sound ran out: while starting, with the emulator behind, or with it on time.
  `--sound-queue` and `--sound-buffer` set the sound delay.
- MIDI in: what a USB MIDI keyboard plays reaches the DOS program through its MPU-401 (UART mode).
- A MIDI device may be plugged in or pulled out while a program runs. The MPU-401 is now there even with nothing plugged in; a
  program is told there is MIDI only when a device was there at the start. Tested without a real device.
- An app icon, for the Apple apps to come.
- A USB MIDI device plugged in at start is found and used with nothing to set, and the DOS program is told there is MIDI.
  Tested in a container with a file in place of the device; not run with a real one.
- A program that ends before the first picture is no longer run a second time. Tested in a container; not run on a unit.
- Sending MIDI no longer makes the emulator wait for the device, so a large SysEx dump cannot stall the sound.

## 0.2.1 (2026-12-11, not released)

- Sound no longer breaks up when a DOS program copies a lot of memory: copying now counts against the emulated processor's speed,
  so such a program runs it slower instead. Measured on a Mac; not run on a unit.

## 0.2.0 (2026-12-11, not released)

- `scripts/run-dos.sh` runs any DOS program headless as the R36S's machine, for testing it on a computer.
- A DOS program is told what it runs on: `ANSIHOST` and `AH_*` variables (device, speed, memory, sound cards, input, long file
  names, whether to mix sound in software), also written to `ANSIHOST.TXT` for a person to read. Tested in a container; not run on
  a unit.
- Long file names: DOS programs that use the Windows 95 calls (INT 21h AH=71h) see and make them in mounted folders (not in disk
  images, CDs or zips). Tested in a container; not run on a unit.
- An on-screen keyboard (R3), a menu (L1+R1) and a keymap for each program, so that the R36S's pad alone is enough. A program is
  told apart by the path of its file. Tested in a container with scripted button presses; not run on a unit.
- L1+R1 is the menu now (it sent F10, which the menu can still send), and R3 the keyboard (it was Space).

## 0.1.0 (2026-12-10, not released)

- First version: the Linux host for the R36S around DOSBox Pure 1.0-preview8, the shared machine settings, the start of the
  Apple host. Nothing run on a device.
- DOSBox Pure's automatic gamepad mappings are left out of the build: their data has no licence that passes on (`NOTICE`).
