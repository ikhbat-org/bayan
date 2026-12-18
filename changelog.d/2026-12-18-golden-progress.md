section: Changed
- `bayan test --jobs N` reports live progress on stderr when `BAYAN_TEST_PROGRESS=1` (set by `scripts/test.sh` and `scripts/hosts/in-clone.sh`): `golden: prebuild start, N programs, J jobs`, `prebuild i/N` and `i/N done, F failed` every 60 s (the latter also every 500 cases), `run start`, and `golden: FAIL <case>` as each failure happens; stdout and the summary are unchanged.
