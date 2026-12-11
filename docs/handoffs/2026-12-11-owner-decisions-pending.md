# Owner decisions pending (queued while away, from 2026-12-11 evening)
Status: open
Release: unscheduled (decisions only)
Sources: `docs/bayan-questions.md` (Q1379), `~/Developer/ikhbat.org/coordination.md` (Lawh breaks), `docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`

Each entry: the question in plain language, an example, the picks with their cost, Neon's view, and what runs meanwhile.
Nothing here blocks other work; the conservative option is in place or the item is parked.

## 1. C function pointers as `@cLayout` fields (Q1379)

**Question.** Should a `@cLayout` struct be able to hold a real C function pointer, so COM/UIA vtables can be written in
Bayān? Today a function-typed field is laid out as Bayān's `{fn, env}` pair, which is the wrong C layout; it is now
refused as BYN2890 (branch `fix/clayout-fn-field`, gating).

**Meanwhile.** BYN2890 refusal (conservative). Lawh's vtables keep their C shim.

**Picks.**

| Pick | Example | Cost |
|---|---|---|
| (a) same spelling means a C pointer inside `@cLayout` | `(c_void*) -> c_ulong addRef` as a field | one type, two layouts; copying the field into a local needs a hidden adapter; aliases and `&v.addRef` break |
| (b) a separate C function-pointer type | `cfn (c_void*) -> c_ulong addRef` | new type in the language; must settle calling conventions (`stdcall` on 32-bit Windows), NULL, and what plain `(A) -> R` in `extern` params becomes |
| (c) keep the refusal, vtables in a C shim | `@exportC("uia_add_ref") c_ulong addRef(c_void* self)`, table built in C | Bayān/C glue per COM interface; no language change |

**Neon (neon-think2, 2026-12-11):** (c) now, (b) when Lawh's Windows UI Automation backend starts or a second C
library with callback tables shows up; reject (a). Adds: the refusal must also catch function types reached through
`type` aliases, nested `@cLayout` structs, fixed arrays and optionals (checking on the branch).

**Your call:** confirm (c) now, and whether (b) goes on the roadmap for Lawh's Windows backend.

## 2. Lawh breaks (b)–(d): program state, `@cLayout` pointers, output at C `exit()`

(a) fixed on dev a8d3f425de; Lawh verified it on that build. (e) was disproved: Lawh's 1020 tests, try/catch
included, pass on 18105cdc84.

Design doc runs in ccc from `docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`; its options land here with
Neon's view once it is collected. Lawh (board, 2026-12-11): (b) or (c) blocks its P6 live-resize redraw, since a
`drawRect:` IMP gets only `self` and cannot reach the app's node tree; any one of a module-level mutable, a context
pointer a callback turns back into a Bayān value, or a closure-to-IMP trampoline unblocks it.
