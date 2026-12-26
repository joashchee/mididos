# DOS programs tried with MIDIDOS for iPhone and iPad

**This is not a promise:** it says what was tried, where, and what was not. "Mac" means the same engine in a test runner on a computer, where nobody listened.
Programs are not provided; bring your own copy. This list is for the iPhone and iPad edition only: the other editions have another engine and a list of their own.

*Works*: everything that was tried did. *Opens*: its screen came up and no more was tried.

## MIDI and sequencers

| Program | Result | Where | What was tried | Not tried | Settings and notes |
|---|---|---|---|---|---|
| **GSPLAY** 1.0 | Works | iPhone 15 | Played a whole song of 4 minutes through the built-in synthesizer: no sound lost, and it sounded right to the person listening | other interfaces than the MPU-401; MIDI in | speed: 386, as it never rests; the song's name as an option |
| **BeatMaster** 2.1 | Works | Mac | Loaded a song of 15 tracks and played it (562 notes in 24 s); recorded from MIDI in on an empty track; its 50-line screen is right | hearing it; an iPhone or iPad; saving | none needed |
| **Composer's Work Bench** 1.35 | Works | Mac | Read its sample, took the answers to its questions and played it: MIDI start and 355 notes in about 30 s | hearing it; an iPhone or iPad; writing and recording music | the song's name as an option; it uses COMMAND.COM to clear the screen |
| **QSEQ** 1.3b | Works | Mac | Played its demo song (427 notes in 25 s) by the Sound Blaster's MIDI port; recorded from MIDI in and asked whether to keep the track | hearing it; an iPhone or iPad; SysEx | none needed |
| **KaraDos** 1.7 | Works | Mac | Played a song with its words on the screen, by the MPU-401 and by the Sound Blaster's MIDI port | hearing it; an iPhone or iPad; words and music keeping together | options: SONG.MID -po=m -hd=MPU401 (or -hd=SB) |
| **MIDI Data Filer (MDF)** 3.1 | Works | Mac | Sent and received a dump of 468 bytes, the same byte for byte | a real synthesizer; long dumps | none needed |
| **GetIt!** 3.0 | Works | Mac | Sent and received a dump of 468 bytes, the same byte for byte, by the MPU-401's intelligent mode | a real synthesizer; its recorder | options: r to receive, t FILE to send |
| **Cakewalk for DOS** 5.00 | Works | Mac | Played its demo (MIDI start, clock and 189 notes in 24 s); recorded three notes from MIDI in as a new track | hearing it; an iPhone or iPad; its installer; saving | none: its MPU-401 driver as shipped; commercial: bring your own |
| **Midget II** 2.03 | Works | Mac | Installed itself; its first screen played music by the MPU-401; its main screen | hearing it; an iPhone or iPad; opening, writing and saving a song | choose GM and port 330 in its settings; it never rests |
| **LMUSe** 0.7b | Opens | Mac | Its first window, at 640x480, with the mouse pointer | hearing it; an iPhone or iPad; making and playing music | none needed |
| **BASS** 2.5 | Works | Mac | Played St. Louis Blues by the MPU-401: bass, piano and drums (426 messages in 10 s) | hearing it; an iPhone or iPad; writing a MIDI file | the song as an option; for General MIDI, the drums on channel 10 and programs 33 and 4 in BASS.RC; keeps the processor full |
| **MIDI BigBand** 1.0 demo | Opens | Mac | Its setup found the MPU-401 and set the instruments; its main screen | hearing it; an iPhone or iPad; a MIDI keyboard; playing a rhythm | run SETUP.EXE first: colour, MPU-401, 330h; speed: a limit, as it never rests |
| **Karaoke** 2.50 | Opens | Mac | Its main menu | hearing it; an iPhone or iPad; its mouse; playing | none needed |
| **Sequencer Plus Gold** 4.11 | Works | Mac | Installed itself with the MPU-401 driver; loaded MAPLERAG and played it through the built-in synthesizer (204 notes in 10 s); recorded from MIDI in as a new track, with MIDI start and stop | hearing it; an iPhone or iPad; editing, saving; the Sound Blaster driver; recording with the mouse on | speed: 486 (at full speed it stops while loading: it times a loop); install: Voyetra V-400x series (MPU compatible), port 330; needs the engine of 2026-12-26 or later: INT 25h in its installer and the mouse; wait some 15 s for its screen before a key |
| **MegaMID** 1.66 | Works | Mac | Played two of its songs by the MPU-401 (351 notes in 20 s), with its 640x480 screen moving | hearing it; an iPhone or iPad; karaoke files; its Sound Blaster port | none; the song as an option; never rests |

