# The record of DOS programs tried with MIDIDOS for iPhone and iPad

- `programs.tsv`: programs that were really used, one a row. **result:** `works` (all that was tried worked), `partly`, `opens` (its screen came up and nothing
  more was tried), `fails`. **where:** `iPhone 15`, or `Mac` (the same engine in the test runner, with no person hearing it).
- `survey.tsv`: a whole archive, each zip's main program started for six seconds with two keys pressed. It says that something came up, no more.
- `wanted.tsv`: what many people will want to run and nobody has tried here, with what each needs. Nothing in it is a promise.

`scripts/compat-list.py` makes `docs/COMPATIBILITY.md` of the three. Add a row whatever the result; say what was not tried. No program is kept or provided here.
