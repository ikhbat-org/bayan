---
id: L073
title: A public function performing an effect declares it
status: proposed
release: unscheduled
sources: laws register review 2026-12-07; BYN6002
kind: property
scope: src/semantics/effects.byn
---

## Statement
For every built-in effect E (`alloc`, `suspend`, `net`, `fs`, `clock`, `random`, `env`, `process`, `console`), any public function that performs E directly, through a private helper, or through an indirect or interface call, and does not declare `uses E`, fails to compile with BYN6002; the same function with `uses E` compiles. A function whose operations are all pure needs no `uses` clause.

## Counterexample looks like
A public function reaching an effect through a private helper, accepted without `uses env`:

```bayan
string helper() => Env.get("HOME") ?? ""

public string stamp() {
    return helper()
}
```

or the same shape reaching `Uptime.now()` through an interface call and accepted without `uses clock`, or `Io.randomU64()` accepted without `uses random`; or a pure function using only arithmetic rejected with BYN6002.
