### 2026-12-24: preparation for the renumbering (spec 038)

- T2: BYN5001 is a lint on the public API (Q1319 closed).
- T3b: `scripts/agents/alloc-id.sh diag --group NNN` gives the lowest free number of a group of the new scheme.
- T4: the lexer codes are an explicit table, so a rewrite by table lookup reaches them.

T5: `scripts/docs/renumber-codes.sh` (with `tools/renumber-codes.byn`) applies the map: a dry run by default, `--write`, and `--prove REF`. A trial on the whole tree changed about 31,000 files and renamed the 908 input blobs and the trees that name them; the proof found no other difference in 176,000 files, and `input-blobs.test.sh` passed. `scripts/docs/renumber-codes.test.sh` tests it.

T7: `bayan explain` adds "Before 0.5.9, BYN2202 was TypeMismatch, now BYN2300." once the map is applied: `gen-driver-files.sh` writes `src/driver/oldcodes.byn` from the map, empty until `typeMismatch` has its new number.
