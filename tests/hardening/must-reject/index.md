# Must-reject index: safety rules and the diag goldens that cover them
Status: in progress (step 8a: index of existing cases; new cases come in later steps)
Release: unscheduled
Sources: docs/handoffs/2026-11-27-hardening.md §H7; docs/plans/2026-11-27-020-hardening.md Order row 8; tests/cases/diag; docs/bayan-spec.md

Each list line is `- diag/<case>: <code>[, <code>]`; the code is one the case's expected output shows. `scripts/hardening/must-reject-index.sh` checks every line. Lists name a sample of the large groups, not every case: `grep -l <code> tests/cases/diag/*.diag` finds the rest. A gap is a sub-case the spec states that no listed case shows.

## Regions and borrows

Spec: `docs/bayan-spec.md` §9.4 (rules 1-8), §3.16 (lambda capture). Codes: BYN3303, BYN3305, BYN3306, BYN3304.

- diag/borrow-field: BYN3303
- diag/borrow-own-field-mutated: BYN3303
- diag/borrow-state-payload: BYN3303
- diag/borrow-escapes-region: BYN3305
- diag/lambda-escapes-region: BYN3305
- diag/owned-escapes-arena: BYN3305
- diag/union-borrow-escapes-region: BYN3305
- diag/map-key-string-part: BYN3305
- diag/region-provide-declared: BYN3305
- diag/region-combo-all-three: BYN3305
- diag/borrow-returned: BYN3306
- diag/dyn-ref-returned-local: BYN3306
- diag/region-copy-list: BYN3306
- diag/region-copy-span: BYN3306
- diag/region-fixpoint-chain: BYN3306
- diag/region-transfer-out-return: BYN3306
- diag/union-borrow-payload: BYN3304

### Gaps

- Borrow passed to a fiber outliving the referent, BYN6213: no case (spec §9.4 rule 8, second sub-bullet; fibers are not in 0.x, §13).

## `ref` and `out` escape

Spec: `docs/bayan-spec.md` §9.4 rules 3 and 8, §10 (parameters). Codes: BYN3305.

- diag/ref-out-escape-ref: BYN3305
- diag/ref-out-escape-out: BYN3305
- diag/ref-out-escape-out-field: BYN3305
- diag/ref-out-escape-ref-element: BYN3305
- diag/ref-out-escape-list-append: BYN3305
- diag/ref-out-escape-map-slot: BYN3305
- diag/ref-out-escape-ref-this-field: BYN3305
- diag/ref-out-escape-local-alias: BYN3305
- diag/ref-out-escape-two-levels: BYN3305
- diag/ref-out-escape-call-result: BYN3305
- diag/ref-out-return-one: BYN3305
- diag/ref-out-return-through-local: BYN3305
- diag/ref-this-store-through-later-method: BYN3305

### Gaps

- none found (spec §9.4 rule 3 is exercised through ref, out, `ref this`, collections, aliases, calls and recursion; the `ref`/`out` rules have no separate spec sentence beyond §9.4).

## `unique` and `move`

Spec: `docs/bayan-spec.md` §3.11, §9.3. Codes: BYN3223, BYN3203, BYN3204, BYN3224, BYN3205, BYN3213, BYN3214, BYN3215, BYN3225, BYN4606.

- diag/unique-implicit-copy: BYN3223
- diag/unique-param-store: BYN3223
- diag/unique-struct-containment: BYN3223
- diag/with-unique-copy: BYN3223
- diag/lambda-capture-unique: BYN3223
- diag/map-copy: BYN3223
- diag/unique-use-after-move: BYN3203
- diag/unique-move-in-branch: BYN3203
- diag/unique-move-in-loop: BYN3203
- diag/switch-move-use-after: BYN3203
- diag/ownership-defer-move-break: BYN3203
- diag/move-narrowed-use-after: BYN3203
- diag/unique-move-from-field: BYN3204
- diag/lambda-move: BYN3204
- diag/move-with-parenthesized: BYN3204
- diag/collection-copy-unique-element: BYN3224
- diag/take-unsupported: BYN3205
- diag/switch-move-field: BYN3213
- diag/switch-move-overlap: BYN3214
- diag/switch-move-guard-mutate: BYN3215
- diag/generic-guard-mutate-rebind: BYN3215
- diag/unique-const: BYN3225
- diag/panic-handler-reads-moved: BYN4606

### Gaps

- Runtime ownership check in debug builds (`second owner of`, `use of moved`) is a panic, not a diagnostic, so it is not in diag (spec §9.3).

## Mutation while borrowed

Spec: `docs/bayan-spec.md` §9.4 rule 5. Codes: BYN3323, BYN3326, BYN3324, BYN3325.