## Trackers and other music programs

| Program | Result | Where | What was tried | Not tried | Settings and notes |
|---|---|---|---|---|---|
| **Impulse Tracker** 2.14 patch 3 | Works | Mac | Loaded and played its demo song by the Sound Blaster 16 (9 channels sounding), with its meters and pattern moving | hearing it; an iPhone or iPad; editing; other sound cards | uses expanded memory |
| **FastTracker 2** 2.09 | Works | Mac | Loaded an S3M named as an option and played it; pattern, scopes and mouse pointer right | hearing it; an iPhone or iPad; editing; recording | none needed |
| **Scream Tracker 3** 3.21 | Works | Mac | Loaded and played an S3M on the UltraSound | hearing it; an iPhone or iPad; editing; the Sound Blaster | decodes itself by single steps when it starts |
| **Real Tracker 2** 2.01 demo | Opens | iPhone 15 | Its windows and mouse, with the app's Touch Pad | playing and editing | keep DOS4GW.EXE beside it |
| **Dual Module Player/32** 2.89 | Works | Mac | Played an S3M named as an option, with its meters moving | hearing it; an iPhone or iPad | the song as an option |
| **Reality Adlib Tracker** 2.0a | Opens | Mac | Its screens | playing | none needed |
| **EdLib** 1.05a | Opens | Mac | Its tracker screen | playing | none needed |
| **HSC-Tracker** 1.5 | Opens | Mac | Its 50-line screen | playing | none needed |
| **Velvet Studio** 1.1 | Opens | Mac | Its installer, with pictures and music | installing; the tracker | none needed |
| **Player Piano II** public domain, 1986 | Works | Mac | Notes played on the keyboard are heard and written on its roll | hearing it; an iPhone or iPad; its songs | none needed |
| **Nut Chords** 1.3 | Works | Mac | Its screen; moving the bass changed the chord shown | the mouse | none needed |
| **PLAYMUS** 1.0 | Works | Mac | Played the song it holds by the FM chip | hearing it; an iPhone or iPad | none needed |
| **Analogic** 1.1 | Works | Mac | By the UltraSound: its panel, and notes played on the keyboard | an iPhone or iPad; hearing it | start it with /W2, the UltraSound; with /W1, the Sound Blaster, it stops with ERROR, and hangs in DOSBox Pure too |
| **ProMod** 1.1 | Works | Mac | Played a small MOD made for the test, in stereo, with its screen: title, instruments, tracks and volumes | hearing it; an iPhone or iPad; albums; its volume keys | the song's name as an option; /E for English; without a song it only says that it cannot read the file; it never rests, so a slower speed saves battery |
| **GMOD** 1.3 | Works | Mac | Played its song by the Sound Blaster 16, with its screen moving | hearing it; an iPhone or iPad; its converter; the UltraSound | run CONFIG.EXE first: Sound Blaster 16, and save; its sound touches full scale now and then |
| **X-Tracker** demo, 1994 | Works | Mac | Loaded its song and played it, with the pattern moving | hearing it; an iPhone or iPad; editing; other sound cards | the song as an option; keeps the processor full |
| **MP3 JukeBox** beta, 22 July 2000 | Works | Mac | Played an MP3 of 128 kbit/s in stereo by the Sound Blaster 16, in time | hearing it; an iPhone or iPad; modules; its samples; its turntable keys | keeps the processor full while it plays |
| **Orgue** 1.1 | Works | Mac | Notes played on the keyboard sounded | hearing it; an iPhone or iPad; sustain | none needed |
| **Silicium** 3.57 | Opens | Mac | Its list of files | hearing it; an iPhone or iPad; playing | needs VESA 800x600 to start |
| **X-MOD** 3.1 | Works | Mac | X-MOD and X-MODPRO played their song, with a fractal, a picture and the instruments | hearing it; an iPhone or iPad | options: SONG.MOD 22000 3 /10I7MS100E PICTURE; X-MODPRO shows its picture only when started from its own menu |
| **GMS** 1.1 | Opens | Mac | Its tracker screen, behind a reminder to register | hearing it; an iPhone or iPad; playing | needs CWSDPMI.EXE beside it |
| **Cubic Player** 2.0a | Works | Mac | Played MOD, S3M, XM, IT, MTM, 669, ULT, PTM, OKT, DMF and WAV by the UltraSound and an S3M by the Sound Blaster; its file selector, spectrum, scopes and pattern | hearing it; an iPhone or iPad; MIDI files, which need the UltraSound's patch files | the song as an option, or choose it in its list; never rests; an engine before 2026-12-26 played it 1 to 3 % too slowly at a capped speed |
| **Cubic Player** 1.7 | Works | Mac | Played a MOD, an S3M and an XM; its file selector | hearing it; an iPhone or iPad | put DOS4GW.EXE beside it, which is not in its package; 2.0a does not need it |
| **Digitrakker** 3.1 | Works | Mac | Its music disk THEBEST played; the tracker showed its main screen at 640x480 with the mouse pointer | hearing it; an iPhone or iPad; loading and playing in the tracker itself | the disk is at full scale now and then |
| **Extreme's Tracker** 0.7 beta | Opens | Mac | Its main screen at 640x480, after a notice | hearing it; an iPhone or iPad; loading and playing | keeps the processor full |
| **Protracker for GUS** 0.4 | Opens | Mac | Its main screen | hearing it; an iPhone or iPad; loading and playing | keeps the processor full |
| **Composer 667** by Tran | Opens | Mac | Its main screen, with a new song | hearing it; an iPhone or iPad; playing | a file name as an option, or it only says how it is used; its screen says Soundcard: None |
| **Composer 669** 1.3 | Works | Mac | Loaded its song and played it by the Sound Blaster | an iPhone or iPad; hearing it; editing | press a key at its first message; /fHARDWIRE /p plays the song |
| **Inertia Player** 1.21 | Works | Mac | Its setup; played a MOD and an S3M by the UltraSound, with its scopes and spectrum, and an S3M by the Sound Blaster 16 | an iPhone or iPad; hearing it | needs the engine of 2026-12-26 or later: its scopes are read back from the UltraSound. Run ISETUP first |
| **Scream Tracker 2** 2.3 | Works | Mac | Loaded a song and played it, with its meters moving | an iPhone or iPad; hearing it; editing | needs the engine of 2026-12-26 or later: its protection has its data past what its header counts |
| **Adlib Tracker II** G3 2.3.58 | Works | Mac | Its player played HSC and RAD songs; the tracker loaded an HSC song and played it, on its screen of 90 columns and 40 rows | an iPhone or iPad; hearing it; editing; its SVGA screens | needs the engine of 2026-12-26 or later: it wants more than 16 MB |

