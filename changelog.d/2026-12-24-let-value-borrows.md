section: Fixed
- Memory safety, found by an adversarial review:
  - A view of a value that `if let` or `while let` binds from a call (`if let a = make() { kept = a.span }`) can no longer be kept past the block, where it read freed memory: BYN3002. The same holds for giving such a value, or an item of a new list in a `for` loop, to a task that outlives the block.
  - `f() catch own` and `f() ?? own` read in place (`(f() catch own).length`) no longer free `own`; the value the call returned is still released.
  - `if let a = c ? make() : null` no longer leaks the list.
