section: Fixed

- A task may borrow the first local of a script: `let List<i64> xs = [1, 2, 3]`, then `spawn size(xs.span)` in a top-level `scope`, was BYN3002, though the same code in `main` compiled.
- A top-level `defer` runs after the script's last statement, and the borrow check now knows it: changing a list that a `defer` before it reads through a view is BYN3004, as in `main`. It compiled, and could read freed memory.