## Games

| Program | Result | Where | What was tried | Not tried | Settings and notes |
|---|---|---|---|---|---|
| **Doom** 1.9 shareware | Works | Mac | Its demos ran with pictures, effects and music, by the Sound Blaster and by General MIDI | hearing it; an iPhone or iPad; being played by a person | run SETUP.EXE first: Sound Blaster at 220, IRQ 7, DMA 1; General MIDI at 330; takes most of a fast processor |
| **Heretic** 1.2 shareware | Works | Mac | Its demos ran with pictures and effects | hearing it; an iPhone or iPad; being played by a person | as Doom |
| **Hexen** demo | Works | Mac | Its demos ran | hearing it; an iPhone or iPad; sound; being played by a person | as Doom |
| **Wolfenstein 3-D** 1.4 shareware | Works | Mac | Installed itself; its pictures, music and effects | hearing it; an iPhone or iPad; being played by a person | none needed |
| **Commander Keen 4** 1.4 shareware | Works | Mac | Installed itself; went from its title to the map, with music | hearing it; an iPhone or iPad; being played by a person | none needed |
| **Duke Nukem 3D** 1.3D shareware | Works | Mac | Its demo ran with pictures, 16-bit effects and General MIDI music | hearing it; an iPhone or iPad; being played by a person | run SETUP.EXE first: Sound Blaster at 220, IRQ 7, DMA 1 and 5; General MIDI at 330; takes most of a fast processor |
| **Quake** 1.06 shareware | Works | Mac | Its speed test at 320x200: 53 pictures a second on a Mac, with effects | hearing it; an iPhone or iPad; being played by a person | option: -nocdaudio; its sound often reaches full scale; music is on a CD, which is not there; needs a very fast processor |
| **CD-Man** 1989 | Opens | Mac | Its title and moving figures | hearing it; an iPhone or iPad; playing | needs the engine of 2026-12-26 or later: its file names are padded with spaces |
| **Down by the Laituri** 1997 | Opens | Mac | Its title, at 640x480 | hearing it; an iPhone or iPad; playing | keep RTM.EXE and DPMI16BI.OVL beside it; needs the engine of 2026-12-26 or later: it reads the VESA modes from a list outside of its own memory |
| **Chinese Chess** 1.01 | Opens | Mac | Its board, with the pieces in its own letters | hearing it; an iPhone or iPad; playing | start AUTOEXEC.BAT, not CCH.EXE: it loads the pieces first; needs the engine of 2026-12-26 or later: letters from INT 1Fh |
| **Ephesians 6:12** 1993 | Opens | Mac | Its title, in the colours it asks for | hearing it; an iPhone or iPad; playing | needs the engine of 2026-12-26 or later: the CGA's palettes |
| **La Cosa Nostra** demo | Opens | Mac | Its main menu | hearing it; an iPhone or iPad; playing | needs the engine of 2026-12-26 or later: it waits for the time with interrupts off |
| **Scubaman's Quest** 1.0 | Partly | Mac | The first episode began, at 25 and at 8 MIPS | hearing it; an iPhone or iPad; playing it on | a speed limit: 25 MIPS; needs the engine of 2026-12-26 or later: it waits for the time with interrupts off; at full speed it stops while it measures the processor |
| **Paranoid** 1.8 | Works | Mac | Its title, its demo, and a game begun: ball, bricks and score | hearing it; an iPhone or iPad; playing it on | needs the engine of 2026-12-26 or later: it copies pages by the VGA's latches |
| **The Hidden Below** 0.92 demo | Opens | Mac | Installed itself; the game loaded and showed its first picture | hearing it; an iPhone or iPad; playing | run INSTALL.EXE first; it asks T, J or G: T is the keyboard; needs the engine of 2026-12-26 or later: its installer asks for the disk's parameters |

