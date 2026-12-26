section: Fixed

- **Breaking:** while a task holds a writable view of a list, reading the list (`xs[0]`, `for x in xs`, `sum(xs)`) or giving the whole view to a second task is BYN3004; it compiled, and what was read depended on when the task ran. With a `.compute` child reading the list beside the writing task, it was a data race between two threads. The length can be read, and slices can still go to different tasks (Q1439).
