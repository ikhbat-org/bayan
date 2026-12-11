# 031 — `comptime if` on the build target

Status: draft
Release: unscheduled (owner 2026-12-11: `@link(os:)` first, then `comptime if`)
Sources: `docs/bayan-spec.md` §12.4 (`comptime if target.os is .windows { … }` replaces `#if`; all branches are
type-checked for all targets), §18 (`@link(…, os:)`, "`comptime if` is the later general mechanism", owner
2026-12-11); spec 023 row 21; Q1007, Q973; brief `docs/handoffs/2026-12-11-1300-ccc-031-comptime-if-target-spec.md`.

## Context

A package that keeps one backend per OS (Lawh's `kit.platform`: an AppKit backend beside a Linux one) today needs
`@link(…, os:)` on every `extern c` block and a runtime `if Target.os == "macos"` around every call. The runtime test
still compiles and emits both sides, so the macOS side's C prototypes reach a Linux build. §12.4 promises
`comptime if` for this; this spec is its first slice: a branch chosen by the build target only.

What the compiler has today:

- `Target.os` and `Target.arch` are `string` (`"linux"`, `"macos"`, `"windows"`, `"wasi"`; `"x64"`, `"arm64"`,
  `"wasm32"`). With `--target` they bind to literals; without it they are the C macros `BYN_HOST_OS`/`BYN_HOST_ARCH`,
  chosen by the C preprocessor, so the emitted C does not depend on the build machine and `const os = Target.os` is
  BYN2219 (Q1007).
- `@link(…, os: .macos)` names the OS with the same four names; the driver applies the filter at link time against
  `--target`, else the host.
- `comptime` is a reserved keyword (§2.4) with no statement form in the parser.

## What a user writes

```csharp
comptime if Target.os is .macos {
    @link(framework: "AppKit")
    extern c {
        c_void* NSApplicationLoad()
    }

    void openWindow(string title) uses console {
        unsafe because "AppKit has no safe binding yet" { let _ = NSApplicationLoad() }
        print($"Salam, {title}!")
    }
} else if Target.os is .linux {
    @link("X11")
    extern c {
        c_void* XOpenDisplay(cstr? name)
    }

    void openWindow(string title) uses console {
        unsafe because "Xlib has no safe binding yet" { let _ = XOpenDisplay(null) }
        print($"Salam, {title}!")
    }
} else {
    void openWindow(string title) uses console {
        print($"Salam, {title}! (no window on this target)")
    }
}

void main() uses console {
    openWindow("Aisha")
    comptime if Target.arch is .arm64 {
        print("Salam from arm64, Bilal")
    }
}
```

## Requirements

- **R1 Statement form.** `comptime if C { … }`, optionally followed by any number of `else if C { … }` and one
  `else { … }`, is a statement wherever a statement is allowed (function, lambda, `test` and nested block bodies).
  Each `else if` in the chain is a `comptime` branch; `else comptime if` is refused (D7) with a fix to `else if`.
  Braces are mandatory and `else` follows `}` on the same line (§7.2, BYN1041). Each branch is a block scope: a
  local declared in it is not visible after the chain. Not allowed (D7): a postfix `comptime if` (§7.3),
  `comptime unless`, `comptime if` as an expression, `comptime if let`.
- **R2 Item form.** The same chain is allowed at file top level, where its branches hold declarations: functions,
  `struct`/`enum`/`union`/`interface`/`extension` declarations, `const` declarations, `extern c` blocks (with their
  attributes), `test` blocks and nested item-level `comptime if` chains. Elsewhere — inside a type body, around
  `import` lines, in a parameter list — it is refused (D7; OQ2).
- **R3 Condition.** A condition reads only the build target: `Target.os is P` and `Target.arch is P`, where `P` is
  a case name or an `or` of case names (`Target.os is .linux or .macos`), combined with `and`/`or`/`not` (or
  `&&`/`||`/`!`, per `style.booleans`) and parentheses. OS names: `.linux`, `.macos`, `.windows`, `.wasi` (the
  `@link(os:)` set). Arch names: `.x64`, `.arm64`, `.wasm32`. Any other operand (a local, a `const`, a call,
  `true`) is D1; an unknown case name is D2 with the nearest name as help; `Target.os == "macos"` in a condition is
  D2 with a fix to `Target.os is .macos` (spelling: OQ1). Outside a `comptime if` condition, `Target.os` and
  `Target.arch` keep today's `string` meaning.
- **R4 Target sets.** The target universe is the `--target` list of §21 (`linux-x64`, `linux-arm64`, `macos-x64`,
  `macos-arm64`, `windows-x64`, `windows-arm64`, `wasm32`, where `wasm32` is os `.wasi`, arch `.wasm32`). Each
  condition denotes a subset of it. A branch's set is its condition's set minus the sets of the branches before it,
  intersected with the set of every enclosing branch; `else` takes the rest. Code outside any branch has the whole
  universe. A branch whose set is empty is warning D5 ("never taken on any target") and is still checked.
- **R5 Checking does not depend on the target.** Every branch, taken or not, is parsed, name-resolved,
  type-checked and passes every semantic check (effects, ownership, regions, naming lints, BYN3201) once, without
  reference to `--target`. For any program, `bayan check` (and the checking phase of `build`, `run` and `test`)
  reports the same diagnostics for every `--target` and for none, except D8.
- **R6 Availability.** A declaration inside a branch is available on that branch's set. A use of a name (call,
  type, `const`, extern function) is valid only if the use site's set is a subset of the declaration's set;
  otherwise D3, naming the targets that lack it (`openWindow` is not declared for `windows-x64`, `windows-arm64`,
  `wasm32`). The same name may be declared in several branches whose sets are disjoint; their sets add up. If two
  such declarations could both apply on one target (sets overlap), it is the existing duplicate-declaration
  diagnostic. Declarations of one name in disjoint branches must agree in kind and full signature (parameters,
  labels, return type, `uses`, `fails`, `requires`/`expects`, generic constraints; for types, fields and members),
  else D4 (OQ3), so a caller type-checks the same way on every target.
