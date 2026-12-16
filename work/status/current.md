# Current

- **T29 — Release 0.5.4** (`work/tasklist.md`): PR #20 open; the run-c hash for `run/for-paren-type` is pushed (b60b4f4185). CI run 49042442964 is queued; the ddc job failed on a TLS error installing .NET, rerun once the run completes. Then the owner merges and tags v0.5.4.
- **T30 — Memory safeguards**: (4) AGENTS rule on dev 5773c0e796. (1) the ceiling (plan 033) is being built by a writer on wp1 in `C:\home\code\ikhbat.org\bayan-ceiling`, pushing `feat/memory-ceiling`. (3) plan 034 (string frees, 0.5.5) being drafted. (2) CI leak check after (1).
- Lawh measured (2026-12-13, 4 GB docker cap on wp1): a string rebuilt 20,000 times to 100 KB peaks at 2.03 GB in 0.5.3, as a local and as a field. That is Q31, fixed for locals by T30 (3).
