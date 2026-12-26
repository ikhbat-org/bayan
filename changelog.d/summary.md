Bayān 0.5.9 closes memory-safety holes in views and borrows, and changes a few parts of the language that let mistakes through. Code that 0.5.8 accepted may need small edits.

### Highlights
- A value with a live writable view, a field that is replaced while something views it, and a task's views are now protected; code that read freed memory is refused.
- New in the standard library: much more of `Fs` (links, `info`, clone, extended attributes, safe rename and create) and Unicode text operations in `std.text`.
- Language: `try` is a prefix operator (`try f() + 1`), `e.name` names an error's case, `case not null let x` binds a present optional, `@discardable` on builder methods, and a required parameter without a particle is labeled by its own name.
- Tools: `bayan bundle --dev` builds a macOS app, and `bayan build --link-object` links object files.
- A list or map moves between tasks without copying its storage, and more temporaries are freed.

### Before you upgrade
Each item has a before and after example under "Moving from 0.5.8 to 0.5.9" in `site/content/whats-new.page`.
- `Time` is now `Instant` (`Instant.now()`); `Time` is kept for a time of day. (BYN2001)
- A plain function parameter is for the call only; take `dyn` to keep it. (BYN3227)
- A value with a live writable view cannot be read or viewed another way. (BYN3008)
- Changing what is viewed or borrowed is refused in more places: through writable views, methods, function values and tasks. (BYN3002, BYN3004, BYN3005, BYN3006)
- A view of a narrowed optional field borrows the field: setting it to `null` or appending to it while the view lives, or passing part of it to a method that may change it, is an error. (BYN3004, BYN3005)
- In a script, a top-level `defer` keeps what it reads borrowed to the end of the script. (BYN3004)
- While a task holds a writable slice of a list, a write elsewhere in the list is refused too: views are compared by field, not by range. (BYN3004)
- `move this` needs a value you own, and a closure cannot move a capture out. (BYN2782)
- After `this.finish()`, a `move this` method that uses `this` up, `this` cannot be read. (BYN2781)
- Closing a handle in a field, tuple item or list element of a `let` is an error; declare it with `var`. (BYN2104)
- `stop() catch { … }` on a `never … fails` call: the handler starts from the state before the call, the code after it is checked as reachable, and a handler that gives no value where one is needed is an error. (BYN2781, BYN2611, BYN2211, BYN2401)
- A struct whose state payload owns storage is unique (BYN2780); `switch move` on a copyable error value lends its payload (BYN2783).
- `case { } x` is now `case not null let x`; `bayan fix` rewrites it. (BYN1093)
- A comparison, `&&` or `||` after `catch` needs parentheses. (BYN1094)
- `Io.stdin.readAll()` and `readAllBytes()` return untrusted values. (BYN2786)
- A constant that does not fit its integer conversion is a compile error. (BYN2203)
- A struct of only `static` members is never constructed. (BYN2836)
- `expects` and `requires` must be pure. (BYN6008)
- Interface implementations keep the interface's labels (BYN2802); a parameter's name may not repeat another's particle (BYN5013).
- `bayan cc` refuses a `.byn` input; build it with `bayan build`, linking C objects with `--link-object`.
- Behavior: regex `\s` matches all Unicode spaces, `Fs.entries` marks Finder-hidden files as `hidden` on macOS, `bayan test --only` that would run nothing fails, a second `join` of a task panics, BYN5001 is now a warning on public members only, and there are new warnings for `through` on a value that does not end a range (BYN5108) and for parameter names such as `source` and `via` (BYN5110).

### Known limits
- Some values are still not freed: strings held in lists, maps and structs, some temporaries borrowed by a stored result, and a viewed `StrBuf` block.
- A write to an item of a list while a task reads that list is now BYN3004. Reading an item while a task writes the list through a writable view, and two tasks with writable views of the same items, are still accepted, as in 0.5.8.
- The full list is "Known holes" in `docs/bayan-guarantees.md`.
