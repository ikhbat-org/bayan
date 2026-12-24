section: Fixed
- **A `switch` on a new value with a `not null let x` arm released nothing when a guard failed or another arm ran.** `switch find(n) { case not null let xs when xs.length > 5: … default: … }` leaked the list. A `switch` expression with a plain result (a number, `bool`, enum) now also releases a new subject such an arm owns.
