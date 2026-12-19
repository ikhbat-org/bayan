section: Fixed
- Temporaries inside a `defer`, `defer failing` or `defer canceling` body are released at the end of their statement on every exit path; before, each one leaked (Q1414).
