section: Changed
- Golden test hosts: the clones of a host now share one program cache, `~/code/.hosts/bayan-cache` (`BAYAN_SHARED_CACHE`: the golden-programs and the `BAYAN_CACHE` their builds use); `scripts/hosts/run.sh --no-shared-cache` opts out. The 3-day age sweep still bounds it. `BAYAN_GOLDEN_PROGRAM_BUILD` overrides the flags after `build` of a golden program (default `--mode fast`).
