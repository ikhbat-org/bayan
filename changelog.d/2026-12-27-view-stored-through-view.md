section: Fixed

- A function that stores a view through a writable `Span` (`void keep(Span<ReadOnlySpan<i64>> into, with ReadOnlySpan<i64> v) { into[0] = v }`), or into a `ref List<...>?` narrowed by `is not null`, is now known to its callers as storing it. A caller whose list would outlive the stored view's source, or that changes that source while the list is used, is refused (BYN3305, BYN3323). These programs compiled before and could read freed memory (Q1444).
- A lambda may no longer store its own `Span` parameter through a captured `Span` (BYN3305): write a loop in its place, or store a copy.
