# 2026-12-24: the two interrupted review patches, checked and covered

- `worker/lead-v0v8` (findings 3 to 6 of the memory review) and `worker/lead-z05l` (labels and prefix `try`) stopped at the usage limit. All 236 probe programs of both were rerun on the merged compiler under the ownership verifier, scribbling malloc and `leaks`: no crash or wrong read is left. Eleven regression cases were added.
- Left: small leaks through `?:`, `??` and `switch` expressions, a spread or map literal left halfway by a failing element, and a `Sender` still open when a panic ends the program.
- `byn_own_table` has a lock: `run/ownership-across-workers` in debug mode failed 16 of 30 runs before it, 0 of 30 after.
- Q1084 closed, checked on Windows with a junction.
- Help texts found wrong by the documentation audits are corrected. Left as they are: BYN1052 (`where`) and BYN8001 on `@allow` (both as the spec says), BYN5001 on `doubled`, BYN5105 when two names shorten to one, BYN6005 naming `main$lambda1`, BYN2743, and the `alreadyExists` text (in 1,640 frozen files).
- `wasm32` does not build and did not in 0.5.8; the spec (§1) has it outside 0.5.
