section: Fixed

- Temporary owners viewed through `.bytes`, `.span`, or slicing (`[a..b]`) — including interpolations (`$"...".bytes`), fresh text or lists returned by function calls, and method receivers — are now released at the end of their statement (or enclosing block when bound to a non-escaping local) instead of leaking.
