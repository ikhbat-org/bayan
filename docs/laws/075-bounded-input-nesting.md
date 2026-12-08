---
id: L075
title: Input nested past the depth cap is rejected, not a stack overflow
status: proposed
release: unscheduled
sources: laws register review 2026-12-07; docs/memory-leaks.md
kind: guard
scope: src/lexer/lexer.byn, src/parser/, src/semantics/
---

## Statement
For every input that nests expressions, types, patterns, blocks or interpolations past a depth cap, the lexer, parser and checker exit 1 with a diagnostic instead of overflowing the stack, trapping or running out of memory. Input at or under the cap is not rejected for its depth. No depth cap is implemented yet in the lexer, parser or checker (`docs/memory-leaks.md` lists the recursion as open); the cap and its diagnostic code are chosen when this law is implemented.

## Counterexample looks like
A file holding `let x = ` followed by 200000 `(`, a `1` and 200000 `)`, where `bayan check` dies with SIGSEGV (exit 139) instead of exiting 1 with a diagnostic; the same for 200000 nested `[`, `{` blocks, `$"{` interpolations or `Box<` type arguments.
