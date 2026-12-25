# `.mDOS`: a DOS program that installs with a tap

An open format: anyone may make one for a DOS program they may pass on. `scripts/make-mdos.py` does. Version 1.

A `.mDOS` file is a zip (stored or deflated, no encryption) with `MDOS.JSON` and the program's files under `FILES/`:

    {
      "mdos": 1,
      "id": "com.example.player",          letters, digits, dots and hyphens; the same for every version
      "name": "Player",                    shown to the person
      "version": "1.2.0",                  numbers and dots, compared number by number
      "folder": "PLAYER",                  its folder on C:, 8 characters at most
      "programs": [ { "name": "Player", "run": "PLAY.EXE", "options": "/H", "speed": "386" } ],
      "files": { "PLAY.EXE": "<SHA-256>", "DOCS/README.TXT": "<SHA-256>" }
    }

`options` and `speed` may be left out. Speeds: `full` (as when left out), `fast486`, `486`, `386`, `286`, `xt`.

The file itself is best named as DOS would, with the program's folder: `PLAYER.mDOS`.

## What a host does

- **C: is for programs, D: for what the person makes.** A bundle writes only in its own folder on C:. A program that is made for this keeps its
  files on D:, in a folder of its own name, when there is a D: it can write to; one that saves beside its EXE goes on working, and its files are kept (below).
- **Everything is checked before anything is written:** every name is 8.3 (`A-Z 0-9 _ - ~ ! # $ % & ' ( ) @ ^ { }`), upper case, no DOS device
  (`CON`, `NUL`, `COM1` ...); the zip holds exactly the files listed, and each has its hash; at most 5000 files and 512 MB.
- **An update replaces the files it lists**, and takes away those the version before listed and it does not, unless they were changed since. A listed
  file that was changed on the device and is the same in both versions (a settings file) stays as it was changed. Any other file in the folder is left alone.
- **The newest version stays.** An older one is refused; the same one is installed again.
- **Removing** takes away what was installed and not changed since; what the person made stays, and is there again when the bundle is installed anew.
- A folder on C: that another bundle has, or that no bundle made, is not written to.
- The bundle itself is kept, so that C: can be made again.
