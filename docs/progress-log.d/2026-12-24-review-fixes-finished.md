# 2026-12-24: the two interrupted review patches, checked and covered

- `worker/lead-v0v8` (findings 3 to 6 of the memory review) and `worker/lead-z05l` (labels and prefix `try`) stopped at the usage limit. All 236 probe programs of both were rerun on the merged compiler under the ownership verifier, scribbling malloc and `leaks`: no crash or wrong read is left. Eleven regression cases were added.
- Left: small leaks through `?:`, `??` and `switch` expressions, a spread or map literal left halfway by a failing element, and a `Sender` still open when a panic ends the program.
