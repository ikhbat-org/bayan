section: Fixed
- An implementation whose parameter labels differ from the interface's is BYN2802. It crashed the compiler, or swapped arguments silently. The object's own name may still differ.
- A parameter's name may not repeat another parameter's particle (BYN5013), and a type argument `bool` no longer turns a parameter into a flag.
- When a later argument, element or field fails with `try`, the values already made in that expression are released.
- The help for `try` before a `switch`, and for `catch` after a chain, no longer suggests code that does not compile.
