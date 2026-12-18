section: Fixed
- A capturing lambda passed to a `ref this` method's plain function-typed parameter (a nested builder, `ui.column(by: (ref u) => u.text(name))`) is no longer BYN3002: its environment is lent for the call only. What its captures borrow, a function-typed `out` argument and `dyn` parameters are still checked (Q367).
