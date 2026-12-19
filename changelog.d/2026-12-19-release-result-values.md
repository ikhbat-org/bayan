section: Fixed
- `Result` values and their error payloads are released (release 0.5.8, spec 036 R1, R3): a `Result` local, call result or error value holding a `List`, `Map` or owned text frees it when its block ends; `run/leak-shape-result` and `run/leak-shape-error-value` leak 0 bytes under LeakSanitizer (65.5 MB and 16.4 MB before).
