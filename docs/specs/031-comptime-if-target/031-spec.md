# 031 — `comptime if` on the build target

Status: approved
Release: unscheduled (owner 2026-12-11: `@link(os:)` first, then `comptime if`)
Sources: `docs/bayan-spec.md` §12.4 (`comptime if target.os is .windows { … }` replaces `#if`; all branches are
type-checked for all targets), §18 (`@link(…, os:)`, "`comptime if` is the later general mechanism", owner
2026-12-11); spec 023 row 21; Q1007, Q973; briefs `docs/handoffs/2026-12-11-1300-ccc-031-comptime-if-target-spec.md`,
`docs/handoffs/2026-12-11-1900-ccc-031-spec-revise.md` (owner answers, *Decisions*).

## Context

A package that keeps one backend per OS (Lawh's `kit.platform`: an AppKit backend beside a Linux one) today needs
`@link(…, os:)` on every `extern c` block and a runtime `if Target.os == "macos"` around every call. The runtime test
still compiles and emits both sides, so the macOS side's C prototypes reach a Linux build. §12.4 promises
`comptime if` for this; this spec is its first slice: a branch chosen by the build target only. It also makes the
target a typed value everywhere: `Target.os` and `Target.arch` become enums (owner, OQ1 (c)).

What the compiler has today:

- `Target.os` and `Target.arch` are `string` (`"linux"`, `"macos"`, `"windows"`, `"wasi"`; `"x64"`, `"arm64"`,
  `"wasm32"`). With `--target` they bind to literals; without it they are the C macros `BYN_HOST_OS`/`BYN_HOST_ARCH`,
  chosen by the C preprocessor, so the emitted C does not depend on the build machine and `const os = Target.os` is
  BYN2219 (Q1007). On a host with no Bayān target both are `""` (Q973).
- `@link(…, os: .macos)` names the OS with the same four names; the driver applies the filter at link time against
  `--target`, else the host.
- `comptime` is a reserved keyword (§2.4) with no statement form in the parser.
- 220 lines in `src/`, `lib/` and `tests/cases/` compare `Target.os`/`Target.arch` with a string or pass them where a
  `string` is expected (*Migration*).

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

string separator() => Target.os is .windows ? "\\" : "/"

string greeting(Os os) => os switch {
    .linux or .macos => "Salam from a Unix",
    .windows => "Salam from Windows",
    .wasi => "Salam from a sandbox",
}

void main() uses console {
    openWindow("Aisha")
    print(greeting(Target.os))
    print($"Bilal builds for {Target.os}-{Target.arch}{separator()}")
    comptime if Target.arch is .arm64 {
        print("Salam from arm64, Bilal")
    }
}
```

`openWindow` and the `arm64` line are chosen when compiling; `separator` and `greeting` test the target at run time
and are emitted on every target. A `@link(…, os: .macos)` inside the first branch would be warning D9, and
`bayan format` would remove the `os:`.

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
- **R3 Condition.** A condition reads only the build target: `Target.os is P`, `Target.os is not P`,
  `Target.arch is P` and `Target.arch is not P`, where `P` is a case of `Os` or `Arch` (R19) or an `or` of cases
  (`Target.os is .linux or .macos`), combined with `and`/`or`/`not` (or `&&`/`||`/`!`, per `style.booleans`) and
  parentheses. Any other operand (a local, a `const`, a call, `true`, a `switch`) is D1; `Target.os == .macos` and
  `Target.os != .macos` in a condition are D1 with a fix to `is .macos` and `is not .macos`. An unknown case name
  (`Target.os is .macOS`, `Target.arch is .amd64`) is the existing unknown-member diagnostic of an enum, with the
  nearest case as help, as at run time (R20). A string operand (`Target.os == "macos"`) is D2 (R21).
- **R4 Target sets.** The target universe is the `--target` list of §21 (`linux-x64`, `linux-arm64`, `macos-x64`,
  `macos-arm64`, `windows-x64`, `windows-arm64`, `wasm32`, where `wasm32` is os `.wasi`, arch `.wasm32`). Each
  condition denotes a subset of it. A branch's set is its condition's set minus the sets of the branches before it,
  intersected with the set of every enclosing branch; `else` takes the rest. Code outside any branch has the whole
  universe. A branch whose set is empty is warning D5 ("never taken on any target") and is still checked. Sets are
  computed from the conditions' text and the universe alone, with no name resolution, so the parser, the formatter
  (R15) and the checker compute the same sets.
- **R5 Checking does not depend on the target.** Every branch, taken or not, is parsed, name-resolved,
  type-checked and passes every semantic check (effects, ownership, regions, naming lints, BYN3201) once, without
  reference to `--target`. For any program, `bayan check` (and the checking phase of `build`, `run` and `test`)
  reports the same diagnostics for every `--target` and for none, except D8. Inside a branch, `Target.os` and
  `Target.arch` keep their type `Os`/`Arch` and are not narrowed to the branch's cases (a `switch Target.os` in a
  macOS branch still needs every case).
- **R6 Availability.** A declaration inside a branch is available on that branch's set. A use of a name (call,
  type, `const`, extern function) is valid only if the use site's set is a subset of the declaration's set;
  otherwise D3, naming the targets that lack it (`openWindow` is not declared for `windows-x64`, `windows-arm64`,
  `wasm32`). The same name may be declared in several branches whose sets are disjoint; their sets add up. If two
  such declarations could both apply on one target (sets overlap), it is the existing duplicate-declaration
  diagnostic. Declarations of one name in disjoint branches must agree in kind and full signature (parameters,
  labels, return type, `uses`, `fails`, `requires`/`expects`, generic constraints; for types, fields and members),
  else D4 (OQ3), so a caller type-checks the same way on every target. A runtime `if Target.os is .macos` does not
  change a use site's set: a call to a macOS-only function under it is still D3 on the other targets.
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
  already allows. `@link(…, os: X)` inside a branch is allowed, and the link applies on the intersection of the
  targets with OS `X` and the branch set:
  - empty intersection (`os: .windows` in a macOS branch): D6, error;
  - the branch set lies inside OS `X` (`os: .macos` in a macOS branch): the `os:` is redundant, warning D9 at the
    argument with a machine fix that deletes `, os: .macos`; `bayan fix` and `bayan format` (R15) apply it, and the
    link is the same with or without it;
  - otherwise (`os: .macos` in a `Target.arch is .arm64` branch): allowed with no diagnostic; it links on
    `macos-arm64` only.
  The same rules apply to a block in a nested branch, against the nested branch's set (R4). Outside any branch,
  `os:` keeps §18's meaning and is never D9.
- **R10 Effects.** A function's effects are checked over every branch of its body (R5): a branch that calls a
  `uses fs` function needs `uses fs` on the enclosing function even if that branch is never taken on the current
  target. Effects never differ by target (OQ8).
- **R11 Emission and linking.** For a build target `t`, the emitted C contains only code from branches whose set
  contains `t`: no statements, functions, types, string literals, generic instances, runtime references or
  `#include`s from any other branch. A taken statement branch is emitted as a plain C block with no condition. The
  chain leaves no `#if` in the C (OQ5). A runtime `if Target.os is …` is not a `comptime if`: both its arms are
  emitted on every target.
- **R12 Target resolution.** `t` is the `--target` value; with no `--target` or `--target host` it is the
  compiler's own target, resolved at compile time as `@link(os:)` is at link time. A program with no `comptime if`
  emits the same C as today apart from R22 (Q1007 is unchanged for it). If the compiler's host has no Bayān target
  and the program has a `comptime if`, the build is D8. The build cache key already includes the target
  (`docs/plans/2026-12-03-026-build-cache-key.md`).
- **R13 Cross-compilation.** For each target, `bayan build --target t` on any build machine emits byte-identical C.
  `bayan dist --target all` builds each target with its own branches.
- **R14 `bayan test`.** `test` blocks run only on targets where they are available: a test in a non-taken branch is
  checked (R5), not compiled into the test binary, and listed as skipped for the target in the plain output count
  and in `results.json` (`"skipped": "other target"`) (OQ7). A `comptime if` inside a test body behaves as R1.
  `bayan test --target t` for a `t` the build machine cannot run is refused as today; its tests are checked only.
- **R15 Formatter.** `bayan format` formats every branch, removes no branch and reorders none, applies the §7.2
  rules to the condition (redundant parentheses dropped, `style.booleans` spelling), and indents an item-level
  branch's declarations one level like a block. It removes a redundant `os:` (D9), computing the branch set from
  the conditions alone (R4), and makes no other `@link` change. `bayan format --check` reports a redundant `os:` as
  a file that would change. The output does not depend on the host.
- **R16 LSP.** The language server reports R5's diagnostics for every branch; hover, go-to-definition, completion
  and find-references work inside non-taken branches; find-references and rename cover the namesakes of R6 in every
  branch. Branches not taken for the editor's target (the host's) are marked inactive with a semantic token. D2 and
  D9 offer their fixes as quick fixes. Completion after `Target.os is .` offers the `Os` cases.
