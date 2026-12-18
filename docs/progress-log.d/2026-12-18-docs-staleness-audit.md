## 2026-12-18 — docs staleness audit against `dev`

- Owner asked that no document be stale. Audited README, STATUS, library tiers, memory-leaks, the spec's status tags and
  the site pages against `lib/`, `src/semantics/builtins.byn` and `CHANGELOG.md` [Unreleased].
- Fixed: README's std table (it said `std.time` was not built; it lacked `File`, `Fs.entries`/`DirEntry`, `Path`,
  `Env`, `Callbacks`, `Test`, `Memory`, `Fiber`, `Utf8`/`Hex`/`Symbol`, `Time`, the `List` queries; closures added to
  the language list); library-tiers std statuses; STATUS rows for the 0.5.7 features; memory-leaks rows for spec 027
  phase 2 pieces that are built, and a stored-callback registry row; spec §3.16, §16 and §18 status tags; site pages
  that called `where`, `sort(by:)`, `first`, `Path`, `Fs`, `Env`, `Time.now`, directory creation and `dyn (A -> B)`
  planned.
- Guard: `scripts/docs/check.sh` (n) fails when README's std table does not name a `lib/std` module, a built-in
  namespace of `builtins.byn` or a listed built-in type; a case in `check.test.sh`.
- Not fixed, noted: the built-in `Time` (a wall-clock reading) shares its name with spec §16.5's time-of-day `Time`.
