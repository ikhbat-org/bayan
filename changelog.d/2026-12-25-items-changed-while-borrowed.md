section: Fixed
- **Replacing an item while its storage is borrowed is refused through a view too (Q1436).** `let v = s[0].span`, then `s[0] = [7]`, `s[0].append(1)`, `fill(s)` or a lambda that stores into `s`, then `v[0]` read freed memory when `s` was a `Span` of lists; it is now BYN3004, also inside `for row in s`.
- **A method called on `this` that replaces a field or an item of it ends borrows of that field (Q1436).** `let v = items[0].span`, `put()`, `v[0]`, where `put` does `items[0] = [7]` or `items = []`, read freed memory; it is now BYN3004.
