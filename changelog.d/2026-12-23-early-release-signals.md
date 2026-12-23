section: Fixed

- A value holding a `File` that a call reads from a place (`pick(docs[0].holder, at: docs[0].index)`, a map entry, or a local wrapped into an optional parameter) is no longer released when the statement ends. It was freed twice, so the program read garbage or crashed. A fresh value wrapped into an optional parameter was also released twice.
- On macOS, `Io.start(…, directory:)` on a compute worker no longer blocks the signals of the whole process: `wait()` sees the child exit, and SIGTERM, SIGINT and SIGHUP work again.
- Spec §13.7 and §13.8 now say what the runtime does on POSIX: dropping a running `Child`, or an abort, kills the child alone, not the processes it started.
