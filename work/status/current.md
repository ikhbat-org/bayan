# Current

- **`v0.5.11` shipped** (`https://github.com/ikhbat-org/bayan/releases/tag/v0.5.11`, `116ad5343f`) and `dev` advanced to `0.6.0-dev`.
- **`0.6.0` (Spec 033 owned `Text` & borrowed `string` foundation) landed on `dev`** (`64c6761b3c`), verified on `wp1` (553/553 semantics, 689/689 emitter, 11/11 `BAYAN_VERIFY_OWNERSHIP=1`, 52/52 LSan 0 bytes leaked, 43,664 goldens + `bayan` + `parity` + `scripts` + `repo` + `runtime` + `docs` green, `bootstrap-check: OK`).

## Status (2027-01-02)

1. **`v0.5.11` released & announced**: PR #30 passed 57/57 checks, merged into `main` (`116ad5343f`), tag `v0.5.11` `release.yml` passed 12/12 (`53200730473`), GitHub Release published, announced on `~/Developer/ikhbat.org/coordination.md` via `bayan-board`, and `dev` advanced to `0.6.0-dev` (`f5ee0e0f82`).
2. **`0.6.0` Owned `Text` (Spec 033) landed on `dev` (`64c6761b3c`)**:
   - Runtime: `byn_text`, `byn_text_copy`, `byn_text_str`, `byn_text_release`, `BYN_RUNTIME_VERSION=43`, `runtime/tests/text-owned.c` (ASan+UBSan clean).
   - Semantics: `BuiltinKind.text`, `Text(x)`, staged `.copy()`, implicit `Text`→`string` borrow (`ConversionKind.textToString`) bounded by owner region, `BYN2308` (`textNeedsCopy`), `BYN3308` (`textViewOfTemporary`).
   - Emitter: `byn_text` C representation, deterministic release on scope exit/reassignment/move/containers via drop table, debug ownership tracking.
   - Tests & Docs: 6 `diag/text-*`, 3 `run/text-*`, 3 `run/leak-shape-text-*`, 1M reassignment bound in `src/driver/bounds.byn`, `docs/memory-leaks.md`, `033-plan.md`, `033-tasks.md`.

### Next

- Cut & ship `0.6.0` (`release/0.6.0`), then begin `0.6.1` (`Q1400` computed `Map<string, _>` keys & `Q1380` `StrBuf` frees per `docs/roadmap/0.6.md`).
