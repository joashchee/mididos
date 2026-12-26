# MIDIDOS for iPhone and iPad

A DOS machine for sound and MIDI. This branch shares no code and no history with `main`, which is the version for other computers.

**Early.** The app has run one music program cleanly on a real device; the rest was tried in the test runner on a Mac.

- A 486 with 16 MB, the VGA's text and picture modes and the CGA's and EGA's before them, VESA 640x400, 640x480 and 800x600; Sound Blaster 16 (220h, IRQ 7,
  DMA 1 and 5) that records from the microphone, OPL3, UltraSound with 1 MB (240h, IRQ 5, DMA 3), PC speaker, MPU-401 (330h, IRQ 9; UART mode, and
  the intelligent mode) and the Sound Blaster's own MIDI port, with a
  General MIDI synthesizer behind it (Fluid (R3) GM); in the app, MIDI can go to a connected
  device instead, and connected keyboards play into the program.
- Its own BIOS, mouse driver, XMS, EMS (8 MB) and DOS 5 with long file names, control blocks, COMMAND.COM and batch files (with `<`, `>`, `|` and FOR): C: and D: are folders. Nothing outside them can be reached.
  Names with accents, 8.3 ones too, are given and taken in code page 437; a file keeps its short name (`NAME~1.TXT`) as long as the program runs.

Not there yet: CDs. The MPU-401's intelligent mode has recording,
but no sequencer that needs it has been tried.

`docs/COMPATIBILITY.md` says which DOS programs were tried, where, and what was not tried (`compat/README.md` has the rules).

    scripts/fetch-parts.sh       # the parts, at the hashes in parts/PIN
    make                         # build/host/run, the test runner
    tests/run.sh                 # needs nasm
    tests/x86val.sh              # the x86 Validation Suite, fetched: 34 groups of processor tests
    tests/sst386.sh              # a real 386's answers to 1.76 million instructions, fetched: 600 MB, once
    build/host/run -d DATA_FOLDER FOLDER 'C:\PROGRAM.EXE'
    scripts/build-app.sh check   # compiles the app for iPhone and iPad; without `check` it makes the Xcode project (XcodeGen)

    MIDIDOS_SHIPPED=FOLDER scripts/build-app.sh    # with the DOS programs of shipped/PIN, from that folder: DOSmusic, unpacked to C:\DOSMUSIC at the first start
    MIDIDOS_TESTING=FOLDER scripts/build-app.sh    # MIDIDOS Test, a second app beside the real one, with programs of your own to try (FOLDER/TESTS.tsv); never for release

    scripts/draw-icon.py         # the app's icon, drawn anew after a change to it

    scripts/put-testing.sh       # builds MIDIDOS Test and installs it on every connected device
    scripts/pull-reports.sh      # copies the app's reports from every connected device to build/reports, and works out the baselines
    scripts/baselines.py         # the baselines again, or from the .zip files the testing app shares: build/baselines/BASELINES.md

GitHub runs the three tests and compiles the app at each push (`.github/workflows/test.yml`). `DEVELOPER_DIR` names another Xcode than `/Applications/Xcode.app`.

The app has a button for the mouse: Direct Touch (the pointer is under the finger) or Touch Pad (a finger moves it, a tap clicks, a tap
and a drag holds the button, two fingers tapping are the right button).

On its side the picture is at the top, and what it leaves below is used: a keyboard when there is room, a piano that plays into the program as a MIDI keyboard does for a sequencer, a gamepad for a game
(`known/programs.tsv`, `panel`), or a strip of useful keys. Any of them can be chosen for each program, also where there is no room: the picture is smaller then. The gamepad's buttons are keys, and may be others.

A connected keyboard's keys go to the program as a PC's, by their place (the American layout), but for those with Command, which stay the system's. The number pad gives arrows until
Num Lock (Clear) is pressed. While the on-screen keyboard is open, a connected one types text only.

It needs iOS or iPadOS 15. It keeps two drives in the Files app: C: (`DOSBOOT`) for programs and D: (`DOSDATA`) for what is made with them.
Add DOS Program unpacks an archive of the DOS days into a folder of its own on C: and offers the .EXE, .COM and .BAT files in it for the list: ZIP (stored, shrunk, imploded, deflated), LZH
(lh0, lh1, lh4 to lh7), ARJ, ARC and ZOO, and programs that unpack themselves and are one of these. Not RAR, not one in several parts or with a password. `engine/unpack.c` is our own;
`tests/archives` has small ones made by the DOS programs themselves, and `MIDIDOS_ARCHIVES=FOLDER tests/run.sh` tries real ones. A folder can also be opened and its programs run from there.
An archive sent to the app, by AirDrop or from Files and other apps, is unpacked at once and its likeliest program goes into the list by itself (`app/Guess.swift`: the archive's name, batch files
that start a program, size; not installers, extenders and Windows programs); another can be chosen. Well-known programs are recognised by their files (`known/programs.tsv`)
and get their name, their sound setup and what is good to know. When an installer has run, what it put in a new folder on C: goes into the list too.

At its first start the app measures the device, two seconds, and chooses full or light sound by it; "This device" shows the result and the choice.
`scripts/collect-bench.py` keeps what the reports say of each model in `bench/devices.tsv`.

The button beside a program's name opens its options: a name of the person's own for the list (else the file's, without folder and extension), what DOS gets after the name, how fast the processor is, and whether the
display card is a plain VGA without VESA.

The app's Privacy page shows `app/PRIVACY.txt`; what the app does with data and that text change together.

Each program's options have its statistics: times run, total time, processor use, trouble keeping up, heat and battery. They stay on the device.

MIDIDOS Test, the testing build, measures more: in every report the app's memory, the main thread, the longest slice and picture, how long sound blocks took, the loudest sample, the engine's and the system's messages, and a
picture of the screen at the end; Apple's own figures and crash reports when they come. It runs every program by itself, once or at four speeds (25 seconds each, unpacked anew each time, with the keys of `TESTS.tsv`'s seventh column; it waits for a hot device to cool,
and goes on after a crash), and measures the device one kind of work at a time and for 90 seconds on end. After a run by hand it asks how it was. Programs a person has run are green in its list, those run only by themselves blue.
`FOLDER/TESTFILE.zip` is unpacked to D:. `scripts/baselines.py` makes of all reports the best speed for each program (the slowest that sounds as full speed does, by `bench/sound.tsv`), what each needs of a device, and what went wrong.

The app writes a report of each run (Files, On My iPhone, MIDIDOS, Reports): the device's model, load, sound and heat, second by second.

`engine/` is the machine, `synth/` its MIDI synthesizer, `host/` the test runner, `app/` the app. `scripts/check-licences.sh` fails on any GPL or LGPL source.
