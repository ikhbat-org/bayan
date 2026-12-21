## 2026-12-21: Windows golden pool inside a test block

After the Windows exit-status fix, windows-known-failures dropped from 31 new failures to 2 (CI 50761637508). One was the Linux-only progress line (prog-linux). The other, `--jobs 1 and --jobs 4 print the same report ...`, calls `goldenTest(jobs: 4)` in process: a test block runs on the simulated scheduler, where `Io.start` refuses to start a child, and the Windows golden pool (Q1411 b) starts its workers with `Io.start`. The test now wraps that call in `provide io: Io.Evented(workers: 1)`. Neon found the cause.