- diag/mutated-while-borrowed: BYN3323
- diag/borrow-then-mutated-in-initializer: BYN3323
- diag/call-result-borrows-ref-argument: BYN3323
- diag/for-user-modified-while-iterating: BYN3323
- diag/map-modified-while-iterating: BYN3323
- diag/lambda-capture-borrow-modified: BYN3323
- diag/this-ref-call-modifies-borrowed-field: BYN3323
- diag/region-loop-back-edge: BYN3323
- diag/region-defer-lifo: BYN3323
- diag/strbuf-finish-then-clear: BYN3323
- diag/ref-and-value: BYN3326
- diag/dyn-ref-list-element-ref-and-value: BYN3326
- diag/region-alias-ref-this: BYN3326
- diag/region-alias-this-field: BYN3326
- diag/region-transfer-ref-collect: BYN3326
- diag/moved-while-borrowed: BYN3324
- diag/strbuf-loan-refusals: BYN3324
- diag/unique-borrowed-mutation: BYN3325
- diag/map-copy: BYN3325
- diag/switch-move-use-after: BYN3325

### Gaps

- none found (`arena.reset()` while borrowed is shown by diag/mutated-while-borrowed and diag/region-provide-this-field, BYN3323).

## Effects and capabilities (`uses`)

Spec: `docs/bayan-spec.md` §14. Codes: BYN6003, BYN6001, BYN6004, BYN6005.

- diag/effect-not-declared: BYN6003
- diag/effect-for-enumerator: BYN6003
- diag/effect-direct-after-indirect-span: BYN6003
- diag/lambda-effects: BYN6003
- diag/fs-copy-needs-fs: BYN6003
- diag/env-get-needs-env: BYN6003
- diag/time-now-needs-clock: BYN6003
- diag/symbol-intern-needs-alloc: BYN6003
- diag/unknown-effect: BYN6001
- diag/function-type-unknown-effect: BYN6001
- diag/capability-exceeded: BYN6004
- diag/capability-direct-after-indirect: BYN6004
- diag/capability-direct-before-indirect: BYN6004
- diag/effect-bound-exceeded: BYN6005
- diag/for-unique-item: BYN6005
- diag/lambda-effects: BYN6005

### Gaps

- Event types, `Event<T> uses ...` exceeded by a handler, BYN6005 (spec §14, §16): no case contains `Event<`.

## `Untrusted<T>` taint

Spec: `docs/bayan-spec.md` §15.1. Codes: BYN8103, BYN8004, BYN8104.

- diag/run-untrusted: BYN8103
- diag/run-batch-untrusted: BYN8103
- diag/trust-reason: BYN8004
- diag/expects-reads-untrusted: BYN8104

### Gaps

- Sinks other than process arguments: file path segment, redirect URL, outbound HTTP, sizes and bounds, regex, header values, decoding limits (spec §15.1 sink table); BYN8106 is spec-only and has no case.
- Layer 1, a `string` where a sink type is expected, BYN8105 (spec §15.1): spec-only, no case.

## Typestate

Spec: `docs/bayan-spec.md` §3.17. Codes: BYN7003, BYN7004, BYN7016, BYN7005, BYN7006, BYN7001, BYN7007, BYN7017, BYN7018, BYN7013, BYN7014.

- diag/wrong-state: BYN7003
- diag/wrong-state-member-test: BYN7003
- diag/states-branch-no-else: BYN7003
- diag/states-join-stale-loop-if-no-else: BYN7003
- diag/this-narrowing: BYN7003
- diag/payload-not-in-state: BYN7004
- diag/states-defer-local: BYN7004
- diag/assignment-changes-state: BYN7004
- diag/become-undeclared: BYN7016
- diag/clause-order-inserts: BYN7016
- diag/state-switch-not-exhaustive: BYN7005
- diag/state-literal-needs-state: BYN7006
- diag/participle-changes-this: BYN7006
- diag/unknown-state: BYN7001
- diag/conformance-interface-receiver-state: BYN7001
- diag/state-shadows-static: BYN7007
- diag/missing-become: BYN7017
- diag/become-without-ref-this: BYN7018
- diag/becomes-needs-ref: BYN7018
- diag/becomes-on-ref-parameter: BYN7013
- diag/generic-body-changes-state: BYN7014
- diag/generic-ref-changes-state: BYN7014

### Gaps

- none found.

## `expects` and `requires` contracts

Spec: `docs/bayan-spec.md` §7.9. Codes: BYN7103, BYN7104, BYN7901, BYN7812, BYN7105, BYN7107, BYN7108, BYN7106.

- diag/requires-not-bool: BYN7103
- diag/requires-literal-violated: BYN7104
- diag/requires-violated: BYN7104
- diag/state-literal-violated: BYN7104
- diag/literal-needs-try: BYN7107
- diag/checked-field-assignment: BYN7108
- diag/requires-mixes-fields: BYN7106
- diag/rule-target-not-field: BYN7105
- diag/requires-on-function: BYN7812
- diag/expects-single-parameter: BYN7901

### Gaps

- A runtime `expects` or `requires` violation is a panic or `ValidationError`, not a diagnostic, so it is not in diag (spec §7.9; belongs to run cases).
