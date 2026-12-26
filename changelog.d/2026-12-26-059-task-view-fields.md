section: Fixed

- A task that views one field (`spawn sum(h.xs.span)`) leaves the other fields of the struct free: `h.ys = [2]` and `h.ys.append(3)` were BYN3004.
- Storing into a list or array that a task views (`h.xs[0] = 4`, `h.names[0] = "b"`, `bump(ref h.xs[0])`, a method that does so, or a writable view of it) is BYN3004, as it was when the task was given the struct. It compiled, and was a data race under `scope(workers: .compute)`.
- A new list or map passed straight to a task (`spawn rows([[1]])`) is freed when the `scope` ends; it leaked. One passed in a loop inside the `scope` still leaks.
