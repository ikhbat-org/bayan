section: Fixed

- A postfix `if`/`unless` condition now follows execution order in borrow-liveness checking: a borrow used in the condition is no longer treated as used after a modification in the guarded statement (`s.b = null if p.value.path != now`), unless an enclosing loop can re-enter the condition; conversely, a borrow used in the guarded statement after a modification in its postfix condition is still rejected (BYN3323).