## Tools

| Program | Result | Where | What was tried | Not tried | Settings and notes |
|---|---|---|---|---|---|
| **DEBUG** MS-DOS 2.0 | Works | Mac | Showed memory and registers | assembling; stepping through a program | none needed |
| **Info-ZIP UnZip** 5.40 | Works | Mac | The self-extracting package unpacked itself | unpacking other files | none needed |
| **JINGLE** 1986 | Partly | Mac | At a limited speed it showed its first scenes in 12 s, with music from the speaker | hearing it; an iPhone or iPad; to its end | speed: a limit of 12 or 1 million instructions a second; it measures the computer: at full speed it ends with "Division by zero", and at 4 million with "Overflow" |
| **FreeCOM** 0.86 | Works | Mac | Ran a batch file: DIR, SET, FOR, COPY of two files into one, REN, IF EXIST | working in it by hand | none needed |
| **DEBUG and DEBUGX** FreeDOS | Works | Mac | Assembled a program, stepped through it, ran it to an address, filled and showed memory | loading and writing files; programs with 32 bits | none needed |
| **SORT, FIND, FC, MORE, CHOICE, MEM, EDLIN** FreeDOS | Works | Mac | Each did its work on small files; MEM shows the memory as it is | EDLIN by hand; FIND in many files | none needed |
| **XCOPY, MOVE, DELTREE** FreeDOS | Works | Mac | Copied folders in folders, moved a file and a folder, deleted a folder | many options | DELTREE asks again for what is in the root of a drive, also with /Y: it is made so |
| **ATTRIB** FreeDOS | Partly | Mac | Listed files in folders | hidden and system files | a file cannot be made read-only here: +R does nothing |
| **GNU bc and dc** 1.07.1 (DJGPP) | Works | Mac | Pi, roots and logarithms to 60 digits and the factorial of 200: the same as on the Mac | typing into it | needs CWSDPMI.EXE beside it |
| **GNU bash** 4.2.53 (DJGPP) | Works | Mac | A script with loops, arithmetic, arrays and file names: the same as on the Mac | typing into it; starting other programs | needs CWSDPMI.EXE beside it |
| **GNU file and diff tools** 4.1 and 3.7 (DJGPP) | Works | Mac | ls, cp, mv, rm, mkdir, dd, touch, du, cmp and diff with long file names | links and rights, which DOS has not | SET LFN=Y for long names; needs CWSDPMI.EXE beside them |
| **NuSound** 1.02 | Works | Mac | Played one of its sounds through the speaker, at five speeds from an XT to a fast 486 | hearing it; an iPhone or iPad; taking the place of the beep; its menu | speed: any limit, for example 386; a sound's name as an option; it measures the computer: at full speed it ends with a divide overflow |
| **ARJ** 2.41a | Works | Mac | Made archives by all five methods and one with a password, with a folder; each came back byte for byte | its screen for a person; unpacking; an iPhone or iPad | none needed |
| **LHA** 2.13 | Works | Mac | Made archives by its new and old methods and one that unpacks itself; each came back byte for byte | unpacking; an iPhone or iPad | none needed |
| **PKPAK** 3.61 | Works | Mac | Made ARC archives; each came back byte for byte | PKUNPAK; an iPhone or iPad | none needed |
| **ZOO** 2.10 | Works | Mac | Made archives by both methods, with a folder; each came back byte for byte | unpacking; an iPhone or iPad | none needed |
| **DOSmusic** 0.10.0 | Works | iPhone 15 | Ran and worked for a person on the iPhone. On a Mac, its own test: the tune by FM, Sound Blaster, UltraSound, PC speaker and MIDI out, in tune and in time; notes from a MIDI keyboard; a sound recorded, kept on D: and played in tune | which cards, recording and a MIDI keyboard on the iPhone was not said; an iPad | comes with the app |
| **KrisCards** 3.52 | Works | Mac | Its menus, and a carol by the speaker | hearing it; an iPhone or iPad; making a card; printing | speed: a limit, for example 386; at full speed a carol ends it with a division by zero |
| **Blaster Master** 6.2 | Works | Mac | Recorded a tone of 440 Hz into a VOC file: 440 Hz in the file | hearing it; an iPhone or iPad; its effects; at full speed the recording was not reached | speed: Fast 486 |
| **Perfect Pitch** 1.0 | Works | Mac | A tone of 440 Hz was shown as A | hearing it; an iPhone or iPad; scales; other notes | speed: 486 or slower; at full speed it stops with "Dma operation timeout" |
| **FFT-Scope** 1994 | Works | Mac | FFTSCOPE showed a tone of 440 Hz as a peak, FT-SCOPE as a clean wave | hearing it; an iPhone or iPad; its other effects; STEREO and MIXER | type 11000 as the sample rate |
| **Scope** 3.2 | Works | Mac | Its shapes turned while it listened | hearing it; an iPhone or iPad; whether they follow music | none needed |
| **DTMF decoder** 386 demo | Works | Mac | Decoded dialled tones: 5, 5, 5, 1, 2, all right | hearing it; an iPhone or iPad; the 486 and 387 versions | option: 4000; the demo stops after five tones |
| **Music Equalizer** FunPack 1 | Works | Mac | Showed a tone of 440 Hz as one peak | hearing it; an iPhone or iPad; changing the sample rate | type 15000 as the sample rate |
| **Unreal (Future Crew)** 1992 | Works | Mac | Ran for 20 s with the Sound Blaster: pictures and music | hearing it; an iPhone or iPad; to its end | choose SoundBlaster in its first screen; needs 600000 bytes free |
| **FREQ** 5.1 | Works | Mac | Showed a tone of 440 Hz as a peak, with its scales and numbers | hearing it; an iPhone or iPad; its settings | none needed |
| **SPECGRAM** 2 (specgrm2) | Works | Mac | Drew the spectrogram of a tone of 440 Hz at 800x600 | hearing it; an iPhone or iPad; its settings | in SPECGRAM.INI, Soundcard: 3 (Sound Blaster 16) |
| **Daqarta** 1.15 | Works | Mac | Its main screen, drawing the 500 Hz wave it makes itself | hearing it; an iPhone or iPad; the microphone | checks the date of its help file: unpack it so that files keep their dates, as the app does |
| **Christmas Card 98** 1998 | Works | Mac | Its picture moved and its music played | hearing it; an iPhone or iPad; to its end | needs CWSDPMI.EXE beside it, as it comes; as LMUSe: cause not known |
| **CACHECHK** 7 | Works | Mac | Its table of memory times, even in all sizes | an iPhone or iPad | needs the engine of 2026-12-26 or later: the clock jumped before; its figures say nothing about a real processor |
| **MEMSPEED** 3.10 | Partly | Mac | All nine measurements, with times that agree | an iPhone or iPad | some of its sizes are negative: too much memory a second for its numbers |
| **VGA Magic** 1.0 | Opens | Mac | Its title, with the colours moving | hearing it; an iPhone or iPad; its patterns and menus | needs the engine of 2026-12-26 or later: it looks for the VGA's own ROM |
| **PKZIP and PKUNZIP** 2.04e | Works | Mac | Packed files and a folder and unpacked them itself: each came back byte for byte; its archive opened on a Mac; its self-extracting one unpacked itself | an iPhone or iPad; its other options | needs the engine of 2026-12-26 or later: folders were lost |
| **RAR** 1.53, 1.55, 2.00 and 2.06 | Works | Mac | All four installed themselves; packed files and a folder and unpacked them itself: each came back byte for byte | an iPhone or iPad; its screen for a person | needs the engine of 2026-12-26 or later: its installer saw no keys |
| **LHA** 2.12 | Works | Mac | Packed files and a folder and unpacked them itself: each came back byte for byte; its archive opened on a Mac | an iPhone or iPad; its other options | none needed |
| **UltraCompressor II** revision 3 | Works | Mac | Installed itself; packed three files and unpacked them: the same byte for byte | an iPhone or iPad; folders | it unpacks to the root of the drive, as in DOSBox Pure |
| **GZIP and GZIP386** 1.2.4 | Works | Mac | Packed a file, which was right on a Mac, and unpacked it | an iPhone or iPad | none needed |
| **TAR** tar4dos | Works | Mac | Packed two files; right on a Mac | an iPhone or iPad; folders | none needed |
| **Hyper** 2.5 | Works | Mac | Packed two files and unpacked them: the same byte for byte | an iPhone or iPad; folders | none needed |
| **AIN** 2.2 | Works | Mac | Packed files and a folder and unpacked them itself: each came back byte for byte | an iPhone or iPad | none needed |
| **LIMIT** 1.0 | Works | Mac | Packed files and a folder and unpacked them itself: each came back byte for byte | an iPhone or iPad | none needed |
| **RKIVE** 1.14 | Works | Mac | Packed two files and unpacked them: the same byte for byte | an iPhone or iPad; folders | none needed |
| **LZEXE** 0.91 | Works | Mac | Packed a program, which then ran and gave the same output; UNP 4.11 unpacked it again | an iPhone or iPad | none needed |
| **PKLITE** 2.01 | Works | Mac | Packed a program, which then ran and gave the same output; UNP 4.11 unpacked it again | an iPhone or iPad | none needed |
| **DIET** 1.45f | Works | Mac | Packed a program, which then ran and gave the same output; UNP 4.11 unpacked it again | an iPhone or iPad; staying in memory | none needed |
| **WWPACK** 3.04a | Works | Mac | Installed itself; packed a program, which then ran and gave the same output | an iPhone or iPad | none needed |
| **TINYPROG** 3.9 | Works | Mac | Packed a program, which then ran and gave the same output | an iPhone or iPad | none needed |
| **XPACK** 1.67 | Works | Mac | Packed a program, which then ran and gave the same output | an iPhone or iPad; its archives; disk images | needs the engine of 2026-12-26 or later: it uses the instruction F1h |
| **UPX** 5.3.1 | Works | Mac | Packed a program, which then ran and gave the same output | an iPhone or iPad; 32-bit programs | none needed |
| **UNP** 4.11 | Works | Mac | Unpacked programs packed by LZEXE, PKLITE and DIET | an iPhone or iPad; others | none needed |
| **Turbo Pascal** 5.5 | Works | Mac | Compiled a program at the prompt and in its own windows (Ctrl and F9); it ran and its sums were right | an iPhone or iPad; its installer to the end; the debugger; graphics | given away by Borland |
| **NASM and NDISASM** 2.16.03 | Works | Mac | Assembled a program, which ran, and took it apart again | an iPhone or iPad | none needed |
| **flat assembler** 1.73.35 | Works | Mac | Assembled a program, which ran; its editor (FASMD) showed the source in colours | an iPhone or iPad; typing in its editor | run CWSDPMI.EXE -p first |
| **DEBUG and DEBUGX** 2.51 | Works | Mac | Stepped through programs of 16 and 32 bits: the registers were right; stopped at a breakpoint | an iPhone or iPad; protected mode | none needed |
| **Vim** 5.3, 16 and 32 bits | Works | Mac | Text typed and saved; a word replaced through a whole file | an iPhone or iPad; its colours and help | the 32-bit one needs the engine of 2026-12-26 or later: only the first key was seen |
| **Thomson-Davis Editor** 5.0, 16 and 32 bits | Works | Mac | Text typed and saved | an iPhone or iPad; more than one window; the mouse | the 32-bit one needs the engine of 2026-12-26 or later: only the first key was seen. Started from a batch file it asks for the name when it saves, as in DOSBox Pure |
| **EDIT (Dale Chun)** 2.51 | Works | Mac | Text typed and saved | an iPhone or iPad | none needed |
| **PEDIT** 3.30 | Works | Mac | Text typed and saved | an iPhone or iPad; its menus | none needed |
| **TSR Utilities (MARK, RELEASE, MAPMEM)** 3.5 | Works | Mac | MARK, a resident program and RELEASE: the memory was as before | an iPhone or iPad; the other tools | none needed |
| **DOSKEY** MS-DOS | Works | Mac | Stayed in memory and kept a macro | an iPhone or iPad; its keys; running the macro | none needed |
| **SMARTDRV** 5.02 | Works | Mac | Stayed in memory and showed its table | an iPhone or iPad; whether it makes anything quicker: there is no disk to speed up | needs the engine of 2026-12-26 or later: it looks for the device drivers |
| **Microsoft Mouse Driver** 9.00 | Works | Mac | Found the mouse driver that is always there, and left | an iPhone or iPad | not needed |
| **CuteMouse** 1.8 | Fails | Mac | Unpacked itself; then "device not found" | an iPhone or iPad | not needed: a mouse driver is always there, and no mouse for another one |
| **FreeDOS EDIT** 0.9a (package 0.9b) | Works | Mac | Text typed, saved by the File menu and left by Alt and X; found a word; its help | an iPhone or iPad; the mouse; two files at once; printing | its help is found only for a text in the folder it was started from: it looks for EDIT.HLP beside the text |

