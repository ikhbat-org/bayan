Status: record, 2026-12-16
Release: unscheduled
Sources: scripts/hardening/lsan-ratchet.tsv, CI dry run 49658244279, decisions 029 and 030

# Where Bayān leaks (0.5.6 candidate, 2026-12-16)

Sources: `scripts/hardening/lsan-ratchet.tsv` (169 keys), CI leak-check of dry run 49658244279, `CHANGELOG.md` 0.5.6 Known limits, decision 029/030, `work/todo.md`.

## 1. Totals (ratchet, bytes leaked by golden `run/` cases under LeakSanitizer)

| Slice | Keys | Bytes |
|---|---|---|
| All rows | 169 | 305,813,743 |
| `memory-set-limit-off` + `memory-limit-env-over-baked_main` (deliberate 150 MB stress programs, decision 029 option e: leave out) | 2 | 304,087,072 (99.4%) |
| Everything else | 167 | 1,726,671 |
| of which `io-run`, `io-run-input`, `io-run-omitted` | 3 | 1,532,231 |
| of which strings (spec 033 `Text`: `string-copy-default`, `strbuf-*`, `compute-join-string`, `format-width-cut-code-point`, ...) | ~20 | ~35,000 |

## 2. By cause (what is not freed)

| Cause | Examples (ratchet keys) | Fix |
|---|---|---|
| Strings: owned and borrowed share one type, so a copy is never freed | `string-copy-default` 4165, `strbuf-loan-safe-members` 4160, `compute-join-string` 8909, `strbuf-grow` 4080, `std-json` 900, `utf8-decode` 360 | spec 033 `Text` (0.5.7) |
| `Arena` is not a unique handle (Q1317), reassignment leaks | `channel-map-arena-reset`, `channel-send-handle-with-move` 136 | unique Arena (decision 030, 0.5.7) |
| `Owned<T>` / `Result` payloads, `Owned<dyn I>` by-value parameter without `move` | todo `lowerchannel.byn:47` (24 B per call; 4.8 MB over 200,000 calls) | 0.5.7 |
| `Mutex` / `AsyncMutex` / `Arc` in a struct field, collection or optional never dropped | todo `cprint/lock.byn:8`; `mutex-store-survives-fiber` 332 | 0.5.7 |
| `Map` values, `AsyncMutex` contents holding a `CancelSource` | `child-stream*`, `spawn-*-parent-memory` ~220 each | 0.5.7 |
| Payload fields of error cases not dropped (Q311, r3-53h/c2) | `list-drop-*` fixed in 0.5.6; payloads still open | 0.5.7 |
| `io.run` child output buffers | `io-run` 600,010, `io-run-input` 600,015, `io-run-omitted` 332,206 | not analysed: needs a look (largest non-stress rows) |
| Runtime: General-allocator `StrBuf` grow leaks old blocks (Q745), `byn_args` never freed (32 B per program) | `strbuf-grow`, every program | runtime fix, small |
| Fibers parked at exit | `symbol-intern-workers` 6,400 | by design today |

## 3. CI says (dry run 49658244279, leak-check): golden 771 pass; leaking 178 keys, 311,979,977 B; over ratchet 16
    lsan: golden 771 passed, 0 failed; runtime 73 ok, 0 failed; leaking 178 keys, 311979977 bytes; over ratchet 16
      leak channel-map-arena-reset: 202 bytes (ratchet 186)
      leak channel-union-payload: 222 bytes (ratchet 110)
      leak fs-real-path: 106 bytes (ratchet 92)
      leak ide-p2-streams: 738462 bytes (ratchet 528)
      leak l072-order-ref-slot-rehash: 192 bytes (ratchet 176)
      leak runtime/batch-cmdline: 4096 bytes (ratchet 0)
      leak runtime/child-io: 5 bytes (ratchet 0)
      leak runtime/executable-path: 69 bytes (ratchet 0)
      leak runtime/interrupt: 26 bytes (ratchet 0)
      leak runtime/io-read-presize: 3145729 bytes (ratchet 0)
      leak runtime/path-relative-cases: 4241 bytes (ratchet 0)
      leak runtime/runtime-properties: 2097192 bytes (ratchet 0)
      leak runtime/stand-in: 248894 bytes (ratchet 0)
      leak runtime/stdin-waiters-threads: 27 bytes (ratchet 0)
      leak runtime/strbuf-grow: 112 bytes (ratchet 0)
      leak script-run-moved-panic: 198 bytes (ratchet 181)
      lower child-drop-cancel-parked: 60 bytes (ratchet 66)
      lower child-drop-evented: 120 bytes (ratchet 132)
      lower child-drop-kills: 177 bytes (ratchet 192)
      lower child-signaled: 4 bytes (ratchet 7)
      lower env-get: 394 bytes (ratchet 2735)
      lower ide-p3-cancel: 96 bytes (ratchet 111)
      lower io-stdin: 0 bytes (ratchet 4096)
      lower map-copy-allowed: 560 bytes (ratchet 752)
      lower memory-limit-env-over-baked_main: 152043520 bytes (ratchet 152043536)
      lower memory-set-limit-off: 152043520 bytes (ratchet 152043536)
      lower runtime/program: 345 bytes (ratchet 357)
      lower stdin-readline-then-readall: 5 bytes (ratchet 65547)

Reading: rows that wp1 sets and CI exceeds by 6–200 B are the known runner difference (decision 029). The eight `runtime/*` keys are new in kind: ratchet 0 on wp1, but 5 B to 3 MB on CI (`runtime/io-read-presize` 3,145,729 B, `runtime/runtime-properties` 2,097,192 B, `runtime/stand-in` 248,894 B). They are runtime C tests, not `run/` cases.