- **R17 Out of scope.** General comptime evaluation stays "not in 0.5" (§12, spec 023 row 21): `comptime { }`,
  `comptime for`, `const` evaluation of functions, `typeof`/`TypeInfo`, `this.[field]`, `comptime print`,
  `Program` queries, `@comptimeBudget`, `comptime CImport`, and conditions on anything but the target (build
  mode, `--cpu`, package options, `const` values). They keep their current diagnostics. Nothing in this slice runs
  an interpreter or counts steps. Converting a `string` to `Os`/`Arch` (a parse function) is not added: the driver
  keeps `--target` names as text.
- **R18 Tests.** One `diag/` case per diagnostic below, including each refused placement of R1–R2 and each D2 form
  of R21 (with its fix applied by `bayan fix`); `run/` cases for the statement and item forms on the host,
  `else if`/`else`, nesting, `or` patterns, a non-taken branch that names an extern function absent on the host,
  a runtime `if Target.os is …`, a `switch` over `Target.os` and `Target.arch`, `$"{Target.os}"`, `Os.values`; a
  `diag/` case for an unknown case name (`Target.os is .macOS`) and for a non-exhaustive `switch Target.os`;
  `emit/` cases (or `sem/` C snapshots) per `--target` showing that a non-taken branch's extern block, string
  literal and `-framework` flag are absent; formatter cases for the chain and for D9's removal; a `bayan test` case
  with a test in a non-taken branch counted as skipped. The existing cases of *Migration* are updated, not deleted.
