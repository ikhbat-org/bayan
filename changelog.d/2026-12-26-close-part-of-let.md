section: Changed

- **Breaking:** `close`, `wait` and `unlock` on a field, tuple item or list element (`link.sender.close()`) need a place that can be written: through a `let` or a plain `move` parameter it is BYN2104, as other changes of it are. Declare the variable with `var`. Closing a whole `let` still works (Q1435).
