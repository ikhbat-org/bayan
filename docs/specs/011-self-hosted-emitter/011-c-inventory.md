# 011 K2 inventory: compiler extensions in the emitted C

Status: done
Release: 0.2.0
Sources: Q7, Q828, Q1040

R4. Every hit of the token regex in `csharp/tests/Bayan.Tests/CInventoryTests.cs` is one row of the table below, and every row has a hit; the test fails on either gap. Scope: `runtime/bayan-rt.{h,c}` as C, `csharp/Bayan.Backend.C/CEmitter.cs` and `src/emitter/cprint/*.byn` over their string literals only (interpolation holes removed; Q828). An `__attribute__((a, b))` list is one row per item. `alloca` and the other regex tokens without a row have no use. A site is a file and an anchor (Q1040): a quoted fragment that must match exactly one line of the file, the line of the hit; an anchor that matches no line or more than one is a test failure naming it, and a moved line is not. Since spec 019 T67 removed the C# compiler, `CEmitter.cs` is out of the scope and its rows are gone; the `cctx.byn` and `program.byn` rows that port them stay.

| Site | Token | Why it is needed |
|---|---|---|
| runtime/bayan-rt.h `#define BYN_NORETURN __attribute__` | `__attribute__((noreturn))` | Marks `BYN_NORETURN` panics so the compiler drops dead code after them. C11 replacement: `_Noreturn`. |
| runtime/bayan-rt.h `#define BYN_COLD __attribute__` | `__attribute__((cold))` | Marks `BYN_COLD` failure paths unlikely. C11 replacement: none needed, drop it (hint only). |
| runtime/bayan-rt.h `#define BYN_UNLIKELY(x) __builtin_expect` | `__builtin_expect` | `BYN_UNLIKELY` branch hint. C11 replacement: none needed, `#define BYN_UNLIKELY(x) (x)`. |
| runtime/bayan-rt.h `BYN_UNLIKELY(__builtin_add_overflow(a, b, &r)` | `__builtin_add_overflow` | Checked `+` traps on overflow. C11 replacement: range test before the add in unsigned arithmetic. |
| runtime/bayan-rt.h `BYN_UNLIKELY(__builtin_sub_overflow(a, b, &r)` | `__builtin_sub_overflow` | Checked `-` traps on overflow. C11 replacement: range test before the subtract. |
| runtime/bayan-rt.h `BYN_UNLIKELY(__builtin_mul_overflow(a, b, &r)` | `__builtin_mul_overflow` | Checked `*` traps on overflow. C11 replacement: division-based range test or a wider type. |
| runtime/bayan-rt.h `BYN_UNLIKELY(__builtin_sub_overflow((T)0, a, &r)` | `__builtin_sub_overflow` | Checked negation as `0 - a`. C11 replacement: `a == MIN` test. |
| runtime/bayan-rt.h `if (!__builtin_add_overflow(a, b, &r))` | `__builtin_add_overflow` | Saturating `+` needs the overflow flag. C11 replacement: as the checked `+` row. |
| runtime/bayan-rt.h `if (!__builtin_sub_overflow(a, b, &r))` | `__builtin_sub_overflow` | Saturating `-` needs the overflow flag. C11 replacement: as the checked `-` row. |
| runtime/bayan-rt.h `if (!__builtin_mul_overflow(a, b, &r))` | `__builtin_mul_overflow` | Saturating `*` needs the overflow flag. C11 replacement: as the checked `*` row. |
| runtime/bayan-rt.c `if (__builtin_mul_overflow(byn_str_count(s, x)` | `__builtin_mul_overflow` | `replaced` panics when its length overflows. C11 replacement: as the checked `*` row. |
| runtime/bayan-rt.c `if (__builtin_mul_overflow(byn_str_count(s, x)` | `__builtin_add_overflow` | `replaced` panics when its length overflows. C11 replacement: as the checked `+` row. |
| runtime/bayan-rt.c `__builtin_mul_overflow(n - 1, sep.len, &len)` | `__builtin_mul_overflow` | `joined` panics when its length overflows. C11 replacement: as the checked `*` row. |
| runtime/bayan-rt.c `__builtin_add_overflow(len, xs[i].len, &len)` | `__builtin_add_overflow` | `joined` panics when its length overflows. C11 replacement: as the checked `+` row. |
| runtime/bayan-rt.c `__builtin_mul_overflow(grown, elem_size, &bytes)` | `__builtin_mul_overflow` | `byn_list_reserve` panics when the byte size overflows. C11 replacement: as the checked `*` row. |
| runtime/bayan-rt.c `BYN_ASM_FN(byn_fiber_swap) /* x86-64 */` | `__asm__` | The x86-64 fiber switch (spec 027 T25, commit f9f436f7dc) saves and restores callee-saved registers and the stack pointer, which C cannot name. C11 replacement: none; a separate assembly file. |
| runtime/bayan-rt.c `BYN_ASM_FN(byn_fiber_swap) /* AArch64 */` | `__asm__` | The AArch64 fiber switch (spec 027 T25, commit f9f436f7dc), as the x86-64 row. C11 replacement: none; a separate assembly file. |
| runtime/bayan-rt.c `unsigned __int128 p = (unsigned __int128)x * y;` | `__int128` | The float engine's 64×64→128-bit product (`byn_fp_mul64`, `docs/float.md` F2), where `__SIZEOF_INT128__` is defined; first of the line's two hits (the type). C11 replacement: the 32-bit-halves product in the same function's `#else` branch, which `-DBYN_FP_PORTABLE_MUL` builds and `tests/float/engine.sh` tests. |
| runtime/bayan-rt.c `unsigned __int128 p = (unsigned __int128)x * y;` | `__int128` | The same line's second hit (the cast); as the row above. |
| runtime/bayan-rt.c `return x == 0 ? 0 : 64 - __builtin_clzll(x);` | `__builtin_clzll` | The float engine's bit length (`byn_fp_len64`), under `__GNUC__` or `__clang__`. C11 replacement: the shift loop in the same function's `#else` branch. |
| src/emitter/cprint/cctx.byn `"NULL", "asm",` | `asm` | Port of the `CEmitter.cs` reserved-identifier list; reserved word, not a use; no replacement needed. |
| src/emitter/cprint/cctx.byn `"typeof",` | `typeof` | Port of the `CEmitter.cs` reserved-identifier list; reserved word, not a use; no replacement needed. |
| src/emitter/cprint/program.byn `static __attribute__((unused)) void byn_w_error` | `__attribute__((unused))` | Port of the `CEmitter.cs` `__attribute__((unused))` on `byn_w_error`; same C11 replacement. |
| src/emitter/cprint/program.byn `({ps.finish()}) __asm__` | `__asm__` | An `extern c` function's prototype is declared under its mangled name and bound to its C symbol (`@cName` or its own name) by an asm label (spec §18; handoff 023 Q13). C11 replacement: none; a `#define` of the mangled name to the symbol, or prototypes under the C name. |
| src/emitter/cprint/data.byn `extern {ct} {name} __asm__` | `__asm__` | An `extern c` constant is declared under its mangled name and bound to C's global by an asm label (spec §18; handoff 023 Q13), as the prototype row. C11 replacement: none; as the prototype row. |
| src/emitter/cprint/split.byn `if text[0..end].endsWith(" __asm__")` | `__asm__` | Matches the `__asm__` label suffix on `extern c` prototypes when slicing per-unit C declarations (split-C cache); parser match, not an emitted extension. |

## Platform guards (not extensions, not checked by the regex)

Predefined macros the runtime and emitter test, listed for 012: `_WIN32` (15 in `bayan-rt.c`), `__wasi__`, `__APPLE__`, `__linux__`, `__GNUC__`, `__clang__` (`bayan-rt.h:17-25` selects the attribute and builtin spellings above).

## Direct libc calls in emitted C (012 T8, Q7)

The C that `CliApp.EmitC` gives for every `tests/cases/run` input (all three modes; a `*.test.byn` as `bayan test` builds it) calls these library functions directly, not through `byn_*`. They are rows for 012, not a fix: no emitted C changes (Q7). `SelfhostDriverT8Tests` (in SelfhostDriverInventoryTests.cs, named for the guard filter) fails on a call missing here or listed without a call.

- `abort`
- `atoi`
- `free`
- `malloc`
- `memcpy`
- `memmove`
- `strcmp`
