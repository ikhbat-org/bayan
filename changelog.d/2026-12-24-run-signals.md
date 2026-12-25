section: Fixed
- `Io.run` and interrupts:
  - A program started by `Io.run` on a worker thread can be ended by a signal. It started with every signal blocked, so a passed `timeout:` ended it only after the two seconds of grace, and `kill` had no effect.
  - When Ctrl-C ends a program while its threads start others with a `timeout:`, none of those is left running.
  - A file that `Io.read` or `Io.write` has open is no longer given to a program started meanwhile by another thread.
  - A program started without a standard input or output gives its own children working ones.
  - Up to 256 programs with a `timeout:` may run at once (was 8).
