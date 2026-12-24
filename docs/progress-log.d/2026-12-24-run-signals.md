# 2026-12-24: `Io.run` on workers and interrupts

- Found by an adversarial review of the `Io.run` thread fixes; each defect was reproduced on the old runtime with `runtime/tests/io-run-threads.c`.
- `byn_io_run_impl` gives every child an empty mask (§13.11). `byn_dying` stops new listed starts once the interrupt handler runs, and the handler waits for the starts in flight, so its scan of `byn_groups` is complete; an entry is removed by slot, once.
- `byn_io_open` opens close-on-exec, `byn_pipe` keeps its ends above 2, the `Io.Hosted` helper thread blocks signals as workers do, and `byn_sigrecv_close` waits for a handler that still holds the receiver.
- Left open: on Windows both starts pass every inheritable handle, with no handle list. Only a C host with several threads can meet it, since Bayān has no Windows workers yet.
