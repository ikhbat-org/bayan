section: Fixed

- The borrow check now follows what the payload of an error borrows, as it does for a `union`. A program could build text under `provide allocator: arena`, keep it in an error and read it after the arena was freed; 0.5.8 accepts that. Refused now:
  - storing such an error in something that outlives the arena, directly, in a called function, through a function value or from a `catch` (BYN3305);
  - failing with it, passing it on with `try`, or returning it in a `Result`, out of the arena's block (BYN3306). That includes `try Io.run(…)` in the block, since `IoError.signaled` holds the child's output. `defer failing (e)` that stores `e` is checked too.
- An error that borrows nothing from the arena may leave it: a literal, a number, a case without a payload, or text copied with `.copy(to: outer)`. The error of a function value or an `extern` function counts as borrowing any argument it could hold, since its body is not known; call the function by its name, or catch the error and fail with a new one.
