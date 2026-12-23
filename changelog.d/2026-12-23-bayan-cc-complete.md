section: Added

- `bayan build --link-object <file>` links an object file or static library, such as the Objective-C glue `bayan cc -c glue.m -o glue.o` makes. `bayan cc` takes `--cpu baseline|native` as `bayan build` does and shares its zig cache, so `bayan clean --cache` covers both. When no C compiler can build for a target, `build`, `run`, `test`, `dist` and `cc` all report BYN4004, which says what is missing and how to fix it (before: an uncoded `bayan:` line).
