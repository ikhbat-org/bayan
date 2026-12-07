---
id: L073
title: A public function performing an effect declares it
status: proposed
kind: property
scope: src/semantics/effects.byn
---

## Statement
For every built-in effect E (`alloc`, `fs`, `process`, `net`, `clock`, `console`, `env`, `suspend`), any public function that performs E directly, through a private helper, or through an indirect or interface call, and does not declare `uses E`, fails to compile with BYN6002; the same function with `uses E` compiles. A function whose operations are all pure needs no `uses` clause.

## Counterexample looks like
A public function `fun stamp(): string { return helper() }` where the private `helper` calls `Env.get("HOME")`, accepted without `uses env`; or the same function reaching `Uptime.now()` through an interface call and accepted without `uses clock`; or a pure function using only arithmetic rejected with BYN6002.
