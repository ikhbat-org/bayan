section: Fixed

- A view of a narrowed `T?` borrows the optional: in `if o.xs is not null { let t = spawn sum(o.xs.span) … }`, `o.xs = null` before the task ends is BYN3004, and so is appending to a narrowed list while a local views it. Both compiled and could read freed memory.
- Passing part of a narrowed field to a method that may change it (`table.serve(table.guest.name)`) is BYN3005, as it is for a field that is not optional: copy the value into a local first. It compiled, and could read freed memory.
- A task given a `let` that holds a view of one field (`let s = h.data.span`) leaves the other fields of `h` free, as `spawn sum(h.data.span)` does.
