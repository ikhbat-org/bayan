section: Changed

- **Breaking:** the built-in moment type is `Instant` (`Instant.now()`, `Instant.fromNanos(n)`); `Time` is gone, with no alias, and is kept for a time of day. Code that still says `Time` gets an error whose help names `Instant` (decision 035).
- **Breaking:** a plain function parameter is for the call only. Storing it, returning it inside a value or capturing it in a stored closure is the new error BYN3227, where it happens. To keep a function, take `dyn (A -> B)` (decision 035). In return, a `dyn` closure can now be passed as a plain function to any Bayān function, and a lambda held in a local can be passed to a builder inside a loop.
