section: Fixed
- `Io.run` and `Io.start` are safe to use from several threads at once:
  - A program no longer inherits the pipes of a program that another thread is starting. `Io.run` could wait for output until that unrelated program ended.
  - Every program run with `timeout:` is now stopped when this process is interrupted. Two that started at the same moment could take the same entry, and one was forgotten.
  - Writing input to a program that does not read it can no longer end this process with `SIGPIPE` while another thread does the same.
