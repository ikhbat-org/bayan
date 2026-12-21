## 2026-12-21: progress test on macOS

CI 50761637508 osx other parts failed one test block: `BAYAN_TEST_PROGRESS=1 makes a --jobs 2 run say its run ...`. The golden progress monitor writes to `/proc/$PPID/fd/2` (Linux only, by design since f8eb7e3c8c), so macOS prints nothing; the run-start assertion is now Linux-only.