- **R19 `Os` and `Arch`.** Two built-in enums, in scope everywhere with no import, like `Target` and `Path`:
  `Os` with the cases `linux`, `macos`, `windows`, `wasi` and `Arch` with `x64`, `arm64`, `wasm32`, in that order
  (the `--target` names of §21 split at `-`, `wasm32` being `.wasi`/`.wasm32`; the `Os` cases are also the
  `@link(os:)` names, §18). They are plain enums: `==`, `is`, `switch` with exhaustiveness, `Map` keys (§3.5),
  `Os.values`, `Os.count`, and interpolation and `print` show the case name, so `$"{Target.os}"` is the same text as
  the string was (`"macos"`). They are not extensible by user code; a user declaration named `Os` or `Arch` follows
  the rule for any other built-in type name. `bayan-spec.md` gets this text (and §12.4's example spelled
  `Target.os`) when the spec lands.
- **R20 `Target.os` and `Target.arch` are typed in all code.** `Target.os` is an `Os` and `Target.arch` an `Arch`
  everywhere, not only in a `comptime if` condition: runtime code writes `if Target.os is .windows`,
  `return if Target.os is not .linux`, `Target.os is .windows ? "\\" : "/"`, `switch Target.arch { … }`. With
  `--target t` they are the constant cases of `t`; without it they are chosen by the C preprocessor as today (R22),
  so `const os = Target.os` stays BYN2219 without `--target` (Q1007 unchanged). `@link(…, os:)` takes an `Os` case;
  it accepts the same four names it accepts today.
- **R21 Existing string uses.** Where `Target.os` or `Target.arch` is used as a `string`, it is D2, an error with a
  machine fix, so `bayan fix` migrates the code:
  - compared with a string literal that names a case: `Target.os == "macos"` → `Target.os is .macos`,
    `Target.os != "windows"` → `Target.os is not .windows`;
  - compared with a string literal that names no case (`Target.os == "osx"`): D2 with the nearest case as help and
    no fix;
  - compared with any other `string` value (`Target.os == name`), or used where a `string` or `string?` is expected
    (an argument, `??` with a `string?`, an initializer of a `string` variable, a string method such as
    `.startsWith`): the fix wraps it as `$"{Target.os}"`, which keeps today's text.
  `Target.os == Target.arch` and other comparisons of `Os` with `Arch` are the existing type mismatch, with no fix.
  Uses that need no change: `$"{Target.os}"`, `print(Target.os)`.
