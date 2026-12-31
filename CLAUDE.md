# MIDIDOS

MIDIDOS is made with the MIDIDOS engine, which is not in this repository (until 2026-12-31 it was its branch `ios`). Here is the Linux host for the R36S (under Pockette), which takes either engine, and the DOSBox engine (DOSBox Pure), for Pockette today and to compare with (`docs/HOST.md`).
GPL-2.0-or-later.

- **This repository is meant to be public.** No private paths, private repository names or maintainer-only state in tracked
  files or commits. The maintainer's local notes go in `CLAUDE.local.md` (ignored by git); read it when it is there.
- **No plans in this repository.** Plans, research and the roadmap are the maintainer's and stay in files git ignores. Nothing
  of them goes into a tracked file or a commit message.
- **The core is not kept here.** It is fetched at the commit and SHA-256 in `core/PIN`. Our changes to it are made by
  `core/prepare.sh`, which every build runs, and are recorded in `NOTICE`; keep them few. Never put anything without a
  licence that passes on into this repository or a build.
- **The name is written MIDIDOS, in capitals, wherever a person reads it** (the maintainer, 2026-12-31): texts, screens, menus, lists, posts, comments. Small letters only where code needs them: file, folder and command names, identifiers, addresses, `AH_HOST=mididos`, and
  the `mididos:` that begins a line of a log.
- **Licences:** never turn on `C_DBP_SUPPORT_MIDI_ADLIB` (it would make the build GPL-3.0-or-later). A new or updated piece of
  the core gets its licence checked and recorded.
- **Publisher Scoreless Music** (MIDIDOS is a Scoreless Music release), bundle identifier `com.scorelessmusic.mididos.direct` for the Mac's
  direct download and `com.scorelessmusic.mididos` for the App Store's app on iPhone, iPad and Mac (the maintainer, 2026-12-26), which are two programs. All Apple signing and notarization is by Scoreless Music,
  on the maintainer's Mac, never on CI. "Build the macOS app" means the `.app` only.
- **Audio fidelity is a prime priority** (the maintainer, 2026-12-16): sound and MIDI play clean on every platform and every output
  (speaker, headphones, USB) before anything else is tuned; a click, crackle, stutter or dropout is a bug, to be traced to its cause
  (ours, the core's or the system's). On the R36S, USB sound plays clean only with Pockette's USB audio hold (the USB interrupt on its own
  core, that core kept out of deep sleep, the clock held; Pockette's `docs/R36S-AUDIO.md`, "USB audio").
- **R36S:** genuine RK3326 boards only. Build for the Cortex-A35, **never `-march=native`**. Real-time priority for the sound
  thread only, never a thread that can spin. The speaker plays the left channel only, so sound goes through the system's
  default ALSA device (which mixes to mono), never `hw:0,0`. `docs/R36S.md` has the facts used.
- **Comparisons with DOSBox Staging must be fair** (`docs/BENCHMARK.md`): a setting changed here is changed in Pockette's
  launcher and in `host/apple`'s `MachineConfig` too.
- **No DOS programs, games, ROMs or sound banks** in the repository or the apps; users bring their own. **Two exceptions. Fluid (R3)
  GM** (MIT), the built-in synthesizer's default bank for all MIDI synth use (the maintainer, 2026-12-14). It is fetched at build
  time at the hash in `soundfont/PIN` and shipped with the builds that have the synthesizer, never committed (148 MB). **DOSmusic**, in the Mac app (the maintainer, 2026-12-26):
  put in at build time at the hash in `shipped/PIN`, never committed; a separate work that may be passed on unchanged.
- Errors a person sees float and stay until acknowledged; every wait shows progress; nothing a user sees mentions
  development documents. The shared UI kit is vendored when the first screen of our own is written, and never edited here.
- Say what was not run on a real R36S, iPhone or iPad.