- **R7 `public`.** A `public` declaration inside a branch is allowed only if, with its namesakes in the other
  branches, it is available on the whole universe; otherwise D3 at the declaration (OQ4). A package's public API is
  therefore the same on every target, and `bayan api` lists it once.
- **R8 Flow.** Definite assignment, narrowing, reachability and the missing-return check treat a statement chain as
  a runtime `if`/`else if`/`else` whose conditions are unknown, leaving out branches with an empty set. A chain
  with no `else` that does not cover the universe can fall through: `i32 f() { comptime if Target.os is .linux {
  return 1 } }` is the existing missing-return error.
- **R9 `extern c` and `@link` in a branch.** An `extern c` block in a branch is checked on every target (R5) and,
  when the branch is not taken, leaves nothing in the build: no prototype, no wrapper, no `-l`/`-framework` flag.
  `@link(framework: …)` is not refused (§18) when the block's set contains only macOS targets, as `os: .macos`
  already allows. `@link(…, os: X)` inside a branch is allowed; the link applies on the intersection of `X` and the
  branch set. An empty intersection is D6. A redundant `os:` (the branch set lies inside `X`) is accepted with no
  diagnostic (OQ6).
- **R10 Effects.** A function's effects are checked over every branch of its body (R5): a branch that calls a
  `uses fs` function needs `uses fs` on the enclosing function even if that branch is never taken on the current
  target. Effects never differ by target (OQ8).
- **R11 Emission and linking.** For a build target `t`, the emitted C contains only code from branches whose set
  contains `t`: no statements, functions, types, string literals, generic instances, runtime references or
  `#include`s from any other branch. A taken statement branch is emitted as a plain C block with no condition. The
  chain leaves no `#if` in the C (OQ5).
