# Owner decisions pending (queued while away, from 2026-12-11 evening)

Each entry: the question in plain language, an example, the picks with their cost, Neon's view, and what runs meanwhile.
Nothing here blocks other work; the conservative option is in place or the item is parked.

## 1. C function pointers as `@cLayout` fields (Q1379)

**Question.** Should a `@cLayout` struct be able to hold a real C function pointer, so COM/UIA vtables can be written in
Bayān? Today a function-typed field is laid out as Bayān's `{fn, env}` pair, which is the wrong C layout; it is now
refused as BYN2890 (branch `fix/clayout-fn-field`, gating).

**Meanwhile.** BYN2890 refusal (conservative). Lawh's vtables keep their C shim.

**Picks.** Filled in after the Neon round (queued).

## 2. Lawh breaks (b)–(e): program state, `@cLayout` pointers, output at C `exit()`, try/catch

Design doc runs in ccc from `docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`; its options land here with
Neon's view once it is collected.
