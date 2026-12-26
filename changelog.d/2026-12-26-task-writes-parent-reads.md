section: Fixed

- **Breaking:** while a task holds a writable view of a list, reading the list (`xs[0]`, `for x in xs`, `sum(xs)`) or giving the whole view to a second task is BYN3004; it compiled, and was a data race under `scope(workers: .compute)`. The length can be read, and slices can still go to different tasks (Q1439).
