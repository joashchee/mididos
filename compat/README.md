# DOS programs tried with mididos

`programs.tsv` is the record: one row for every program that has been tried, whatever the result. `scripts/compat-list.py` writes
`docs/COMPATIBILITY.md` from it (the list people read); `scripts/compat-list.py --check` validates the rows. Edit the TSV, not the markdown.

- **status:** `works` (everything tried worked; what was tried is in `tested`), `partly` (something works, something does not; say what in `notes`),
  `fails` (does not work; say why if known). A program nobody has tried has no row.
- **where_tested:** `unit` (a real R36S running Pockette), `container` (mididos on a computer set up as an R36S: same emulator and settings,
  but no real sound output, speed or buttons), or `unit+container`. The published list says plainly which, and a row is never described as
  working on the R36S on the strength of a container run alone.
- Every row carries the mididos version, the date, the interface the program used, what was tried and what was **not** tried.
- No program, driver, manual or sound file is stored here. `sha256` is of the archive the tested copy came from, so a copy can be
  recognised; `source` names where it came from.
- A program whose licence does not allow it to be passed on is listed (name, version, result) but never provided by us: people bring their own.
- **`survey.tsv`** is the short record of programs only started, not used: they opened, and nothing more is claimed. Its two last ratings are the DOSBox-X project's (`msdostest`, MIT). A program
  that is then really tried gets a row in `programs.tsv` too.
