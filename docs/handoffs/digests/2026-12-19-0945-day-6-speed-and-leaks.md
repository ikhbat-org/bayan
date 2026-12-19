# Digest 6: build and test speed, leak fixes, landing queue (12-19, 09:45)

Status: open (owner digest, 2026-12-19)
Release: 0.5.8
Sources: the worker ids, commits and docs named below

## Results
| Item | Result | State |
|---|---|---|
| `--split-c` phase 1 (lead-api-3ivg) | one-module rebuild of `src/driver`: 77.0 s → **13.0 s**; cold 84.7 → 71.6 s; binary 39.2 → 27.9 MB | default build byte-identical (8,632 golden, 0 failed); test blocks on wlt1; queued (22) |
| Golden case claiming (lead-api-y2mk, Q1411 d) | 836 `run/` cases at `--jobs 8`: 35.7 s → 25.7–30.7 s | golden 10,126/0, suite passed; queued (21) |
| `Result` leaks (lead-api-e37e) | `Result` payload 65.5 MB → 0; error values 16.4 MB → 0 (LSan) | golden running (lead-api-dpuy) |
| `StrBuf` leak (65.5 MB) | `finish()` hands its buffer over; the end of the block frees it; runtime version 33 | written, being built and tested |
| Drop table (lead-api-os5s) | handles in structs, lists, maps and optionals are released | landing (18), golden 11,051/16,483, 0 failed |
| `bayan cc` phase A | Neon: fix first (zig-only cross-compile case, `--target=` form, error-path cases) | worker fixing |
| Fiber test runner (Q1411) | no-go on POSIX (pools already parallel); Windows-only pool in 0.5.9 | answered, explainer `docs/handoffs/2026-12-19-test-runner-windows-vs-posix.md` |
| ASan probe in `sanitize.sh --leak-shapes` | on WSL kernel 6.18 it looped and wrote 17.6 GB; now runs under `setarch -R` with caps | 48622567c9 (dev) |

## Hosts
- wlt1 is now in use: idle, 16 cores, 22 GB of RAM and 925 GB of disk; cc is zig. It takes measurements and worker golden runs.
- bt01 has only 15 GB of RAM. Three parallel jobs ran it out of memory, which killed one golden run and the timing runs.
  It is now held to two jobs.

## Waiting on the owner
- Q1412-to-be: the result cache (skip cases that passed with the same compiler hash and inputs). Not started.
- Earlier: Q1404/Q1405, Q1408–Q1410, plain params A/B, glibc 2.28, Q1398, Fil-C, BYN2780.

## Spend
About $91 of the $120.
