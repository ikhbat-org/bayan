## 2026-12-19 — shared golden-program cache across host clones


`goldenProgramsRoot` and `goldenSharedCache` (src/driver/goldenprograms.byn) put the built golden programs and their build cache under `$BAYAN_SHARED_CACHE`; scripts/hosts/in-clone.sh sets it to `~/code/.hosts/bayan-cache` for every clone of a host (entries are content-addressed and renamed whole into place, so concurrent clones are safe). `--no-shared-cache` opts out. Program build mode is unchanged (`--mode fast`); scripts/hosts/speed-probe.sh times the alternatives (`BAYAN_GOLDEN_PROGRAM_BUILD`).
