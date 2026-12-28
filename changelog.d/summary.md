Bayān 0.5.9 closes memory-safety holes in views and borrows, and changes a few parts of the language that let mistakes through. Code that 0.5.8 accepted may need small edits.

### Highlights
- A value with a live writable view, a field that is replaced while something views it, and a task's views are now protected; code that read freed memory is refused.
- New in the standard library: much more of `Fs` (links, `info`, clone, extended attributes, safe rename and create) and Unicode text operations in `std.text`.
- Language: `try` is a prefix operator (`try f() + 1`), `e.name` names an error's case, `case not null let x` binds a present optional, `@discardable` on builder methods, and a required parameter without a particle is labeled by its own name.
- Tools: `bayan bundle --dev` builds a macOS app, and `bayan build --link-object` links object files.
- A list or map moves between tasks without copying its storage, and more temporaries are freed. The borrow checker rechecks functions only when a dependency changes.

### Before you upgrade
"Moving from 0.5.8 to 0.5.9" in `site/content/whats-new.page` has before and after examples.
- Every diagnostic code has a new number. Scripts, CI checks and `@allow(BYN…)` that name a code need the new one; `bayan explain <old code>` gives it. Replace all numbers in one pass, since many old numbers now name another diagnostic.
- `Time` is now `Instant` (`Instant.now()`); `Time` is kept for a time of day. (BYN2001)
- A plain function parameter is for the call only; take `dyn` to keep it. (BYN3318)
- A value with a live writable view cannot be read or viewed another way. (BYN3327)
- Changing what is viewed or borrowed is refused in more places: through writable views, methods, function values and tasks. (BYN3305, BYN3323, BYN3326, BYN3324)
- A method on `this` cannot take `ref` to a field of `this` (`fill(to: ref other)`): take the value out, pass the local and put it back (`var x = other.take()` … `other = move x`). (BYN3326)
- A list cannot be replaced inside a `for` loop over it, even when the loop returns on the next line: record a flag or the index, and replace it after the loop. (BYN3323)
- A view of a narrowed optional field borrows the field: setting it to `null` or appending to it while the view lives, or passing part of it to a method that may change it, is an error. (BYN3323, BYN3326)
- An error payload that borrows from an arena cannot be stored past it, failed with, passed on by `try` or returned in a `Result` out of its block, also from a spawned call or a partial `catch`; some programs need `.copy(to: …)`. (BYN3305, BYN3306)
- More stores are checked: through writable views, `dyn ref` and function values, including under `provide allocator:`. Some correct programs are refused too. (BYN3305, BYN3323, BYN3327)
- A task that holds `this`, a field or a map entry of it keeps that storage; a view returned by a method on `this` keeps the field borrowed. (BYN3323, BYN3324, BYN6214)
- In a script, a top-level `defer` keeps what it reads borrowed to the end of the script. (BYN3323)
- While a task holds a writable slice of a list, a write elsewhere in the list is refused too: views are compared by field, not by range. (BYN3323)
- `move this` needs a value you own, and a closure cannot move a capture out. (BYN3204)
- After `this.finish()`, a `move this` method that uses `this` up, `this` cannot be read. (BYN3203)
- Calling `close`, `wait` or `unlock` on a handle in a field, tuple item or list element of a `let` is an error; declare it with `var`. (BYN3100)
- `stop() catch { … }` on a `never … fails` call: the handler starts from the state before the call, the code after it is checked as reachable, and a handler that gives no value where one is needed is an error. (BYN3203, BYN4403, BYN2325, BYN4003)
- A struct whose state payload owns storage is unique (BYN3223); `switch move` on a copyable error value lends its payload (BYN3325).
- `case { } x` is now `case not null let x`; `bayan fix` rewrites it. (BYN1844)
- A comparison, `&&` or `||` after `catch` needs parentheses. (BYN1304)
- `Io.stdin.readAll()` and `readAllBytes()` return untrusted values. (BYN8103)
- A constant that does not fit its integer conversion is a compile error. (BYN2313)
- A struct of only `static` members is never constructed. (BYN2208)
- `expects` and `requires` must be pure. (BYN7203)
- Interface implementations keep the interface's labels (BYN2715); a parameter's name may not repeat another's particle (BYN5102).
- `bayan cc` refuses a `.byn` input; build it with `bayan build`, linking C objects with `--link-object`.
- Behavior: regex `\s` matches all Unicode spaces, `Fs.entries` marks Finder-hidden files as `hidden` on macOS, `bayan test --only` that would run nothing fails, a second `join` of a task panics, BYN5905 is now a warning on public members only, and there are new warnings for `through` on a value that does not end a range (BYN5931) and for parameter names such as `source` and `via` (BYN5932).

### Known limits
- Some values are still not freed: strings held in lists, maps and structs, some temporaries borrowed by a stored result, and a viewed `StrBuf` block.
- A write to an item of a list while a task reads that list is now BYN3323. Reading an item while a task writes the list through a writable view, and two tasks with writable views of the same items, are still accepted, as in 0.5.8. So is a `.compute` child in a nested scope, or in a function a sibling task calls, reading a list that a task writes through a writable view.
- Releasing a deeply nested value through an `Owned<dyn I>`, a `Result` or an error payload can still overflow the stack.
- The full list is "Known holes" in `docs/bayan-guarantees.md`.
