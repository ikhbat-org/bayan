section: Fixed
- `spawn` of a method, constructor, built-in or function value is now error BYN6026 instead of a compiler panic; write a module-level function that makes the call and spawn that. A `spawn` in a lambda body without its own `scope` is BYN6009.
