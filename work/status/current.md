# Current

- **`v0.5.11` shipped** (`https://github.com/ikhbat-org/bayan/releases/tag/v0.5.11`, `116ad5343f`).
- **`v0.6.0` (Spec 033 owned `Text` & borrowed `string` foundation) in flight** — PR #33 (`release/0.6.0` → `main`).
- **`0.6.1` & `0.6.2` landed on `dev`** (through `1d55f161dd`).

## Status (2027-01-02)

1. **`v0.6.0` release (PR #33 in flight)**: Spec 033 owned `Text`, `BYN2308`/`BYN3308`, drop-table release, and `runtime/tests/text-owned.c` cut on `release/0.6.0` and awaiting merge/tag.
2. **`0.6.1` landed on `dev`**: computed `Map<string, V>` owned keys (`Q1400`), `StrBuf.toText()` (`Q1380`), `std.text.Unicode` rename (`BYN2801`), CI/build speedups (Spec 039 OD1/OD2, shard planning, caches), and post-`0.6.0` full codebase audit fixes (42/43 findings).
3. **`0.6.2` landed on `dev`**: shared content-hashed per-module `.o` caching (`--split-c`), `src/`-generated `STATUS.md` + `spec-tag --probe`, and manifesto example / per-minor audit guards.
4. **`0.6.3` landed on `dev`**: nightly workflow hygiene (`llm-eval-nightly` zig cache + per-ref concurrency, `laws-nightly` failure alert, `bench-nightly` cron stagger + OD5 rebaseline run `53320696126`), dedicated CI coverage ratchet (`.github/workflows/coverage.yml` on `dev` pushes + wired into `release.yml` and `gates-reuse`), and `0.6.1` release prep.

### Next

- Ship `v0.6.0` (merge PR #33, tag & publish release).
- Cut `0.6.1` off `dev`.
- Finish `0.6.3`.
