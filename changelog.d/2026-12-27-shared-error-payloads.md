section: Fixed

- An error whose payload owns storage (`held(List<i64> items)`) is freed only when no other place can hold it. A function
  that returned or failed with an error it was lent, such as `Bad pass(Bad e) => e`, `fail this.e` or a `Result` made from
  a parameter, handed its caller a second name for the same storage; the caller freed it, and the first name then read
  freed memory or freed it again. 0.5.8 has the bug too. Such an error now stays allocated instead.
- An error held in a local that is only passed to functions that read it is freed at the end of its block; it leaked.
- On Linux, `scripts/hardening/sanitize.sh --leak-shapes` fails when the C compiler cannot build and run an AddressSanitizer
  program. It printed `skipped` and passed, so the release gate could pass with nothing checked.
- `Fs.entries` on macOS checks each record a file system returns before reading it, and reports an error for one that does
  not hold what it says it does.
