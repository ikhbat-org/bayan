section: Fixed

- The failing path of `try` or `catch` on a call of a `never … fails` function starts from the state before the call. `i64 f() { stop() catch {} }` compiled and returned garbage; it is an error now. A value moved before the call is moved in the handler and in a `defer failing` (BYN2781), a null check is not proven by such a call, and code after `stop() catch {}` is no longer reported as unreachable (Q1287).