## A whole archive, each program for six seconds

The main program of 449 packages from Simtel's MS-DOS archive (music, sound, mouse, VGA, memory, system information, multimedia) was started on a computer with two keys
pressed: **390 showed a screen or a message, 34 were heard, 16 showed nothing** (some are not meant to) **and 9 were stopped by an error.** Many were not used further, so a name here says only that much.

- **Heard:** ADDMEM.EXE (addmem25), BACH.EXE (classic), BACH.EXE (jsbach), BACHBEET.EXE (musicdos), BECAUSE.EXE (because), BEEP.EXE (beep12), BMASTER.EXE (bmstr62), CARD.EXE (ccard98), CHACONNE.COM (chaconne), CMINOR.COM (cminor), DOUSOUND.COM (dousound), FEDITOR.EXE (vgafed30), INFORMER.EXE (informer), INSTALL.EXE (wm10_1), INT_MUS.EXE (int_mus), INVENTN4.COM (inventn4), IRISHB.COM (pmmuz), KARAOKE.EXE (karaok25), LMUS.EXE (lmuse07b), MAPLLEAF.COM (maplleaf), MEMDOC.EXE (memblk39), MIXTEST.EXE (smix130), MIXTEST.EXE (smixc130), PAKLBEL.COM (paklbel), PLAYBWC.EXE (playbwc), PLAYMUS1.EXE (sngply10), PPIANO.EXE (ppiano), SBPLAY.EXE (sbply257), SOUND.EXE (soundfx4), SYSCHK.EXE (syschk45), SYSID.EXE (sysid602), TURKISH.COM (turkish), VATDEMO.EXE (vat061), VGREET.EXE (vgreet)
- **Nothing seen:** 28STD.COM (fontpack), A20ON.COM (a20off), AB.EXE (ab111), BALLS1.EXE (vballs11), BITFONT.EXE (bitfont2), CE.EXE (2l8ce115), D10CTL.EXE (d10ctl11), FAKEVGA.COM (fakevga), HWINFO.EXE (hwinf470), IFS.EXE (ifs15), MENUMOUS.COM (menumous), SPRAY.COM (spray), STICKS.EXE (vgakit52), TSTDRV.COM (horndrv1), TSTDRV.COM (horndrv2), WMTMC.COM (wmtmc105)
- **Stopped by an error:** ASTRA.EXE (astra), CPUTEST.EXE (cputest), DEMM.EXE (demm), FMPLAY.EXE (fmplay), NUSOUND.COM (nusnd102), QV.EXE (qvpro248), QV.EXE (qvpro249), QV.EXE (qvpro250), VE.COM (ve33)
- The rest is in `compat/survey.tsv`.

