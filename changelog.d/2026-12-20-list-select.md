section: Added
- `List<T>.select<U>((T) -> U) -> List<U>` maps elements to a new list (unreserving `select`, inheriting the closure's effects including `suspend`), and `list.map(…)` reports BYN2230 with a machine-applicable fix to `select`.
