section: Fixed

- Closed the remaining arena-escape use-after-free paths (Q1444): storing arena-allocated data through `dyn F` closures, non-mutating methods on structs/interfaces/generics holding writable views, cross-package `dyn ref` calls, `Callbacks.call` registrations (including pre-`.arm()`, branch/defer/catch/`ref`-param key overwrites), and spawned tasks sharing a provided arena or receiving a `Callbacks` key or a read-only `dyn ref` backed by a writable view.
- Guarded `t25FreesStorage` in region analysis against cyclic struct, union, and error types so invalid self-containing types emit `BYN2036` instead of overflowing the compiler stack.