## Not tried yet

What many people will want, and what each needs. Nobody has run these here: reports are welcome.

| Programs | Kind | Needs |
|---|---|---|
| WordPerfect 5.1 | word processor | text screens, its own printer files |
| WordStar 4 to 7 | word processor | text screens |
| Microsoft Word 5.5 | word processor | text screens, mouse |
| Lotus 1-2-3 2.x and 3.x | spreadsheet | text and picture screens, expanded memory; 3.x its own DOS extender |
| Quattro Pro | spreadsheet | text and picture screens, expanded memory |
| dBase III Plus, dBase IV | database | text screens |
| FoxPro 2, Clipper programs | database | text screens, expanded memory or a DOS extender |
| Norton Commander 5, Volkov Commander | file manager | text screens, starting other programs |
| XTree Gold | file manager | text screens |
| QBasic, GW-BASIC | programming | text and picture screens, the speaker |
| Turbo Pascal 6 and 7, Turbo C | programming | text screens; its timing fault on quick processors is dealt with |
| Deluxe Paint II Enhanced | drawing | VGA picture modes, mouse |
| Autodesk Animator | drawing | 320x200 in 256 colours, mouse |
| AutoCAD R10 to R12 | drawing | a maths processor, a DOS extender |
| Texture, early Cakewalk (to 3.0) | MIDI sequencer | the MPU-401's intelligent mode |
| Band-in-a-Box | accompaniment | General MIDI |
| Ballade, Musicator | MIDI notation | the MPU-401 |
| Monkey Island, Day of the Tentacle | games | 320x200, FM and MIDI music, mouse |
| King's Quest, Space Quest (Sierra) | games | EGA and VGA, FM and MIDI music |
| Prince of Persia, Lemmings | games | VGA, the speaker or FM |
| SimCity 2000, Civilization, X-COM | games | a DOS extender or expanded memory, mouse |
| Warcraft II, Command & Conquer | games | a DOS extender, 640x480, a CD (not there yet) |
| Windows 3.1 | system | not expected to start: it wants a real DOS below it |