- **R22 Runtime representation.** Without `--target`, `BYN_HOST_OS`/`BYN_HOST_ARCH` in `bayan-rt.h` stay
  preprocessor-chosen, so the emitted C is still host-neutral (Q975, Q1007), and expand to the C value of the
  matching case instead of a string. For a C compiler with no matching case (Q973's host with no Bayān target)
  the macro expands to an undeclared name (`byn_no_bayan_os_for_this_c_compiler`, `…_arch_…`), so the C compile
  fails naming it, instead of today's `""` (no `Os` case is `""`; Q1371). A program that never reads
  `Target.os`/`Target.arch` does not expand the macros and is not affected.
- **R23 Landing order.** The compiler builds itself from `bootstrap/bayan.c`, whose language still has string
  `Target.os`, so the change lands in two steps: (1) the compiler gains `Os`/`Arch`, R20 and D2 with D2 reported as
  a warning, while a string comparison still compiles to today's code; the seed is regenerated; (2) `bayan fix`
  rewrites every use in *Migration*, and D2 becomes an error. Lawh and Midad migrate with `bayan fix` when they move
  their pin past step 2; between the steps their string uses warn and still build.

## Diagnostics needed

Codes are assigned at implementation, in 2000–3999 (semantics) or 1000–1999 (parser) per `AGENTS.md`.

| Name | Kind | Fires on |
|---|---|---|
| D1 `ComptimeConditionNotTarget` | error | a `comptime if` condition operand other than `Target.os is …` / `Target.arch is …` (or `is not`); `Target.os == .macos` there with a fix to `is .macos` (R3) |
| D2 `TargetIsNotString` | error (warning in landing step 1, R23) | `Target.os`/`Target.arch` used as a `string`: compared with a string literal (fix to `is .macos` / `is not .macos`; a literal naming no case gets the nearest case as help and no fix), compared with another string or passed where a `string`/`string?` is expected (fix to `$"{Target.os}"`) (R21) |
| D3 `NotAvailableOnTarget` | error | a use whose set is not inside its declaration's set, listing the missing targets; a `public` declaration not available everywhere (R6, R7) |
| D4 `TargetVariantMismatch` | error | namesakes in disjoint branches that differ in kind or signature, pointing at both (R6) |
| D5 `BranchNeverTaken` | warning | a branch whose set is empty (`Target.os is .wasi and Target.arch is .x64`; an inner branch excluded by its outer one) (R4) |
| D6 `LinkNeverApplies` | error | `@link(…, os: X)` inside a branch whose set has no target with OS `X` (R9) |
| D7 `ComptimeIfPlacement` | error (parser) | `comptime if` in a type body, in a parameter list, around `import`, as a postfix modifier or an expression; `comptime unless`; `comptime if let`; `else comptime if` (with fix) (R1, R2) |
| D8 `NoBuildTarget` | error | a build on a host with no Bayān target of a program that has a `comptime if` (R12) |
| D9 `RedundantLinkOs` | warning | `@link(…, os: X)` inside a branch whose set lies inside OS `X`; fix: delete the `os:` argument, applied by `bayan fix` and `bayan format` (R9, R15) |

An unknown case name (`Target.os is .macOS`) needs no new diagnostic: it is the existing unknown enum member error
with the nearest case as help (R3, R20). A `switch Target.os` that misses a case is the existing exhaustiveness
error.

## Law candidates

- **L1 No foreign code.** For every program `P` and target `t`, the C emitted for `P` with `--target t` contains no
  code, literal, symbol or link flag that comes only from a branch whose set does not contain `t`.
- **L2 Target-independent checking.** For every program `P`, the diagnostics of `bayan check P --target t` are the
  same for every `t` in the universe (D8 aside).
- **L3 Erasure.** For every target `t`, replacing each `comptime if` chain by the body of its branch for `t` (or
  nothing) yields a program whose emitted C and link flags for `t` are identical. D9's removal keeps L3: a redundant
  `os:` names the OS of every target the branch is taken on, so after erasure it still links on `t`.
- **L4 Format keeps the build.** For every program `P` and target `t`, `bayan format P` emits the same C and the
  same link flags for `t` as `P`; this covers D9's removal of a redundant `os:` (R9, R15). A disjoint `os:` (D6) is
  never removed.

## Migration

`grep -rn 'Target\.os\|Target\.arch' src lib tests site` on 2026-12-11 (`docs/031-spec-revise` at `d938fb293`):
369 lines. **220 lines change** (R21, by `bayan fix` in landing step 2, R23); `site` has none.

**Literal comparisons (191 lines, 192 uses):** fix to `is .x` / `is not .x`: `== "windows"` 174, `== "macos"` 5,
`== "linux"` 3, `!= "windows"` 6, `!= "macos"` 2, `!= "linux"` 2.

- `lib/std/fs/fs.test.byn` (1): 73
- `lib/std/path/glob.test.byn` (3): 99, 115, 129
- `src/driver/bounds.byn` (31): 117, 142, 168, 191, 216, 324, 333, 342, 367, 408, 431, 516, 571, 599, 630, 656, 696,
  743, 789, 807, 852, 919, 966, 971, 987, 1029, 1057, 1081, 1111, 1149, 1165
- `src/driver/build.byn` (2): 614, 1018
- `src/driver/cache-t29.test.byn` (16): 46, 68, 70, 116, 204, 233, 280, 291, 348, 378, 421, 426, 457, 496, 527, 544
- `src/driver/cache.byn` (8): 19, 22, 398, 1189, 1910, 1936, 2187, 2208
- `src/driver/cc-t29.test.byn` (1): 56
- `src/driver/cc.byn` (1): 164
- `src/driver/clean-t3.test.byn` (1): 9
- `src/driver/coverage-t30h.test.byn` (3): 132, 185, 213
- `src/driver/deps-t29.test.byn` (6): 140, 164, 195, 213, 229, 244
- `src/driver/dist-t29.test.byn` (1): 84
- `src/driver/fix.byn` (1): 255
- `src/driver/format-a040.test.byn` (2): 4, 32
- `src/driver/golden-a040.test.byn` (1): 6
- `src/driver/golden.byn` (23): 59, 522, 1362, 1887, 1889, 2184, 2215, 2281, 2654, 2928, 3050, 3208, 3227, 3344, 3444,
  3993, 4053, 4073, 4132, 4263, 4293, 4332, 4597
- `src/driver/goldenexport.byn` (10): 1922, 2724, 2769, 2803, 2899, 2943, 3048, 3088, 3132, 3167
- `src/driver/goldenprograms.byn` (9): 952, 1184, 2177, 2489, 2517, 2947, 3078, 3260, 3302
- `src/driver/goldenstage.byn` (4): 5, 32, 129, 141
- `src/driver/main.byn` (1): 667
- `src/driver/mutate-t29.test.byn` (4): 43, 69, 113, 156
- `src/driver/mutate.byn` (5): 239, 425, 1078, 1166, 1197
- `src/driver/mutate.test.byn` (1): 150
- `src/driver/ownership-t30h.test.byn` (2): 125, 130
- `src/driver/scaffold.byn` (3): 215, 313, 421
- `src/driver/test-interrupt.test.byn` (8): 58, 74, 93, 113, 144, 166, 180, 197
- `src/driver/test-pool.test.byn` (20): 52, 71, 75, 76, 87, 110, 128, 129, 169, 202, 222, 251, 275, 310, 352, 431,
  448, 481, 495, 514
- `src/driver/test-t29.test.byn` (2): 318, 330
- `src/driver/test-tempdir.test.byn` (3): 42, 105, 204
- `src/driver/test.byn` (5): 967, 1331, 1341, 1675, 1711
- `src/driver/walk-t29.test.byn` (3): 21, 46, 73
- `src/driver/walk.byn` (2): 26, 37
- `src/sabk/e2e.test.byn` (1): 118
- `src/sabk/macho/writer.test.byn` (1): 209
- `src/semantics/compile.byn` (1): 887
- `src/semantics/stdsource.byn` (4): 264, 1999, 2015, 2029
- `tests/cases/cli/McpShimTests/RelaysAReplyWhileStdinIsOpen/input.byn` (1): 14

**String positions (26 lines):** fix to `$"{Target.os}"` (or `Target.arch`):

- `src/semantics/compile.byn` (2): 98 (`var os = Target.os`, then compared with `is "linux" or …`), 115 (`??`)
- `src/semantics/effects.byn` (1): 459 (`c.target ?? Target.arch`)
- `src/driver/cc.byn` (4): 52 (`targetHostFrom(Target.os, for: Target.arch)`, two uses), 70, 76, 272 (`??`)
- `src/driver/cache.byn` (4): 296, 769 (`??`), 772 (`??` inside interpolation), 783 (conditional with a `string`)
- `src/driver/goldenexport.byn` (2): 108, 115 (`== $"{…}"`)
- `src/driver/test.byn` (1): 1103; `src/driver/doctor.byn` (2): 241, 261; `src/driver/scaffold.byn` (1): 330;
  `src/driver/deps.byn` (1): 258; `src/driver/dist.byn` (1): 376 — all `ccFindOnPath(…, for: Target.os)`
- `src/driver/test-t29.test.byn` (3): 164, 258, 275; `src/driver/cc-t29.test.byn` (2): 148, 152;
  `src/driver/cache-t29.test.byn` (2): 132, 136

**Test cases (3 lines, plus expected output):**

- `tests/cases/run/target-host.byn` 6, 10 (`Target.os == name` over a string list): fixed to `$"{…}" == name`, or
  rewritten over `Os.values`/`Arch.values`; its header comment ("compile-time strings") is updated.
- `tests/cases/diag/target-os-arch.byn` 5 (`Target.os == Target.arch`): now the `Os`/`Arch` type mismatch; its
  `.diag` and header comment are regenerated (BAYAN_UPDATE).

**Not edited (149 lines):** interpolations `{Target.os}` (`src/driver/goldenexport.byn` 117, 3396, 3407, 3411; the
11 `tests/parity/cli-target/*/main.byn`; their stdout is unchanged); `print(Target.os)` (`tests/cases/diag/target-os-arch.byn` 3,
4); `Target.osx` (`tests/cases/diag/target-unknown-member.*` and its five expected stderr/golden copies; the
message is unchanged) and `Target.oss` inside a test program string (`src/semantics/express2-t29.test.byn` 6);
comments (`src/semantics/compile.byn` 86, `src/semantics/ctx.byn` 739, `src/driver/runtime.byn` 39 and the rest);
`tests/inventory-019.tsv` 225; the content-addressed snapshots under `tests/cases/inputs/files/` (30 files) and
`tests/cases/cli/SelfhostDriverStage2FormatTests/CorpusFormatsAsCliApp-{2,3}/expected.tree`, which are frozen
format and parity inputs. `src/driver/runtime.byn` (the `BYN_HOST_OS`/`BYN_HOST_ARCH` macros, R22),
`src/emitter/cprint/expr.byn` 237 and `bootstrap/bayan.c` (R23) change with the implementation, not by `bayan fix`.

## Decisions

Answered 2026-12-11 by the owner (Neon's picks reviewed). OQ2–OQ5 and OQ7–OQ9 keep the option the draft already
described.

- **OQ1 Condition spelling: (c)** `enum Os`/`enum Arch` in all code (R19–R23, D2). One typed spelling for the
  target at run time and in `comptime if`; a typo is a type error everywhere, not only in a condition.
- **OQ2 Item placement: (a)** file top level only (R2). Smallest surface; per-target struct layouts and imports can
  come later without breaking code.
- **OQ3 Namesakes: (a)** same kind and full signature (R6, D4). A caller type-checks the same way on every target.
- **OQ4 `public` in a branch: (a)** only when available on the whole universe (R7). A package's API is the same on
  every target.
- **OQ5 C without `--target`: (a)** resolve the host at compile time, emit the taken branch only (R11, R12). Keeps
  L1: no foreign prototype reaches a C compiler.
- **OQ6 `@link(os:)` in a branch: (b)** allowed; a redundant `os:` is warning D9 that `bayan fix` and
  `bayan format` remove; a disjoint one is D6 (R9, R15). One place states the OS, and the redundant copy goes away
  by itself.
- **OQ7 Tests in a non-taken branch: (a)** checked, not run, counted as skipped (R14). A test cannot vanish silently.
- **OQ8 Effects per target: (a)** one effect set over all branches (R10). Callers need no per-target effect sets.
- **OQ9 Arch names: (a)** `.x64`, `.arm64`, `.wasm32`, the `--target` names (R19). One spelling (§0).

The value of `Target.os` on a C compiler with no Bayān target, now that `""` is not an `Os`: **Q1371 answered (a)**
2026-12-11 (owner, with Neon's pick): the C compile error of R22; `Os` and `Arch` hold only real targets.
