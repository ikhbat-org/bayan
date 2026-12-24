section: Changed

- **Breaking:** a `move this` method can no longer be called on part of a value or on a borrowed one (`bag.items.finish()`, or a parameter that is not `move`): BYN2782, as `move` of the same place. Such code could read freed memory. Call it on a local variable that owns the value. The built-in `close`, `join`, `wait` and `unlock` still work on a field, tuple item or list element that can be written.
- The name `if let` or `while let` binds to a call's result now owns it, so it can be moved, closed or given to a `move this` method.
- `take()` works on an optional of any unique type, a struct that holds a `Sender` or a `List` too; it was refused for structs (BYN2788).
- Joining a task a second time through a list, a field or a loop variable panics ("join of a task that was already joined"); it read freed memory. `for t in tasks { t.join() }` works as before (runtime 38).
