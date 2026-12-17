# DOS programs tried with mididos

What has been run under mididos, and what happened. **This is not a promise**: each entry says exactly what was tried, on what, and what was not.
A program is listed only after someone ran it. Programs are not provided here; bring your own copy (the SHA-256 is of the archive that was tested).

*Tested on a real R36S* means a handheld running Pockette. *Tested on a computer* means mididos on a computer set up as an R36S (same emulator and
settings, no real sound output, speed or buttons): a good sign, not proof for the handheld.

| Program | Version | Kind | Result | Tested on | Interface |
|---|---|---|---|---|---|
| [GSPLAY](#gsplay) | 1.0 | MIDI file player | Works | a computer | MPU-401 (UART); Sound Blaster MIDI port |
| [BeatMaster](#beatmaster) | 2.1 (shareware, 1998) | MIDI sequencer | Works | a computer | MPU-401 (found by itself; UART, by what worked: MIDI in was delivered, which mididos does in UART mode only) |

<a id="gsplay"></a>
## GSPLAY 1.0

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI file player. **Licence:** freeware (its docs). **Source of the tested copy:** Simtel.Net msdos/music/gsplay1.zip (SHA-256 `17a6f26a7c7cea2ccf23971df70711aa039f8ad80292268812d89e3934f5ae6a`).
- **Interface it used:** MPU-401 (UART); Sound Blaster MIDI port.
- **What was tried:** Played a standard MIDI file to the end with its shipped settings: found the MPU-401, sent a GS reset, program changes, controllers and 1274 notes, every byte reached the built-in synth, no sound underruns, nothing clipped; the Sound Blaster MIDI port output also arrives.
- **Not tried:** hearing it; a real R36S; MIDI in; SysEx files; the other interfaces; a long file.
- **Settings to change:** none: the shipped GSPLAY.CFG (MPU401, port 330, IRQ 2) works as it is.
- **Notes:** MIDI_INTERFACE SB also tried (output only).

<a id="beatmaster"></a>
## BeatMaster 2.1 (shareware, 1998)

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI sequencer. **Licence:** shareware demo (free to copy unmodified; File-Save is the registered version); see its LICENCE.TXT. **Source of the tested copy:** Simtel.Net msdos/music/bmast211.zip (SHA-256 `eb50f6928e3d467771e408617ddc52549ef8bc0f9428a71f8e8c60204c940f75`).
- **Interface it used:** MPU-401 (found by itself; UART, by what worked: MIDI in was delivered, which mididos does in UART mode only).
- **What was tried:** Started, found the MIDI interface and loaded a standard MIDI file (15 tracks) with its own screen drawn right; played it (Space): 504 notes, 20 program changes and 130 controllers on channels 1-4, 10 and 13-16 reached the output, the position and tempo ran, stop silenced it; recorded from MIDI in (Ctrl-Enter on an empty track, Space, two notes sent in through a pipe, Space): the track gained events; 0 sound underruns while playing.
- **Not tried:** hearing it; a real R36S; SysEx; MIDI thru; the Sound Blaster FM synth mode; saving (the demo cannot); the recorded notes checked one by one; MIDI clock and start/stop.
- **Settings to change:** the pad has no Space or Ctrl-Enter by default: ship or use a keymap, for example a = space and x = enter (r3i6nos-pad.txt in its folder) and hold R2 (Ctrl) with X for Ctrl-Enter; a USB keyboard needs nothing.
- **Notes:** one sound underrun in the second, shorter container run (dummy sound output): not repeated; to judge on a unit.