- **R12 Target resolution.** `t` is the `--target` value; with no `--target` or `--target host` it is the
  compiler's own target, resolved at compile time as `@link(os:)` is at link time. A program with no `comptime if`
  emits the same C as today (Q1007 is unchanged for it). If the host has no Bayān target (Q973: `Target.os` is
  `""`) and the program has a `comptime if`, the build is D8. The build cache key already includes the target
  (`docs/plans/2026-12-03-026-build-cache-key.md`).
- **R13 Cross-compilation.** For each target, `bayan build --target t` on any build machine emits byte-identical C.
  `bayan dist --target all` builds each target with its own branches.
- **R14 `bayan test`.** `test` blocks run only on targets where they are available: a test in a non-taken branch is
  checked (R5), not compiled into the test binary, and listed as skipped for the target in the plain output count
  and in `results.json` (`"skipped": "other target"`) (OQ7). A `comptime if` inside a test body behaves as R1.
  `bayan test --target t` for a `t` the build machine cannot run is refused as today; its tests are checked only.
- **R15 Formatter.** `bayan format` formats every branch, removes no branch and reorders none, applies the §7.2
  rules to the condition (redundant parentheses dropped, `style.booleans` spelling), and indents an item-level
  branch's declarations one level like a block. The output does not depend on the host.
- **R16 LSP.** The language server reports R5's diagnostics for every branch; hover, go-to-definition, completion
  and find-references work inside non-taken branches; find-references and rename cover the namesakes of R6 in every
  branch. Branches not taken for the editor's target (the host's) are marked inactive with a semantic token.
- **R17 Out of scope.** General comptime evaluation stays "not in 0.5" (§12, spec 023 row 21): `comptime { }`,
  `comptime for`, `const` evaluation of functions, `typeof`/`TypeInfo`, `this.[field]`, `comptime print`,
  `Program` queries, `@comptimeBudget`, `comptime CImport`, and conditions on anything but the target (build
  mode, `--cpu`, package options, `const` values). They keep their current diagnostics. Nothing in this slice runs
  an interpreter or counts steps.
- **R18 Tests.** One `diag/` case per diagnostic below, including each refused placement of R1–R2; `run/` cases for
  the statement and item forms on the host, `else if`/`else`, nesting, `or` patterns, a non-taken branch that names
  an extern function absent on the host; `emit/` cases (or `sem/` C snapshots) per `--target` showing that a
  non-taken branch's extern block, string literal and `-framework` flag are absent; a formatter case; a `bayan test`
  case with a test in a non-taken branch counted as skipped.

## Diagnostics needed

Codes are assigned at implementation, in 2000–3999 (semantics) or 1000–1999 (parser) per `AGENTS.md`.

| Name | Kind | Fires on |
|---|---|---|
| D1 `ComptimeConditionNotTarget` | error | a `comptime if` condition operand other than `Target.os is …` / `Target.arch is …` (R3) |
| D2 `UnknownTargetName` | error | `Target.os is .macOS`, `Target.arch is .amd64`; `Target.os == "macos"` with a fix to `is .macos` (R3) |
| D3 `NotAvailableOnTarget` | error | a use whose set is not inside its declaration's set, listing the missing targets; a `public` declaration not available everywhere (R6, R7) |
| D4 `TargetVariantMismatch` | error | namesakes in disjoint branches that differ in kind or signature, pointing at both (R6) |
| D5 `BranchNeverTaken` | warning | a branch whose set is empty (`Target.os is .wasi and Target.arch is .x64`; an inner branch excluded by its outer one) (R4) |
| D6 `LinkNeverApplies` | error | `@link(…, os: X)` inside a branch whose set has no target with OS `X` (R9) |
| D7 `ComptimeIfPlacement` | error (parser) | `comptime if` in a type body, in a parameter list, around `import`, as a postfix modifier or an expression; `comptime unless`; `comptime if let`; `else comptime if` (with fix) (R1, R2) |
| D8 `NoBuildTarget` | error | a build on a host with no Bayān target of a program that has a `comptime if` (R12) |

