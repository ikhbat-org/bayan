section: Changed

- `bayan cc` refuses a `.byn` input and says to build it with `bayan build`, linking C objects with `--link-object` (before: the C compiler's own error).
