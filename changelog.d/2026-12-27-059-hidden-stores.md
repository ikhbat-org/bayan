section: Fixed

- The borrow check now sees these stores, which compiled and could read freed memory. What is stored must live as long as where it is kept (BYN3305), and may not change while it is used (BYN3323):
  - through a writable `dyn ref` or a function value held in a tuple, a list, an optional or a local;
  - by a type's own body for an interface method that has a default body, called through `dyn ref`, a type parameter or another default body;
  - of an item copied out of a list of views (`let x = mid[0]`, `for s in spans`), which still views what the item views;
  - through the result of a call (`same(into)[0] = v`) when several parameters may be the target;
  - of text a function or method builds while its caller has `provide allocator: arena` in force, into what the caller passed by `ref`, as `ref this`, as a writable `Span` or as `dyn ref`;
  - of text a function value builds under such a `provide`: a function used as a value or a lambda that stores it in its own parameter (`apply(ref xs, with: fill)`), and one that returns it to a function that stores it (`put(ref xs, with: () => $"…")`). A parameter's type need not say `uses alloc`, so any function or lambda of the program with the same parameter types that allocates counts.
- A lambda that stores the text it is passed, or text it builds, through what it captured (`(v) => { s[0] = v }`) is still allowed, but a call of a function value that may be that lambda now counts as storing it: passing it text of an arena or a buffer that ends sooner is refused (BYN3305). Any function value with the same parameter types counts, so a function may be refused because of a lambda elsewhere in the program; store `v.copy()` in the lambda.
- A function that stores a view of one `ref` parameter in another can no longer be used as a function value (BYN3305), nor can a lambda do so: its type does not tell the callers.
- `unsafe because` does not turn off the check on what a callee allocates and stores under a `provide` written there (Q1445). To keep what a function builds under an arena, let it return the text and store a copy made outside the `provide`.
- `for (_, v) in counts() { … }` releases the storage of the map the call returned; it leaked. Text built for its keys still does (`docs/bayan-guarantees.md`).