## Law candidates

- **L1 No foreign code.** For every program `P` and target `t`, the C emitted for `P` with `--target t` contains no
  code, literal, symbol or link flag that comes only from a branch whose set does not contain `t`.
- **L2 Target-independent checking.** For every program `P`, the diagnostics of `bayan check P --target t` are the
  same for every `t` in the universe (D8 aside).
- **L3 Erasure.** For every target `t`, replacing each `comptime if` chain by the body of its branch for `t` (or
  nothing) yields a program whose emitted C for `t` is identical.

## Open questions

Each lists options; **conservative** marks the most conservative, implemented meanwhile.

**Answered 2026-12-11 (owner; Neon's picks reviewed):** OQ1 **(c)** (`enum Os`/`enum Arch` everywhere),
OQ6 **(b)** (redundant `os:` warns, `bayan format` removes it), OQ2–OQ5 and OQ7–OQ9 **(a)**. R1–R18 and D1–D8 still
describe OQ1 (a) and OQ6 (a); they are rewritten for (c) and (b) before `/plan`.

- **OQ1 Condition spelling.** §12.4 writes `target.os is .windows`; the compiler exposes `Target.os` as `string`.
  - (a) **conservative** `Target.os is .macos`: the type name the compiler has, the case names `@link(os:)` uses; no new
    nameable type; `Target.os` stays `string` outside conditions. §12.4's example is corrected to `Target`.
  - (b) `Target.os == "macos"`: today's runtime spelling, the same text in both places; typos must still be
    caught (D2), and a string comparison reads as a runtime test.
  - (c) An `enum Os`/`enum Arch` everywhere: `Target.os` becomes `Os` in all code (`if Target.os is .windows`),
    changing existing source (`src/semantics/stdsource.byn`, `src/driver/test-pool.test.byn`).
- **OQ2 Item placement.**
  - (a) **conservative** File top level only (R2).
  - (b) Also members and fields inside type bodies, so a struct's layout can differ per target.
  - (c) Also `import` lines, so a module is imported for one target only.
- **OQ3 Namesakes with different signatures.**
  - (a) **conservative** Same kind and full signature required (D4).
  - (b) Signatures may differ; each use is checked against each target's declaration, so `openWindow(title)` on
    macOS and `openWindow(title, display: d)` on Linux are both legal from matching branches.
- **OQ4 `public` declarations in a branch.**
  - (a) **conservative** Only when available on the whole universe (R7).
  - (b) Allowed with their target set recorded in the API index; dependents get D3 at their own use sites.
- **OQ5 C for a build with no `--target`.**
  - (a) **conservative** Resolve the host at compile time; only the taken branch is emitted (R11, R12).
  - (b) Emit every branch under `#if` on the C compiler's own target, as `BYN_HOST_OS` does, so the C stays
    host-neutral; breaks L1 (an AppKit prototype reaches a Linux C compiler) and needs per-branch link flags.
- **OQ6 `@link(os:)` inside a branch.**
  - (a) **conservative** Allowed; redundant `os:` is silent; disjoint is D6 (R9).
  - (b) As (a), and a redundant `os:` is a warning that `bayan format` removes.
  - (c) `os:` refused inside a target branch: one mechanism per place.
- **OQ7 Tests in a non-taken branch.**
  - (a) **conservative** Not run; counted and listed as skipped for the target (R14), so a test cannot vanish silently.
  - (b) Not run and not counted.
- **OQ8 Effects per target.**
  - (a) **conservative** One effect set over all branches (R10).
  - (b) Effects checked per target set, so `void sync() uses fs` may be `uses fs, net` on Linux only; callers
    then need per-target effect sets too.
- **OQ9 Arch names.** `.x64`/`.arm64`/`.wasm32` follow the `--target` names. (a) **conservative** These. (b) Add aliases
  (`.amd64`, `.aarch64`): refused by the one-spelling rule (§0) unless as D2 help text.
