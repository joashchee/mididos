# DOS programs tried with mididos

What has been run under mididos, and what happened. **This is not a promise**: each entry says exactly what was tried, on what, and what was not.
A program is listed only after someone ran it; those only [started](#survey) are at the end. Programs are not provided here; bring your own copy (the SHA-256 is of the archive that was tested).

*Tested on a real R36S* means a handheld running Pockette. *Tested on a computer* means mididos on a computer set up as an R36S (same emulator and
settings, no real sound output, speed or buttons): a good sign, not proof for the handheld.

| Program | Version | Kind | Result | Tested on | Interface |
|---|---|---|---|---|---|
| [KaraDos](#karados) | 1.7 (shareware, 1996) | karaoke MIDI player with lyrics | Works | a computer | MPU-401 (with `-hd=MPU401`) or the Sound Blaster MIDI port (with `-hd=SB`); both tried |
| [GSPLAY](#gsplay) | 1.0 | MIDI file player | Works | a computer | MPU-401 (UART); Sound Blaster MIDI port |
| [Composer's Work Bench](#cwb) | 1.35 (shareware, 1992) | MIDI notator and sequencer | Works | a computer | MPU-401 (it asks for one; its mode was not determined) |
| [BeatMaster](#beatmaster) | 2.1 (shareware, 1998) | MIDI sequencer | Works | a computer | MPU-401 (found by itself; UART, by what worked: MIDI in was delivered, which mididos does in UART mode only) |
| [Cakewalk (for DOS)](#cakewalk5) | 5.00 (1994) | MIDI sequencer | Works | a computer | MPU-401 in UART mode (it gives FFh then 3Fh), with its shipped MPU401.DRV as MIDIPORT.DRV, port 330h, IRQ 2 |
| [Cakewalk (for DOS)](#cakewalk3) | 3.0 (1989) | MIDI sequencer | Works | a computer | MPU-401 in intelligent mode (it gives FFh and never 3Fh); found by itself at 330h, IRQ 2 |
| [QSEQ](#qseq) | 1.3b (demo, 1997) | MIDI sequencer (Sound Blaster MIDI port) | Works | a computer | Sound Blaster MIDI port in UART mode (DSP 35h), with the BLASTER settings DOSBox sets |
| [MIDI Data Filer (MDF)](#mdf) | 3.1 (shareware, 1993) | SysEx dump sender and receiver | Works | a computer | MPU-401, put into UART mode by the program (commands FFh, 3Fh) |
| [GetIt!](#getit) | 3.0 (shareware, 1988) | SysEx librarian, MIDI monitor and small sequencer | Works | a computer | MPU-401 in intelligent mode (it never switches to UART): commands FFh, then 97h (EXCLUSIVE TO HOST : ON) |

<a id="karados"></a>
## KaraDos 1.7 (shareware, 1996)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.4.0, 2026-12-17.
- **Kind:** karaoke MIDI player with lyrics. **Licence:** shareware; its licence says the package may only be passed on as the original zip. **Source of the tested copy:** Simtel.Net msdos/music/kardp17.zip (SHA-256 `0202ed2c5a556a2a4a7210935dd19ce87a20e9dec7e8351aa563f87db01df21a`).
- **Interface it used:** MPU-401 (with `-hd=MPU401`) or the Sound Blaster MIDI port (with `-hd=SB`); both tried.
- **What was tried:** Played a karaoke MIDI file with its lyrics screen and channel display running: with the MPU-401 about 1440 notes, 13 program changes and the channels of the file reached the output in 45 s; the same with the Sound Blaster MIDI port; it also plays with the MPU-401 forced to UART mode.
- **Not tried:** hearing it; a real R36S; the lyrics keeping time with the notes (the screen was only looked at twice); the front end KDIR; .KAR files; the mouse; GUS and serial output (not emulated).
- **Settings to change:** give it `-po=m` (MIDI port output) and `-hd=MPU401` or `-hd=SB` on the command line (kara song.mid -po=m -hd=MPU401), or put them in its setup; its default is the GUS software synth, which is not there, and it then shows "No synth found" and plays silently; it needs a key (Enter) to start playing.
- **Notes:** the first picture of the lyrics takes the whole screen in graphics; the run held 59 frames a second.

<a id="gsplay"></a>
## GSPLAY 1.0

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI file player. **Licence:** freeware (its docs). **Source of the tested copy:** Simtel.Net msdos/music/gsplay1.zip (SHA-256 `17a6f26a7c7cea2ccf23971df70711aa039f8ad80292268812d89e3934f5ae6a`).
- **Interface it used:** MPU-401 (UART); Sound Blaster MIDI port.
- **What was tried:** Played a standard MIDI file to the end with its shipped settings: found the MPU-401, sent a GS reset, program changes, controllers and 1274 notes, every byte reached the built-in synth, no sound underruns, nothing clipped; the Sound Blaster MIDI port output also arrives.
- **Not tried:** hearing it; a real R36S; MIDI in; SysEx files; the other interfaces; a long file.
- **Settings to change:** none: the shipped GSPLAY.CFG (MPU401, port 330, IRQ 2) works as it is.
- **Notes:** MIDI_INTERFACE SB also tried (output only).

<a id="cwb"></a>
## Composer's Work Bench 1.35 (shareware, 1992)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI notator and sequencer. **Licence:** shareware (the unregistered copy plays existing files; creating and saving is the licensed version, per its manual). **Source of the tested copy:** Simtel.Net msdos/music/cwb135.zip (SHA-256 `7dfb28d7879eca69940e4165eba6b9df8f00521318b6f07e5c9ebcef34ef050a`).
- **Interface it used:** MPU-401 (it asks for one; its mode was not determined).
- **What was tried:** Started with a MIDI file on the command line (`cwb portnua2`), read it, took the answers to its questions (metronome, instruments) and played it: it sent program changes, MIDI Start (FAh), 1080 notes on channels 1-3 and 16 and controllers to the output over 84 s until the test stopped it; no sound underruns.
- **Not tried:** hearing it; a real R36S; reaching the end of the song (the test stopped at 100 s); creating, modifying or recording music (the screens that need a MIDI keyboard); saving; the bagpipe drones; MIDI in.
- **Settings to change:** it asks y/n questions and a file name at prompts, so it needs a keyboard (a USB one, or the on-screen keyboard); with the pad, map buttons to the keys it needs (for example a = enter, x = n) and give the file on the command line.
- **Notes:** the run played 1080 notes in 84 s; GSPLAY played 1274 for the same file in 102 s, so the two agree to the stop.

<a id="beatmaster"></a>
## BeatMaster 2.1 (shareware, 1998)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI sequencer. **Licence:** shareware demo (free to copy unmodified; File-Save is the registered version); see its LICENCE.TXT. **Source of the tested copy:** Simtel.Net msdos/music/bmast211.zip (SHA-256 `eb50f6928e3d467771e408617ddc52549ef8bc0f9428a71f8e8c60204c940f75`).
- **Interface it used:** MPU-401 (found by itself; UART, by what worked: MIDI in was delivered, which mididos does in UART mode only).
- **What was tried:** Started, found the MIDI interface and loaded a standard MIDI file (15 tracks) with its own screen drawn right; played it (Space): 504 notes, 20 program changes and 130 controllers on channels 1-4, 10 and 13-16 reached the output, the position and tempo ran, stop silenced it; recorded from MIDI in (Ctrl-Enter on an empty track, Space, two notes sent in through a pipe, Space): the track gained events; 0 sound underruns while playing.
- **Not tried:** hearing it; a real R36S; SysEx; MIDI thru; the Sound Blaster FM synth mode; saving (the demo cannot); the recorded notes checked one by one; MIDI clock and start/stop.
- **Settings to change:** the pad has no Space or Ctrl-Enter by default: ship or use a keymap, for example a = space and x = enter (r3i6nos-pad.txt in its folder) and hold R2 (Ctrl) with X for Ctrl-Enter; a USB keyboard needs nothing.
- **Notes:** one sound underrun in the second, shorter container run (dummy sound output): not repeated; to judge on a unit.

<a id="cakewalk5"></a>
## Cakewalk (for DOS) 5.00 (1994)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.4.0, 2026-12-17.
- **Kind:** MIDI sequencer. **Licence:** commercial (an old copy from an abandonware archive); not provided here. **Source of the tested copy:** winworldpc.com, 'Cakewalk 5.00 for DOS (1994) (5.25-360k)', two floppy images (SHA-256 `faae1939b0638227db30c6d7e2db1379ddf8f2b3c6a53f26fbe69b8d89d0353c`).
- **Interface it used:** MPU-401 in UART mode (it gives FFh then 3Fh), with its shipped MPU401.DRV as MIDIPORT.DRV, port 330h, IRQ 2.
- **What was tried:** Started from the demo song (`cakewalk demo.wrk`) with the shipped settings and drew its screen; played it with Space (290 notes, MIDI Start, and MIDI clock throughout reached the output; the position and clock ran); recorded from MIDI in (select an empty track, R, three notes sent in, Space, answer the Keep take? question with Y): the track gained the three events; stop sent MIDI Stop and all-notes-off.
- **Not tried:** hearing it; a real R36S; the installer SETUP.COM (the files were unpacked with Microsoft's EXPAND from the floppies instead); editing, sync, loops, saving; the other drivers; longer sessions.
- **Settings to change:** none: the shipped MPU-401 settings work; the pad needs Space (play), R (record) and Y/N: a USB keyboard, or buttons mapped to those keys.
- **Notes:** the disk images were unpacked on a computer with 7-Zip and then `expand -r *.*_ dir` inside mididos; files take the names the installer gives them (.EX_ to .EXE, .DR_ to .DRV and so on).

<a id="cakewalk3"></a>
## Cakewalk (for DOS) 3.0 (1989)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos after 0.5.0 (core/mpu-record.patch and core/mpu-end-mark.patch are needed), 2026-12-27.
- **Kind:** MIDI sequencer. **Licence:** commercial (an old copy from an abandonware archive); not provided here. **Source of the tested copy:** 'Cakewalk.ver.3.0.English.7z', a tester's own copy (the program, its help and CAKEWALK.SXT; no songs) (SHA-256 `e435f134c011bf3162717ad4125112dabaf728e696f8881df33c0cab2027559e`).
- **Interface it used:** MPU-401 in intelligent mode (it gives FFh and never 3Fh); found by itself at 330h, IRQ 2.
- **What was tried:** Started and drew its screen; loaded a standard MIDI file named on the command line (`cakewalk test.mid`) and played it with Space: all 32 notes of its two tracks and both program changes reached the output in the right order, with one MIDI Start and one Stop; recorded from MIDI in (R, notes sent in, Space, Y to Keep take?) on an empty track and played that back; recorded on a third track while the other two played, also with 400 notes in five seconds: none lost, and the tracks kept their tempo; what is played in is heard (MIDI THRU).
- **Not tried:** hearing it; a real R36S; a real MIDI keyboard; editing, saving, .WRK files, step recording, punch-in, loops, sync, SysEx; its settings screen.
- **Settings to change:** none; the pad needs Space (play, stop), R (record) and Y/N: a USB keyboard, or buttons mapped to those keys.
- **Notes:** before the patches (0.5.0) it played, with extra MIDI Stops, and recorded nothing. It counts in a measure before it records.

<a id="qseq"></a>
## QSEQ 1.3b (demo, 1997)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.4.0 (the Sound Blaster MIDI UART patch, in 0.4.0, was needed), 2026-12-17.
- **Kind:** MIDI sequencer (Sound Blaster MIDI port). **Licence:** demo version of a licensed program (its text: usable as a MIDI file player and SysEx tool; the full version needs a licence). **Source of the tested copy:** Simtel.Net msdos/sound/qseq-13b.zip (SHA-256 `39df3b1493083d8299f7dbd1a3922cc3d125e98f70b70fa1f5cf0e2c2a7002d3`).
- **Interface it used:** Sound Blaster MIDI port in UART mode (DSP 35h), with the BLASTER settings DOSBox sets.
- **What was tried:** Started, loaded its demo song (3 tracks) and played it with Space: 511 notes, program changes and controllers reached the output; recorded from MIDI in (Ctrl-R on an empty track, Space, notes sent in): it asked "Keep recorded track?" with the new track marked; MIDI thru (its default) echoed the notes sent in; a small test program checks the UART mode both ways (bytes out, bytes in with the interrupt).
- **Not tried:** hearing it; a real R36S; loading a standard MIDI file; saving; SysEx; synchronisation; the FM synth mode; the recorded notes checked one by one; MIDI in on a real device.
- **Settings to change:** none for the sound; the pad needs Space and Ctrl-R (a keymap such as a = space, x = r, and R2 for Ctrl) or a USB keyboard.
- **Notes:** before the patch QSEQ started and showed its screen but sent no notes, because the core had no Sound Blaster MIDI UART mode (DSP commands 34h to 37h); the patch is in core/sb-midi-uart.patch.

<a id="mdf"></a>
## MIDI Data Filer (MDF) 3.1 (shareware, 1993)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.4.0, 2026-12-17.
- **Kind:** SysEx dump sender and receiver. **Licence:** shareware (see its docs). **Source of the tested copy:** Simtel.Net msdos/music/mdf31.zip (SHA-256 `4589a8cfcd70e5f8e2f1357e4a3b74843965bea848dd28151ea5d4e2f4e341ad`).
- **Interface it used:** MPU-401, put into UART mode by the program (commands FFh, 3Fh).
- **What was tried:** Sent a 468-byte file of three SysEx blocks (`mdf test.syx`): all 468 bytes reached the output exactly; received the same 468 bytes through MIDI in (`mdf name`, with the dump sent to it a few seconds after it started): the saved file was identical to the original.
- **Not tried:** hearing it; a real R36S; a real synthesizer's dump; very large dumps; its delay settings.
- **Settings to change:** none: Port=330 in its MDF.INI is what mididos has.

<a id="getit"></a>
## GetIt! 3.0 (shareware, 1988)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.4.0 (the SysEx input patch, in 0.4.0, was needed for receiving), 2026-12-17.
- **Kind:** SysEx librarian, MIDI monitor and small sequencer. **Licence:** shareware (see its docs). **Source of the tested copy:** Simtel.Net msdos/music/getit30.zip (SHA-256 `e67aa7f3684e5a6a05efdfa9918ca1147f23d52b2e5925ca6aba1c9b739fe95b`).
- **Interface it used:** MPU-401 in intelligent mode (it never switches to UART): commands FFh, then 97h (EXCLUSIVE TO HOST : ON).
- **What was tried:** Transmit mode (`getit30 t file`): sent a 468-byte SysEx file, every byte identical at the output; Receive mode (`getit30 r`): a 468-byte dump (three SysEx blocks) sent in through MIDI in showed as 468 bytes received, and after answering its questions (Y, then a file name) the saved file was identical to the original.
- **Not tried:** hearing it; a real R36S; the peek, script and sequencer modes (the sequencer records, in intelligent mode); larger dumps.
- **Settings to change:** none for the sound; it asks questions at the keyboard (Enter to end the transfer, Y, a file name): a USB keyboard, or pad buttons mapped to those keys.
- **Notes:** before the patch the core ignored command 97h and MIDI in reached a program only in UART mode, so nothing arrived; now the core hands System Exclusive from MIDI in to a program in intelligent mode after 97h (core/mpu-sysex-in.patch). Its recording and peek modes need more of the MPU-401, which mididos has since 2026-12-27; they have not been tried with it.

<a id="survey"></a>
## Started only

89 freely offered programs, mostly games, from the [test list of the DOSBox-X project](https://github.com/joncampbell123/msdostest) (MIT), each started for about
22 seconds on 2026-12-26 in mididos 0.4.1 on a computer set up as an R36S, with Enter pressed three times, and judged by its pictures. **Nobody played them or listened to them**, and none
of it is about speed on a handheld. The two columns on the right are that project's own ratings of DOSBox-X and of DOSBox SVN (2018 to 2022), which were given by playing.
The speed is the one that project used, in cycles (20000 where it used the highest); mididos itself sets 8000.

| Program | mididos | What was seen | Cycles | DOSBox-X | DOSBox SVN |
|---|---|---|---|---|---|
| 3D Benchmark (Superscape) | Starts |  | 20000 | Pass | Pass |
| 3D Cube | Starts |  | 45000 | Pass | Pass |
| 3D Maze | Starts |  | 10000 | Pass | Pass |
| Action Supercross | Starts |  | 45000 | Pass | Pass |
| Alien Rampage | Starts |  | 45000 | Pass | Pass |
| Apples And Oranges | Starts |  | 45000 | Pass | Pass |
| Big Math Attack | Starts |  | 10000 | Pass | Pass |
| Bip Bop II | Starts |  | 8000 | Pass | Pass |
| Blake Stone: Aliens of Gold | Starts |  | 45000 | Pass | Pass |
| CD-Man | Starts |  | 5000 | Pass | Pass |
| Checkers (ImageSoft) | Starts |  | 45000 | Pass | Pass |
| Chinese Checkers (ImageSoft) | Starts |  | 45000 | Pass | Pass |
| Chinese Chess 1.01 | Starts |  | 500 | Pass | Pass |
| Comfy | Starts |  | 10000 | Pass | Pass |
| Commander Keen 1: Marooned on Mars | Starts |  | 8000 | Pass | Pass |
| Commander Keen: Xmas 2010 | Starts |  | 45000 | Pass | Pass |
| Cosmo's Cosmic Adventure | Its installer runs | its installer; the game itself was not installed | 45000 | Pass | Pass |
| Crazy Drake 1.0 | Starts |  | 45000 | Pass | Pass |
| Crystal Pixels | Starts |  | 45000 | Pass | Pass |
| Cyril Cyberpunk | Starts |  | 45000 | Pass | Pass |
| Daggerfall demo | Starts |  | 45000 | Pass | Pass |
| Dangerous Dave (VGA) | Starts |  | 8000 | Pass | Pass |
| Dark Ages | Starts |  | 5000 | Pass | Pass |
| Dope Wars | Starts |  | 5000 | Pass | Pass |
| Double Link | Starts |  | 45000 | Pass | Pass |
| Down by the Laituri | Starts |  | 45000 | Pass | Pass |
| Duke Nukem II | Starts |  | 45000 | Pass | Pass |
| Electro Man | Starts |  | 45000 | Pass | Pass |
| Ephesians 6:12 | Starts |  | 15000 | Pass | Pass |
| FBI (Frugal Bounty Hunters) | Starts |  | 45000 | Pass | Pass |
| FBI Fred | Starts | its first question | 4000 | Pass | Pass |
| Galactic Battle | Starts |  | 45000 | Pass | Fail |
| GateWorld | Starts |  | 45000 | Pass | Pass |
| Get Saddam | Starts with a setting | a black screen, but with machine = vgaonly it starts | 8000 | Pass | Pass |
| Golden Flute IV | Starts | its sound driver installed itself and it was measuring the speed; the game not seen | 10000 | Pass | Pass |
| Graphic Workshop 6.1 | Starts |  | 15000 | Pass | Pass |
| Guimo | Starts |  | 40000 | Pass | Pass |
| Hardware Is? | Starts |  | 45000 | Pass | Pass |
| Heretic: Shadow of the Serpent Riders | Starts |  | 45000 | Pass | Pass |
| Hexxagon | Starts |  | 12000 | Pass | Pass |
| Igor: Objective Uikokahonia | Starts |  | 45000 | Pass | Pass |
| Image-3D 1.8 | Starts |  | 45000 | Pass | Pass |
| Jazz Jackrabbit | Starts |  | 45000 | Pass | Fail |
| Jetpack 1.4 | Starts |  | 45000 | Pass | Pass |
| La Cosa Nostra | Starts |  | 45000 | Pass | Pass |
| LineWars II 1.05 | Starts |  | 45000 | Pass | Pass |
| Llamatron 2112 | Starts |  | 10000 | Pass | Pass |
| Lunar Lander (Dekker) | Starts |  | 45000 | Pass | Pass |
| Master of Orion demo | Starts |  | 45000 | Pass | Pass |
| Mazeball | Starts |  | 45000 | Pass | Pass |
| Might and Magic III demo | Starts | the opening of its demo | 12000 | Pass | Pass |
| Moraff's Entrap | Starts |  | 45000 | Pass | Pass |
| Mugshot | Starts |  | 8000 | Pass | Pass |
| Noctis I | Starts |  | 45000 | Pass | Pass |
| Overkill | Starts |  | 8000 | Pass | Pass |
| Painter's Apprentice | Starts |  | 45000 | Pass | Pass |
| Paranoid | Starts |  | 45000 | Pass | Pass |
| Pipe demo | Starts | an empty frame with "Press any key"; the chart calls that a fault too | 45000 | Fail | Fail |
| Popcorn (Lacral, 1988) | Starts | its title, slowly being drawn at the 300 cycles the chart uses | 300 | Pass | Pass |
| Pyro II 2.2 | Starts |  | 12000 | Pass | Pass |
| Revenge of Frogger | Starts |  | 10000 | Pass | Pass |
| Rings of the Magi | Starts |  | 45000 | Pass | Pass |
| Scorched Earth 1.5 | Starts |  | 45000 | Pass | Pass |
| Scream Tracker 3.21 | Starts |  | 45000 | Pass | Pass |
| Screen Font Editor | Starts |  | 15000 | Pass | Pass |
| Scubaman's Quest 1.0 | Starts |  | 10000 | Pass | Pass |
| Secret Agent | Starts |  | 5000 | Pass | Pass |
| Skunny: Lost in Space | Starts |  | 45000 | Pass | Fail |
| Skunny: Save Our Pizzas | Starts |  | 45000 | Pass | Pass |
| Slicks 'n' Slide | Starts |  | 45000 | Pass | Pass |
| Snackman | Starts |  | 45000 | Pass | Pass |
| Stargunner | Starts |  | 45000 | Pass | Pass |
| Superscape Virtual Realities | Starts |  | 10000 | Pass | Pass |
| Text Mode MegaRace | Starts |  | 8000 | Pass | Pass |
| The Adventures of Captain Comic | Starts |  | 10000 | Pass | Pass |
| The Catacomb Abyss 3-D | Starts |  | 10000 | Pass | Pass |
| The Hidden Below demo | Its installer runs | its installer, unpacking; the game itself not started | 45000 | Pass | Pass |
| The Noid | Starts |  | 10000 | Pass | Pass |
| The Universe | Starts |  | 8000 | Pass | Pass |
| Ungaria | Starts |  | 45000 | Pass | Fail |
| Vampyr | Starts |  | 5000 | Pass | Pass |
| VGA Magic | Starts |  | 5000 | Pass | Pass |
| Wari | Starts |  | 45000 | Pass | Pass |
| Whacker Tracker 1.0 | Starts |  | 10000 | Pass | Fail |
| Wolfenstein 3-D 1.4 | Starts |  | 45000 | Pass | Pass |
| Xargon | Starts |  | 45000 | Pass | Pass |
| Xmas 2017 (Foone Turing) | Starts |  | 300 | Pass | Pass |
| Xox | Starts |  | 45000 | Pass | Pass |
| Yiff! | Starts |  | 45000 | Pass | Pass |
