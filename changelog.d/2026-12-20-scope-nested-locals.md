section: Fixed
- Owning locals of blocks nested inside a `scope` body (and places assigned over inside a `scope` body) are now released at their block exit on every path instead of leaking (plan 058 task 5).
