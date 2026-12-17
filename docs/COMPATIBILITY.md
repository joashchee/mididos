# DOS programs tried with mididos

What has been run under mididos, and what happened. **This is not a promise**: each entry says exactly what was tried, on what, and what was not.
A program is listed only after someone ran it. Programs are not provided here; bring your own copy (the SHA-256 is of the archive that was tested).

*Tested on a real R36S* means a handheld running Pockette. *Tested on a computer* means mididos on a computer set up as an R36S (same emulator and
settings, no real sound output, speed or buttons): a good sign, not proof for the handheld.

| Program | Version | Kind | Result | Tested on | Interface |
|---|---|---|---|---|---|
| [GSPLAY](#gsplay) | 1.0 | MIDI file player | Works | a computer | MPU-401 (UART); Sound Blaster MIDI port |

<a id="gsplay"></a>
## GSPLAY 1.0

- **Result:** Works, tested on a computer set up as an R36S (not a real unit), mididos 0.3.0, 2026-12-17.
- **Kind:** MIDI file player. **Licence:** freeware (its docs). **Source of the tested copy:** Simtel.Net msdos/music/gsplay1.zip (SHA-256 `17a6f26a7c7cea2ccf23971df70711aa039f8ad80292268812d89e3934f5ae6a`).
- **Interface it used:** MPU-401 (UART); Sound Blaster MIDI port.
- **What was tried:** Played a standard MIDI file to the end with its shipped settings: found the MPU-401, sent a GS reset, program changes, controllers and 1274 notes, every byte reached the built-in synth, no sound underruns, nothing clipped; the Sound Blaster MIDI port output also arrives.
- **Not tried:** hearing it; a real R36S; MIDI in; SysEx files; the other interfaces; a long file.
- **Settings to change:** none: the shipped GSPLAY.CFG (MPU401, port 330, IRQ 2) works as it is.
- **Notes:** MIDI_INTERFACE SB also tried (output only).
