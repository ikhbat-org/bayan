section: Fixed
- Memory safety, a name that views a field while the field is replaced:
  - `if let ns = names { reset(); ns[0] }`, where `reset()` replaces the field `names`, read freed memory. It is now BYN3004, as are the same mistake in `while let`, a `switch` arm, `not null let`, a loop, a view or a closure, through a nested field, a list or map item or an `Owned`, and when a free function, a function value or a writable `dyn ref` makes the change. Use the name before the call, copy it, or `take()` the field. A call that changes only other fields stays legal.
  - One call can no longer take such a name, or a method receiver inside a struct, beside the struct by `ref` when the callee replaces the field (`t.cells.replaceIn(t: ref t)`): BYN3005.
