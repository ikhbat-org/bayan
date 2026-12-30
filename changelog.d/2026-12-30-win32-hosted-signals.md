section: Added

Implemented Windows `Io.Hosted` (Q1403) with a helper thread watching the owning worker's IOCP and re-posting non-control packets for `Io.turn()`, and Windows `Signals.open` (Q1406) mapping console control events (`CTRL_C`/`CTRL_BREAK` to `.interrupt`, `CTRL_CLOSE`/`CTRL_LOGOFF`/`CTRL_SHUTDOWN` to `.terminate`) into a bounded ring buffer with IOCP wakeups.
