section: Fixed

- Calls through `dyn ref` and interface methods now summarize all conforming implementations (plus default interface bodies) instead of falling back to assuming every argument is stored into every writable argument, and the fallback skips pairs whose source cannot borrow or whose target has no room for a borrow.
