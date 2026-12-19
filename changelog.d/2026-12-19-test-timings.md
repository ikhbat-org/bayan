section: Added
- `BAYAN_TEST_TIMINGS=<file>` makes a golden run of `bayan test` write one TSV line per case: case, bayan ms, C-compile ms, link ms, run ms, cache hit (y/n/-), total ms, phase (prebuild/run). Under it a program's C is compiled and linked in two calls so they are timed apart; unset, nothing changes.
