section: Fixed
- `switch move` subjects whose arms bind an owning part through an `and` pattern, a property getter, or an error pattern now release the rest of the subject temporary at arm exit instead of leaking it (plan 058 task 5).
