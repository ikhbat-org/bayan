section: Fixed
- Memory safety, found by an adversarial review:
  - A closure can no longer move a captured value out (BYN2782): a second call found it gone, or freed it again. Declare it `var` and use `take()`.
  - A struct whose state payload owns storage (`opened(List<i64> buf)`) is unique, like a struct with such a field: copying it freed the list twice. Its payload is now released, and changing the state while a view of the payload is in use is BYN3004.
  - `switch move` on a copyable error value binds views of its payload, which cannot be moved (BYN2783).
  - A `Sender`, lock guard or child process used after it was closed, unlocked or waited for panics with a clear message; it crashed before.
