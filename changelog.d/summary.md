Bayān 0.5.9 closes memory-safety holes in views and borrows, and changes a few parts of the language that let mistakes through. Code that 0.5.8 accepted may need small edits.

### Highlights
- A value with a live writable view, a field that is replaced while something views it, and a task's views are now protected; code that read freed memory is refused.
- New in the standard library: much more of `Fs` (links, `info`, clone, extended attributes, safe rename and create) and Unicode text operations in `std.text`.
- A list or map moves between tasks without copying its storage, and more temporaries are freed.

### Before you upgrade
Each item has a before and after example under "Moving from 0.5.8 to 0.5.9" in `site/content/whats-new.page`.
- `Time` is now `Instant` (`Instant.now()`); `Time` is kept for a time of day. (BYN2001)
- A plain function parameter is for the call only; take `dyn` to keep it. (BYN3227)
- A value with a live writable view cannot be read or viewed another way. (BYN3008)
- Changing what is viewed or borrowed is refused in more places: through writable views, methods, function values and tasks. (BYN3002, BYN3004, BYN3005, BYN3006)
- `move this` needs a value you own, and a closure cannot move a capture out. (BYN2782)
- A struct whose state payload owns storage is unique (BYN2780); `switch move` on a copyable error value lends its payload (BYN2783).
- `case { } x` is now `case not null let x`; `bayan fix` rewrites it. (BYN1093)
- A comparison, `&&` or `||` after `catch` needs parentheses. (BYN1094)
- `Io.stdin.readAll()` and `readAllBytes()` return untrusted values. (BYN2786)
- A constant that does not fit its integer conversion is a compile error. (BYN2203)
- A struct of only `static` members is never constructed. (BYN2836)
- `expects` and `requires` must be pure. (BYN6008)
- Interface implementations keep the interface's labels (BYN2802); a parameter's name may not repeat another's particle (BYN5013).
- `bayan cc` refuses a `.byn` input; build it with `bayan build`, linking C objects with `--link-object`.
- Behavior: regex `\s` matches all Unicode spaces, `Fs.entries` marks Finder-hidden files as `hidden` on macOS, `bayan test --only` that would run nothing fails, and a second `join` of a task panics.

### Known limits
- Some values are still not freed: strings held in lists, maps and structs, some temporaries borrowed by a stored result, and a viewed `StrBuf` block.
- A write to an item of a list while a task reads that list is now BYN3004. Reading an item while a task writes the list through a writable view, and two tasks with writable views of the same items, are still accepted, as in 0.5.8.
- The full list is "Known holes" in `docs/bayan-guarantees.md`.
