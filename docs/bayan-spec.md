# Bayān — Language Specification

Version: 0.6.0-dev (matches `bayan --version`)
Revisions applied: 0001–0036

> **Status:** normative for `bayan 0.5` unless a section says otherwise. It describes the language as designed; a `(not in 0.6)` or `(partial in 0.6: …)` tag marks what `bayan 0.5` does not implement yet.
> **Provisional text (rev 0023):** a section or item tagged `(not in 0.6)`, `(not in 0.x)`, `(partial in 0.6: …)` or `spec-only` describes a design, not a promise: building it may change it by revision at no compatibility cost (§19.4), and a conflict between provisional texts is resolved when the feature is built.
> **Syntax freeze (rev 0023):** no keyword, operator, clause or grammar form changes until 0.3.0 is released; revision 0024 (numeric conversions) is the last syntax change admitted.
> **Source files:** `.byn` · **CLI:** `bayan` · **Manifest:** `package.byn` · **Build script:** `build.byn`
> Code samples use C#-style highlighting because Bayan's surface syntax is C#-derived.

Bayan (بيان, "clarity, eloquent exposition") is a value-oriented, natively compiled language derived from C#. It has no runtime, no garbage collector (v1), and no exceptions.

---

## 0. Principles

1. **Performance is a feature.** No hidden costs: allocation, suspension and failure are always visible in the source or the tooling.
2. **Every keystroke carries meaning.** If the compiler can infer it reliably, don't type it; if it carries meaning, type it.
3. **Brief but complete.** One spelling per construct; free composition (the "keyword budget"). Three categories:
   - **Synonyms**, two spellings of one construct, are rejected: one is canonical, the other is an input form with a fix-it (§21.5). Exactly two documented exceptions exist, each from a closed token set, one-to-one in meaning, cost and effects, and normalized per project by `bayan format` from a `style` setting: the boolean spellings (§7.2) and the primitive spellings (§3.1).
   - **Paraphrases**, different compositions of the general grammar with the same meaning (`users except null` / `users.where(it is not null)`), are allowed.
   - **Ellipsis** (ḥadhf), omitting a part recoverable from local context (`it`, inferred types, target-typed `.member`), is allowed.

   Guards against drift: no synonyms in the lexicon; new syntax must have its own job, not re-spell an existing construct; paraphrases must be truly equivalent (same narrowing, cost and effects), and where two forms are not, the difference is a style note with no diagnostic code (`0..=n - 1` vs `0..n`, `p == Point { … }` vs `p is Point { … }`).
4. **Predictable.** Roots plus a closed set of patterns (ishtiqāq, §5).
5. **Elegant by default.** One formatter, one canonical form. Style defaults (`docs/bayan-style.md`) are configurable per project in `package.byn` (§19.2); grammar rules (§5) are not style and cannot be configured away.

> Round 2 §18: style is guidance applied by `bayan format`, configurable per project; "no options" contradicted it.
6. **Kind to the programmer.** Errors explain what, where, why and how to fix (§21).
7. **Instant feedback.** REPL, scripts and incremental builds under 100 ms.
8. **Joy is a requirement.**
9. **Checks are never a build-mode option.** Bounds, region, overflow, `if never`, `expects` and `requires` checks apply in every build. (rev 0022)
10. **Promise as little as possible.** Anything specified exactly is permanent; leave room where it costs nothing (§19.4).
11. **Bayan follows its own principles.** C# familiarity is a benefit, never a deciding reason.
12. **Head-first word order** (Arabic). Statements: the verb comes first and ḥāl modifiers follow (`defer failing`). Declarations: the kind comes first and modifiers follow (`struct unique`, `type distinct`, `union error`). Local bindings put the type first, like declarations (`Grams weight(Order order)`, §3.10), with `let`, `var` or `const` in front (`let Grams w`, L22).

> Round 3 §1, §28: "one form, one meaning" banned paraphrase and ellipsis along with synonyms; the new wording bans only synonyms, and head-first order gives every declaration and statement one shape. A third spelling pair would need the same three criteria, so none other qualifies.

---

## 1. The core on one page

| Area | Rule |
|---|---|
| Data | Structs only (value types). No classes, no inheritance, no `object`; there is no GC tier (revision 0019). |
| Syntax | Newlines end statements (no `;`). Attributes use `@`. Declaration keywords are head-first; declarations and local bindings are type-first. |
| Strings | `string` is an immutable, validated UTF-8 slice. `rune` is a 32-bit Unicode scalar. |
| Errors | `T f() fails E` in signatures; `Result<T, E>` as a type; `try` / `catch`; panics abort. |
| Effects | `uses alloc, suspend, net, …` on public functions; no `uses` clause means pure. Handlers are supplied with `provide`. |
| Bindings | `let Grams w = 0g` (immutable, default), `var` (mutable), `const` (compile-time). Parameters are immutable. |
| Parameters | Read-only by default (compiler chooses copy or reference); `ref` mutable borrow; `move` ownership transfer. Required parameters after the object take a particle (`from:`, `to:`, `at:`, …). |
| Typestate | One `states { … }` block in a struct; `Order.paid` is a type; `becomes` / `become` transition. |
| Memory | Stack, arenas, `Owned<T>`, `.rodata`. Allocators flow through `context`. Borrows are region-checked. |
| Naming | Types `PascalCase`; everything else `camelCase`. Casing encodes part of speech (§5). |
| Derivation | A closed set of patterns derives forms (`tryX`, `xInto`, `xOp`, `T.Builder`, …). |
| Generics | C# syntax, constraints checked at definition, monomorphized. |
| Async | Colorless: no `async` on declarations. Fibers start with `spawn` inside a `scope` block, which waits for all of them; `Io.Evented` (one worker in phase 1, one per core in phase 2), `Io.Blocking` and `Io.Simulated` run them; I/O through `context.Io` (§13; not in 0.4). (rev 0027, rev 0034) |
| Comptime | Ordinary Bayan run at compile time by the interpreter; deterministic and sandboxed. |
| Modules | A directory is a module. `import`. No cycles. Default visibility: module. |
| Safety | No undefined behavior outside `unsafe`. Taint tracking, `Secret<T>`, capability declarations. |
| Output | Native executables and libraries via C; WASM via clang `wasm32` (not in 0.6). |

Hello world:

```csharp
print("Salam, world!")
```

---

## 2. Lexical structure

### 2.1 Source text
- UTF-8, NFC-normalized identifiers. Arabic and other scripts are allowed in identifiers.
- **Bidi control characters (U+202A–U+202E, U+2066–U+2069) are errors outside string literals** (Trojan Source, CVE-2021-42574).
- Lint (off by default): identifiers mixing scripts (homoglyphs such as Cyrillic `а` in `pаypal`).

### 2.2 Comments
- `//` only. `/* */` is an input form, rewritten to `//` lines (BYN1804).
- `///` doc comments are **Markdown**. The first line is the summary (used by `$"{e}"` on errors and by the prose view). Fenced code blocks in doc comments run as tests.

> Round 3 §6: two comment forms were synonyms. Codes: BYN1804.

### 2.3 Literals

| Kind | Examples | Notes |
|---|---|---|
| Integer | `42`, `1_000_000`, `0xFF`, `0b1010` | **Untyped** until context gives a type; out-of-range is a compile error |
| Float | `3.14`, `1e5`, `2.5e-3` | `e` followed by a digit or sign is an exponent |
| Unit-suffixed | `5s`, `250ms`, `4KiB`, `100m` | Suffix must be an imported unit symbol; not allowed on hex/binary literals (§3.4) |
| Built-in suffixes | `u`, `l`, `ul`, `f`, `dec` | Reserved. C#'s `m`/`d` suffixes are retired; decimal is `1.50dec`, `40dec` (§3.1) |
| Rune | `'a'`, `'\n'`, `'\u{1F600}'` | 32-bit scalar; ASCII rune literals narrow to `u8` in comparisons |
| String | `"text"`, `"""raw multi-line"""` | Stored in `.rodata` |
| Interpolated | `$"total {x}"`, `$"{n, as: .hex}"` | Allocates, except when passed directly to a formatting sink (`print`, `log`, `panic`, `StrBuf.append`); specs are named arguments in the hole (§16.4) |
| Bytes | `b"text"` | Bytes, not text (§16.4; not in 0.6) |
| C string | `c"text"` | NUL-terminated, in `.rodata` (not in 0.6) |
| UTF-16 | `u16"text"` | For Windows `…W` APIs (not in 0.6) |
| Collection | `[1, 2, 3]`, `[]`, `[..a, ..b, 4]` | Target-typed (§6.3); with no target type, `[1, 2, 3]` is `i32[3]` on the stack |
| Map | `["alice": 500]`, `[]` | Target-typed; with no target type, `["k": "v"]` is `Map<string, string>` |
| Struct | `{ x: 1, y: 2 }` | Target-typed; only where a type is expected |
| Tuple | `(1, "a")`, `(x: 1, y: 2)` | |

> Round 2 §10, §11: field initialization uses `:`; an empty map is `[]` like every empty collection; untyped literals get a default type. Codes: BYN1841, BYN2426, BYN2427.

> Revision 0003 §3, §4: `b"…"` (not in 0.6) names bytes as bytes, and `$"…"` allocates unless a formatting sink takes it directly, so the allocation is visible. Codes: none.

An integer literal (or a negated one) that initializes an unannotated `var` takes the type of the variable's first constraining use in the same function, in bind order: an assignment to or from a typed value, a comparison or arithmetic with one, or an argument for a typed parameter. `var i = 0` followed by `while i < xs.length { i += 1 }` makes `i` an `i64`. Literals and other such `var`s do not constrain, so `var n = 0` followed by `n += 1` leaves `n` an `i32`. Only an integer type retypes the variable: when the first use is a float or a string, or there is none, it keeps the literal's default type (`i32` when it fits). A literal that does not fit the inferred type is the usual out-of-range error at the literal (`var n = 300` followed by `let u8 b = n` is BYN2313 on `300`). Bare literals never initialize a unit type or a distinct type (§3.4). `bayan types` shows the resolved types (`docs/typed-dump.md`).

### 2.4 Keywords

**Declarations:** `struct unique union enum open extensible interface extension derivation attribute error unit distinct type effect law import as public private static readonly required const let var embed extern unsafe`

The declaration-only keywords `error unit distinct open extensible type effect law derivation attribute embed` are **contextual**: they act as keywords only where a declaration form needs them (`union error E { … }`, `type X = …`) and are names everywhere else (locals, parameters, fields, functions, members, error variants, argument names): `let error = 3` and `struct S { i64 set }` are valid. Every other keyword, including all control-flow and expression keywords, is reserved and cannot be an identifier.

**Control:** `if else unless switch case default for in while do break continue return yield defer using context provide become`

`yield e` is the statement of a generator, a function declared `Seq<T>` (§7.4, revision 0029); to let other fibers run, a fiber calls `Fiber.yieldNow()` (§13).

**Errors & effects:** `fails fail try catch never requires uses because`

**Concurrency:** `async await` stay reserved and are not Bayān: in source they are an input form, BYN6803, whose help writes `scope { spawn … }` and `join()` (§13.8). The concurrency words `scope`, `shield`, `spawn` and `canceling` are contextual (below). (rev 0027)

**Expressions:** `is and or not except with move ref out this null true false comptime checked`

**Tests:** `test property fuzz model assert`

**Contextual words** (keywords only in one position, names everywhere else): `failing`, `panicking`, `canceling` after `defer` (§7.6); `scope`, `shield` at the start of a statement when followed by `{` or `( … ) {`, and `spawn` before a name on the same line (§13); `unlikely`, `never` after `if` (§7.2); `it` inside a lambda argument (§3.16) and a `requires` clause (§7.9); `bench`, `measure` in benchmarks (§20); `states` at the start of a member declaration when followed by `{`, and `becomes` after a parameter list (§3.17); `pattern` after `=` in a `const` declaration (§6.5); the effect names `alloc suspend net fs clock random env process console` inside a `uses` clause (§14); `rest` before a parameter's type (§8, §10); `expects` after a parameter list (§2.5, §7.9); `when` after a `switch` arm pattern (§6.5). The particles `from to until through at by for as with into` (§10) are labels, not keywords; `for`, `as` and `with` stay reserved and are allowed only in label position (`for:`). The C# primitive names `sbyte byte short ushort int uint long ulong nint nuint float double` are reserved in every project, whatever its `style.primitives` (§3.1).

**Reserved (no meaning yet; may not be used as identifiers):** `actor macro` (`select` left the list in 0.5.8: it is the `List` mapping member, §16; `ensures` is unreserved and `Gc`/`gc` are gone: no GC tier, revision 0019, round-4 batch 1; `law`, for v0.2 laws, and `effect`, for effect aliases (§14), left this list for the contextual declaration keywords; `become` left it for typestate, §3.17)

`flags`, `errdefer` and `delegate` are not keywords of the language, and `set`, `noalloc`, `nosuspend` and `suspends` left the list (note below). The lexer still reads each of them, and `foreach`, as a keyword token, only so the parser can give the teaching error (BYN1812, BYN4805, BYN1824, BYN6801; §21.5): `flags` and `set` are contextual, so they are names everywhere else; `errdefer`, `delegate`, `noalloc`, `nosuspend`, `suspends` and `foreach` are not, so none of them can be an identifier. `foreach`, `errdefer` and `delegate` in source get a teaching error with a fix (§21.5). `new` is accepted and removed by the formatter. `goto` does not exist.

> Round 2 §1, §6, §7, §8, §16, carried over: `flags`, `errdefer` and `delegate` are gone; `requires` and `assert` are keywords; the new statement words are contextual. Codes: BYN1044, BYN1812, BYN4805, BYN1824.

> Round 3 §2, §4, §7, §13, §14, §24, §28, O6: `set`, `noalloc`, `nosuspend` and `suspends` leave (`union error` absorbs `set`; `uses` replaces the effect words); `uses`, `because`, `except`, `provide`, `become`, `rest` and `fail` (Sūq review A2, §8) join; `states`, `becomes`, `pattern`, `effect` and the effect names are contextual so existing names keep working; the C# primitive names are reserved so no project can use one as an identifier. Codes: BYN6801.

### 2.5 Statement termination (waqf)

There is no `;`. `bayan format` strips trailing semicolons and splits same-line statements; the compiler rejects `;` with that fix-it (BYN1801).

| Waqf mark | Rule |
|---|---|
| مـ lāzim (mandatory stop) | A newline after a complete statement ends it |
| لا lā (forbidden stop) | The statement continues if the line ends with a binary operator, `,`, `=`, `=>` or `{`, or the break is inside `( )` or `[ ]` |
| وصل waṣl (joining) | The next line continues the statement if it starts with `.`, `?.`, `??`, `except`, `requires`, `expects`, `where`, `becomes`, `fails`, `uses`, `catch`, `&&`, `\|\|`, `and` or `or` |
| Never-join | A line starting with `(`, `[` or `-` always begins a new statement |

- **An unused non-void value is a compile error** (BYN3403), so every mis-split line is a diagnostic (`let x = a` newline `-b`). Discard on purpose with `let _ = f()`, or leave it out for a method marked `@discardable` (§4.4).
- `return`, `break`, `continue` and `fail` take their operand on the same line. A postfix modifier (`if`, `unless`) is on the same line as its statement (BYN1803).
- `else` follows `}` on the same line; `else` on a new line is rejected with a fix-it (BYN1802).
- A waṣl line is indented deeper than the line its statement starts on; one that is not draws a warning that `bayan format` fixes (BYN1902), except `catch` after a line ending in `}` and a struct-level `requires`.
- Comment lines are transparent to continuation. Outside `( )` and `[ ]`, a blank line always ends a statement; inside them, blank lines are ignored like other newlines.
- A struct literal in a control-flow head takes whole-condition parentheses (§7.2).
- **Separators:** declarations (fields, union cases, enum entries, states) are separated by newlines; a signature may continue on the next line with a `where`, `expects`, `uses`, `becomes` or `fails` clause. A one-line `union U { a, b }` is rejected and `bayan format` rewrites it (BYN1105). Entries in literals, argument lists, and parameter lists are separated by commas, with trailing commas accepted (Q1280; formatting per `docs/bayan-style.md`).

> Round 3 §3, O1: newline termination removes punctuation that carried no meaning; the unused-value error makes the newline rules safe. Codes: BYN1801, BYN1802, BYN1803, BYN1105, BYN3403.

> Revision 0002 items 1, 25: `expects` joins the clause order, and `fail` takes its operand like `return`, so it follows the same line rule. Round 4 §1, recorded by revision 0020 item 24: the order is `where` → `expects` → `uses` → `becomes` → `fails`, the order the clauses apply in (compile time, entry, running, success, failure), for declarations and function types alike. Codes: BYN1803, BYN1104.

---

## 3. Types

### 3.1 Primitives

| Canonical (`.sized`) | C# name (`.csharp`) | Notes |
|---|---|---|
| `i8 i16 i32 i64` | `sbyte short int long` | |
| `u8 u16 u32 u64` | `byte ushort uint ulong` | |
| `isize usize` | `nint nuint` | |
| `f32 f64` | `float double` | |
| `bool` | | |
| `rune` | | **32-bit Unicode scalar** (differs from C#); `char` is an input form |
| `string` | | UTF-8 slice, 16 bytes (pointer, length) |
| `never` | | Bottom type; see §3.9 |
| `dec` | | Decimal arithmetic type; `decimal` is not accepted (BYN9200, help "write `dec`") |

C# primitive names are accepted per project (`style.primitives: .sized | .csharp`, default `.sized`, §19.2), the second documented synonym exception (§0). The pairs map one to one; `bool` and `string` are shared. `char` (16-bit in C#; it stays the input form for `rune`), `decimal` and `object` have no equivalent and are not accepted. The compiler accepts both spellings and raises no diagnostic; `bayan format` normalizes each project to its spelling, and tooling (diagnostics, hover, generated docs, `bayan explain`, and `bayan expand` once it lands, §21.2) renders types in the reader's project style. The standard library, this spec's examples and the self-hosted compiler are written in `.sized`. Conversions read the same in both styles: `int(x)`, `int.tryFrom(x)`.

> Round 2 §15, round 3 §28: C# type names were input forms (BYN1030); round 3 makes them a per-project spelling because the mapping is closed, one-to-one and free of cost, and style is never compiler-enforced. Codes: none.

> Revision 0002 item 17: `bayan expand` is deferred until after v0.1, so this text says what it will show. Codes: none.

> Round 3 §10: `char` suggests C#'s 16-bit unit; `rune` names the scalar, and the `Runes` unit and `runeCount` follow it. Codes: BYN1831.

Lowercase type names are reserved for the language. C interop types: `c_int`, `c_long`, `c_char`, … (`c_long` follows the platform). BYN1030 is retired; the C# primitive names stay reserved words, so none can be declared as an identifier (revision 0001).

**`dec` (decimal arithmetic).**
- **Representation:** a 128-bit value with a .NET-compatible layout: a 96-bit unsigned integer coefficient (`0` to `2^96 - 1`, `79_228_162_514_264_337_593_543_950_335`), a sign bit, and a scale `0..=28` (divisor `10^scale`). The C ABI layout matches .NET `System.Decimal` and database numeric columns directly.
- **Literals and scale:** written with the `dec` suffix on an integer or decimal literal (`2.50dec`, `85dec`, `0.025dec`; no exponent, no hex or binary). Unsuffixed whole-number literals also adopt `dec` from their context (`let dec total = 0`, `price * 3`, Q1377); unsuffixed float literals do not. A literal preserves its written trailing fractional zeros in its scale: `1.50dec` has scale 2, prints `1.50` (`string(1.50dec)` is `"1.50"`), and compares equal to `1.5dec` (`1.50dec == 1.5dec` is `true`, and `<`, `<=`, `>`, `>=` compare numerical values). A literal with more than 28 fractional digits or a coefficient above `2^96 - 1` is a compile error.
- **Arithmetic, rounding and overflow:** `+`, `-`, `*`, `/`, `%` and unary `-` operate on `dec`. Addition and subtraction keep the larger of the operands' scales, multiplication adds scales, and division uses the scale needed for the quotient, each capped at 28; when a result exceeds 96 bits of coefficient or 28 fractional digits and can be brought in range by discarding fractional digits, it rounds once to nearest, ties to even. Overflow (a magnitude above `(2^96 - 1)` at scale 0) and division by zero trap in every build mode (§0, §17); `+% -% *%` and `+| -| *|` do not apply to `dec`.
- **Explicit rounding and formatting:** `x.rounded()` and `x.rounded(digits: n)` (`0..=28`, default `0`) round to nearest, ties away from zero, matching unit `rounded` and `Money.rounded()` (§3.4): for `let zakat = wealth * 0.025dec`, `zakat.rounded(digits: 2)` rounds to two decimal places with ties away from zero. `x.floor()` and `x.ceiling()` round toward `−∞` and `+∞` to scale 0. In interpolation, `{d, digits: n}` (`n >= 0`, Q1378) prints fixed decimal notation with exactly `n` fractional digits (rounding with ties away from zero when `n < scale`, omitting `.` when `n == 0`, and zero-padding trailing fractional digits when `n > scale`).
- **Conversions and parsing (§6.2):** integers convert to `dec` explicitly (`dec(n)`, infallible). `dec` converts to an integer explicitly (`i64(d)` truncates toward zero and traps when the truncated integer is out of range; `i64.tryFrom(d)` returns `i64?`, `null` when out of range or when `d` has a nonzero fractional part). `dec` converts to `f64` or `f32` explicitly (`f64(d)`, `f32(d)`), rounding the mathematical value once to nearest, ties to even. There is no `dec(x)` cast from `f32` or `f64`: `dec(0.1)` on an unsuffixed float literal is BYN2304 with a fix-it to `0.1dec`, and `dec(x)` on a runtime `f32` or `f64` (or a suffixed float literal) is BYN2304 with help naming `dec.fromF64(x, digits: n)` and no fix-it (Q1376). `dec.fromF64(x, digits: n)` (`digits` in `0..=28`) converts a finite `f64` rounded to `digits` fractional places (nearest, ties to even) and traps on `nan`, `±inf` or an out-of-range value; `dec.tryFromF64(x, digits: n)` returns `dec?` (`null` where `fromF64` would trap). `dec.tryParse(text)` returns `dec?`: an optional `-`, one or more digits, and an optional `.` followed by one or more digits (up to 28 fractional digits, no exponent, no `_`, no spaces), preserving the written scale. `dec` is not a `Map` key (§3.5, BYN2433). (rev 0024)

### 3.2 Strings
- Always **valid UTF-8** and immutable; a string borrows its bytes (a literal, a request body, a slice) or owns them. Decoding is a codec (§16.4): `Utf8.tryDecode(bytes)` returns `string?`; `try Utf8.decode(bytes)` fails `Utf8Error`. There is no `fromUtf8`, and `string(bytes)` formats the bytes (`[104, 105]`), it never decodes.
  - Both take a `ReadOnlySpan<u8>`. Decoding validates without copying: when the input bytes are borrowed, the resulting `string` borrows them too, so decode-to-validate allocates nothing. An empty span decodes to `""`. Overlong forms, surrogates, code points above U+10FFFF and truncated sequences are invalid (law L010).
  - `Utf8Error` is a built-in `union error` with one variant, `invalidSequence`. `try Utf8.decode(bytes)` reports the byte offset of the first invalid sequence through `Utf8Error` (`[0x68, 0xC0, 0x80]` gives 1).
  - `Utf8.decode(bytes, invalid: .replace)` is the lossy form: each invalid sequence becomes U+FFFD, and it never fails. Other text encodings are codecs in `kit` (`try Latin1.decode(bytes)`, spec-only).
- `string(n, as: .hex)` on every integer type returns lowercase hexadecimal with no prefix and no leading zeros (`255` gives `"ff"`, `0` gives `"0"`), allocated from `context.allocator`; `.binary`, `.octal` and `.decimal` (the default) are the other `Radix` cases (§6.2). With `.hex`, a negative value prints its two's-complement bits at the type's width (an `i8` holding `-1` gives `"ff"`). Format specifiers are in §6.6.
- **Bytes to hex or base64 text** are codecs with static `encode` and `decode`, like `Html.escape`: `Hex.encode(digest)`, `try Hex.decode(text)`, `Base64.encode(bytes)`, `try Base64.decode(text)`; `decode` fails with a codec error. `string(x, as: Radix)` is for integers only.
- **Sizes:** `s.length` is the byte length (O(1)); `s.runeCount` counts scalars (O(n)); `s.runes` and `Unicode.graphemes(s)` (`import std.text`, §16.4) iterate scalars and grapheme clusters. Both counts are plain `i64` (§3.4).
- **Copying:** `s.copy()` returns an independent copy from `context.allocator` (`uses alloc`); `s.copy(to: arena)` copies into the given allocator, as collections do (§16). It is the fix when a borrowed string must outlive its region (§9.4).
- **No single-index indexer.** `s[i]` is a compile error with fix-its: `s.bytes[i]`, `s.runes.take(n)`, range slicing.
- All offsets are **byte offsets**, as ranges are everywhere (§6.1). `s[a..b]` slices by byte offset and panics off a rune boundary. `s.runes.take(n)`, `skip`, `takeLast` count runes.
- **Searching** returns byte positions or `bool`: `contains`, `startsWith`, `endsWith`, `position(x)` (`i64?`), `lastPosition(x)`, `count(x)` (§16.4).
- **Splitting** is lazy and returns views: `parts(by: ',')`, `parts(by: ", ", limit: 2)`, `lines`.
- **Copies** (`-ed`; new text is allocated from `context.allocator`, so it `uses alloc`): `lowercased()`, `uppercased()`, `replaced(a, by: b)`, `padded(to: n, by: c)`, `repeated(n)`. A sub-range result (`trimmed()`, `parts`, slices) is a borrowed view and never allocates (§16.4).
- **No `+` on strings**, constants included. Concatenate with interpolation (`$"{a}{b}"`), `[a, b, c].joined(by: "")`, `Path.join`, or `StrBuf` in loops. `a + b` on strings is an input form rewritten to interpolation (§21.5).
- `==` is **ordinal**; `a.equals(b, as: .caseless)`; there is no ambient culture, and culture-aware comparison is only through `kit.intl` (`Collator(for: culture)`, §16.4).
- `s.utf16` is a view of UTF-16 code units (`u16`), beside `s.runes` and `s.bytes`; `s.utf16.copy()` returns an owned `List<u16>` (`uses alloc`), and `try Utf16.decode(units)` decodes a `ReadOnlySpan<u16>` (a codec in `std.text`). `string16` exists for UTF-16 interop; nul-terminated UTF-16 for FFI is in §18.
- Raw strings: `"""…"""`.
- (not in 0.6: `graphemes` and the other `std.text` members as members of `string` (`import std.text` has them on `Text`, §16.4), and `Collator`, `truncated`, encodings other than UTF-8, …; §16.4 lists the scope)

> Round 2 §12: `+` on strings hid allocation. Codes: BYN2414, BYN2805.

> Round 3 §10, deliverable 4, O2: `length` is the one size name everywhere (bytes for strings, the O(1) answer); `runeCount` names the O(n) count. Codes: BYN1831.

> Sūq review A5: one copy verb for strings and collections; `$"{s}"` copied only as a side effect of formatting.

> Round 3 §12, §27, O13, O14: `toHex()` and `toUtf16()` spelled conversions with the `to` particle; a radix is an option of the `string(x)` conversion, UTF-16 is a view like `runes` and `bytes`, decoding uses the A7 constructor forms, and byte-to-text encodings are codecs like `Html.escape`. Codes: BYN2801, BYN5014.

> Revision 0003 §1, §3, §4: decoding is a codec like `Hex`, so `string(x)` means one thing in generic and concrete code; members follow the naming rules of GRAMMAR §1 (`position`, `parts`, `-ed` copies). Codes: BYN2801.

### 3.3 Symbols
`Symbol` is an interned identifier (4-byte ID). Equality and hashing use the ID; **ordering uses the text** (UTF-8 bytes = code-point order). String literals convert to `Symbol` at compile time (interned table in `.rodata`).

**Supported subset (spec 008).**

```csharp
struct MemberKey {
    i32 owner
    Symbol name
}

Symbol readName(string src, from i64 start, until i64 end) uses alloc {
    return Symbol.intern(src[start..end])
}

void main() {
    let Map<Symbol, i32> keywords = ["let": 1, "var": 2]
    var Map<MemberKey, i32> members = []
    let name = readName("let x", from: 0, until: 3)
    if keywords.contains(name) {
        members[MemberKey { owner: 1, name: name }] = keywords[name]
    }
    for (key, value) in members {
        print($"{key.name} {value}")      // let 1
    }
}
```

- **The type:** `Symbol` is a built-in 4-byte value, copyable (not `unique`) and not a borrow. It is defaultable; the default is the symbol of `""`. It displays as `core.Symbol` in diagnostics and `bayan types`. A declaration named `Symbol` in your own module wins inside that module, as for every `core` name (§19.1), with a warning at the declaration (BYN2912); string literals and compiler lowering still bind to `core.Symbol`.
- **Comparison:** `==` and `!=` compare IDs, in O(1). `<`, `<=`, `>` and `>=` compare the texts by UTF-8 bytes, as for `string`, so the order does not depend on the order of interning.
- **Literals:** a string literal without interpolation (plain or raw) where `Symbol` is expected (a typed `let`/`var`/`const`, an argument, a `return`, a field initializer, a collection or map literal element or key, the other operand of a comparison with a `Symbol`) is a `Symbol` fixed at compile time. The program holds one table of the distinct literal texts in `.rodata`, sorted by UTF-8 bytes with `""` first. Any other `string` where a `Symbol` is expected (a local, a parameter, a slice, an interpolated string, a call result, also through `Symbol?` or a generic argument) is BYN2435 with a fix to `Symbol.intern(…)`.
- **Interning:** `Symbol Symbol.intern(string text)` returns the symbol for `text`; a text equal to a literal's gets the literal's symbol. A new text is copied into storage the runtime owns until the program exits, so the result borrows nothing. Interning allocates from the runtime's general allocator, never `context.allocator`: `Symbol.intern` is `uses alloc` (BYN6003 on a public caller without it), it is restricted in a panic handler (BYN4604), and the table is never freed, so a program that interns untrusted text keeps it for the whole run.
- **Text:** `sym.text` is a `string` that borrows nothing and allocates nothing; `$"{sym}"` writes the text, and a `Map` holding symbols formats them as their texts. There is no other conversion: no cast between `Symbol` and `string` or an integer, and no ID member (BYN2021). IDs are not observable, so they may change between versions.
- **Keys:** a `Symbol` hashes its ID; `Map<Symbol, V>` and composite keys with `Symbol` parts are §3.5's keys. A program that uses no `Symbol` emits and links none of the table.
- (not in 0.6: freeing interned text, several independent tables, `const` arrays of `Symbol` and `Symbol` in static data beyond literals (BYN2317), interning from several threads (the table is single-threaded, §13))
- Laws: L015 "Interning is identity on text", L016 "Equal keys are one entry" (revision 0013 item 6). Codes: BYN2435. Questions 371–381.

**Self-hosting gaps** (what spec 009's port must work around):
- No `const` symbol arrays: a keyword table is a `Map<Symbol, TokenKind>` literal built at start-up.
- No `Set<T>`: a set of names is a `Map<Symbol, bool>`.
- No stored lambdas keyed by symbol (`Map<Symbol, () -> void>` is BYN9207, §3.16): key a `Map<Symbol, i32>` and switch on the value.
- A lambda cannot capture a `Map` (BYN3223): pass the symbol table as a parameter.

### 3.4 Units and distinct types (partial in 0.6: no `Money` type)

```csharp
unit Seconds(s): i64             // name, literal symbol, storage
unit Milliseconds(ms) = 1000 us
unit Bytes(B): i64
unit KiB(KiB) = 1024 B
unit Cents: i64                  // no symbol

type distinct UserId = i64       // a unit without arithmetic
```

- The unit name is the type; the symbol is the literal suffix.
- **Declarations.** A base unit is `unit Name(sym): S` or `unit Name: S`, where `S` is an integer type, signed or unsigned; any other storage type is BYN2333, and the name is `PascalCase` (BYN5203, §5.1). A scaled unit is `unit Name(sym) = N sym2` or `unit Name = N sym2`, where `N` is a positive integer constant above 1 and `sym2` is the symbol of a unit already in the family; a factor that is not, a scale that does not fit `S`, an unknown right-hand symbol or a cyclic declaration is BYN2334. A family's finest unit is always its base, and a derived unit has a symbol only when it declares one. A compound right-hand side (`unit Speed = Meters / Seconds`) is BYN9200. `unit` is a contextual keyword and stays a valid identifier elsewhere (`let unit = 1`). A unit type is a copyable value with the size and runtime representation of `S`.
- **Literals.** A decimal integer literal followed by a visible unit symbol (`5s`, `250ms`, `4KiB`) is a value of that unit; the symbol is visible from `core`, the current module or an explicit import. An unknown symbol is BYN2331; a suffix on a hexadecimal or binary literal is BYN1034; a suffix on a float literal is BYN2343, whose help names a finer whole-number rewrite (`1.5s` → `1500ms`). A literal outside `S`'s range is BYN2313. The built-in suffixes stay reserved (§2.3): a unit that declares one of their symbols, a `core` time-unit symbol (`unit Spins(s): i64`) or a symbol another visible unit already has is BYN2332, reported at the declaration or at the import that brings the clash in; `µs` (U+00B5 and U+03BC) counts as `us`. A literal with suffix `m` when no visible unit has that symbol is BYN2344; `1d` is BYN2803.
- Mismatched units are compile errors. Conversion is implicit **only toward finer units** (`2s + 500ms` is `Milliseconds 2500`). A unit `A` is finer than `B` in the same family when `A`'s scale divides `B`'s and they differ; conversion, arithmetic and rounding all use this order, so every factor is an exact integer. Two members of a branching family whose scales do not divide (`unit Two(tw) = 2 b`, `unit Three(th) = 3 b`) do not convert or combine: each converts to the base, or to any common finer member, and they meet there. Converting to a coarser unit is explicit and names the rounding with a type argument that is always written (a missing one is BYN2703): `t.floor<Seconds>()`, `t.ceiling<Seconds>()`, `t.rounded<Seconds>()` (nearest, ties away from zero). A target that is not a coarser unit of the receiver's family is BYN2345. An implicit coarser conversion is BYN2347; a constant conversion that overflows is BYN2314, and a runtime one traps in every build mode (§0, §17).
- Wrap and unwrap with conversions: `Seconds(raw)`, `i64(t)` (§6.2). `U(x)` wraps any `x` that converts implicitly to `S`, and converts a coarser family member with the checked multiply; a finer or unordered member is BYN2347 with the rounding help, and any other operand is BYN2304. `T(u)` unwraps only when `T` is exactly `S` (`i32(Seconds(42))` is BYN2304). **A bare literal never takes a unit, `0` included:** `let Grams w = 0` is an error with a fix-it to `0g`, or to `Name(0)` when the unit has no symbol (BYN2346). The same error covers a bare constant beside a unit anywhere: `2s + 500`, `2s == 0`, `t += 1`. Likewise for distinct types: `let ParcelId id = 0` is an error; write `ParcelId(0)` (BYN2353).
- **Arithmetic.** Two values of one family support `+`, `-`, `==`, `!=`, `<`, `<=`, `>`, `>=`; the coarser operand converts to the finer, and `+` and `-` return the finer unit. Unary `-` needs a signed storage type. An integer scalar multiplies on either side (`3 * 250ms`, `250ms * 3`), and dividing two values of one family, after the coarser converts, yields the storage type's plain integer (`1s / 250ms` is `4`). `+=` and `-=` take a same-or-coarser right side. Multiplying two unit values, `u / n`, `%` on units and `*=` are BYN2404, as is any operator across families. All unit arithmetic is pure, never allocates, and traps on overflow and division by zero in every build mode (§0, §17).
- A unit formats as its value plus its symbol (`524288 B`), or as its value alone when it declares none (`Cents(50)` is `50`); `size.rounded<KiB>()` converts for display (`512 KiB`). There is no separate `convert` member.
- A unit type is a `Map` key (§3.5), and a module-level `const` may hold a unit value given by a unit literal or a constant unit expression; a `const` unit array is still BYN2317.
- Quantities are dimensionless: `i32 qty`, and `i32 × Grams → Grams`.
- Units are erased at runtime.
- Counts are plain `i64`: `s.length`, `s.runeCount` and collection `length`. The `Bytes` and `Runes` units apply only to slice offsets.
- Units do not model money: `Money` is a struct with a currency field. Adding mixed currencies traps like integer overflow (`currency mismatch`); `tryAdd` and `add(…) fails` exist for code that expects it. `price.rounded()` rounds to the currency's minor unit.
- Real uses of the roundings: billing per started minute (`ceiling`), carrier weight brackets per started kilogram (`weight.ceiling<Kilograms>()`), a `Retry-After` header in whole seconds (`wait.ceiling<Seconds>()`, never early), and countdown display (`elapsed.floor<Seconds>()`).

> Round 3 §2, §8, O2, O7, O9: head-first `type distinct`; a bare `0` hid which unit was meant; implicit coarsening lost precision silently, and a type argument names the rounding where `round(to:)` took a value; counts stay plain so `requires it.runeCount in 8..=128` needs no unit literal. Codes: BYN1822, BYN2346, BYN2353, BYN2347.

### 3.5 Arrays, spans, collections
- `T[N]`: fixed-size inline array (a value). Constant out-of-range indexes are compile errors.
- `Span<T>`: a borrowed view (pointer, length) whose elements may be assigned.
- `ReadOnlySpan<T>`: a borrowed view whose elements cannot be assigned. `Span<T>` → `ReadOnlySpan<T>` is implicit. `string.bytes` is a `ReadOnlySpan<u8>`, so strings stay immutable and valid UTF-8. A `Span<T>` parameter never written through gets lint BYN3902 ("use `ReadOnlySpan<T>`").
- `List<T>`, `Deque<T>`, `Map<K, V>`, `Set<T>`, `Pool<T>`, `Ring<T, const i32 N>`, `NonEmpty<T>`: standard library, allocator-backed (API: §16) (partial in 0.6: `List` and `Map` only).
- `Map` **preserves insertion order** and is the only hash map. `HashMap<K, V>` is BYN9208 with a fix to `Map<K, V>`, wherever a type is written; the type is then read as `Map<K, V>`, so it is reported once (spec 008). An unordered `HashMap` would iterate in seed order; whether to add one later is Question 371.
- **`Map` keys:** an integer type, a unit type (§3.4, `Duration` included), `rune`, `bool`, `string`, a plain enum, `Symbol` (§3.3), a tuple whose elements are all keys, or a struct whose fields are all keys and which is not `@noEquality`. Two keys are equal when `==` says so (§6.7). A struct or tuple that is not a key is BYN2434, naming the first field or element that rules it out and its type; any other key type (a float, an optional, an enum with data, a collection, `Uptime` (§16.5)) is BYN2433. A type parameter used as a key is checked at each instantiation. A key hashes its value only: a `Symbol` its ID, a `string` its text, a tuple or struct its parts in declaration order, never padding bytes, so two `==` keys built apart are one entry.
- `xs.appendAll(items)` appends a `ReadOnlySpan<T>` (a `List<T>` argument converts): one growth to `xs.length + items.length`, then one bulk copy; items read from `xs` itself are correct. Elements that own memory are BYN3224, as `copy()`.
- `xs.reserve(n)` makes room for `n` more elements (capacity `>= xs.length + n`, as Rust's `Vec::reserve`), so that many appends keep the buffer in place; a negative `n` panics (`reserve with a negative count`).
- `xs.remove(from: start, until: end)` removes the elements in `[start, end)` and keeps the order of the rest; `xs.remove(from: start, through: end)` includes `end`; `xs.remove(at: range)` takes a range. `start > end` or `end > xs.length` panics (`slice out of range`). Like `append` and `removeLast`, they are structural modifications (§9.4 rule 5).
- A module-level `const T[N]` with literal or constant elements is static data in `.rodata` when `T` is a number type, `bool`, `rune` or `string` (`const string[2] names = ["a", "b"]`); it can be indexed, iterated and asked its `.length`. Any other module-level `const` array is BYN2317.
- **Typed indices (opt-in; not in 0.5: `List<T, I>` is BYN2703 and there is no `Index` type).** There are no automatic `T.Count` or `T.Index` types. A collection may take an index type as a second parameter, keyed by the collection rather than the element type, so parallel arrays share one:

  ```csharp
  type distinct RowId = Index

  let List<string, RowId> names = …
  let List<Money, RowId> prices = …
  for i in names.indices {       // i: RowId
      print(names[i], prices[i])
  }
  ```

  Plain `List<T>` keeps plain `Index`, and `0..xs.length` works as before. Typed collections expose `.indices`; `xs[^1]` resolves against the collection's own index type. Indexing with another index type is an error (BYN2418, spec-only).

> Round 3 §9: typed indices catch mixed-up indices in parallel arrays without imposing a type per element type. Codes: BYN2418.
- **`StrBuf`** is the string builder and the target of every `xInto(ref StrBuf)` (§5.2): `StrBuf(capacity: n)` allocates from `context.allocator`; `StrBuf.over(stackalloc u8[n] uninit)` uses the stack first and spills to the allocator only if outgrown; `append(x)`, `append($"…")` (interpolation writes straight into the buffer), `appendRepeated(c, by: n)`; `buf.view` is a borrowed string view, no allocation; `buf.finish()` returns the text as a loan on the buffer, without copying (revision 0018). The buffer stays usable: `append` and `appendRepeated` keep text taken earlier valid, because growth moves to a fresh block and leaves the old one. While a string from `view` or `finish()` is live, `clear` and `insert` (BYN3323) and `take` (BYN3324) are refused (partial in 0.6: `StrBuf.over` takes a plain `stackalloc u8[n]`; `uninit` is not in 0.5, §9.5).

> Round 2 §11, §12, §15: `append` replaces `add` on ordered collections; `finish()` and `view` replace `asString()`; C# type names are accepted in type positions (BYN1030 is retired). Codes: none. Round 3 deliverable 4 restores `length` as the size name.
- Every allocator-backed collection (`List`, `Map`, `Set`, `Pool`) and `StrBuf` is **`unique`** (§3.11): assigning or storing one moves it, and a copy is explicit, `xs.copy()`. Reading without owning goes through `ReadOnlySpan<T>`, a read-only parameter or `ref`.
- Hashing is **seeded** by default (hash-flooding resistance); tests use a fixed seed.

### 3.6 Optionals
`T?` for any type. References are non-null; `null` is the literal for "none" of an optional. `??`, `?.`, `is null` / `is not null` (with narrowing, §7.2) and `?? return/break/continue` apply. A call's non-null result is bound with `let order = db.find(id) ?? return .notFound`, not `is { } order`.

> Round 2 §4: one null-check spelling; `x == null` is an input form. Codes: BYN2804.

**Optional chaining `?.`** (LLM-oracle handoff B1):

```csharp
let label = order?.coupon?.code ?? "none"     // string? flattens; `??` yields string
let total = order?.discounted(try loadRate()) // loadRate() runs only if `order` is non-null
cart?.add(item)                               // error: `add` takes `ref this`
let c = order?.coupon                         // BYN2921 if `order` is known non-null
```

1. `a?.m` evaluates `a` once. If it is null, the rest of the postfix chain and its arguments are skipped and the result is null.
2. The result is `U?`; a member of type `V?` yields `V?`, not `V??` (flatten).
3. `?.` through a `ref this` member is an error: mutation stays visible (`if a is not null { a.add(x) }`). A `void` member without `ref this` is allowed as a statement.
4. `try` covers the whole postfix chain including `?.` (§8). `?.` is a waṣl token (§2.5): no whitespace around it.
5. A `?.` on a receiver that is provably non-null is BYN2921 (warning, fix-it to `.`).

### 3.6a Typed holes
`???` is a primary expression that stands in for an unfinished expression. The lexer reads a maximal run of `?`: one is `?` (or `?.` when not before a digit), two is `??` (or `??=`), three is the `???` hole token, and four or more is a lexer error (BYN1003).

A hole takes the type expected by its context (return type, parameter type, declared initializer type, `bool` for a condition, or the target's type for an assignment), or the error/unknown type when none is known, suppressing cascading errors downstream. Every hole reports error BYN2365 with the expected type (or `a value` when none is known), so `check`, `build`, `run`, `test` and `dist` all fail. `bayan check --allow-holes` exits 0 when holes are the only errors (D4). A typed hole is distinct from `todo(…)`, which is a test's pending marker (§20).

### 3.7 Tuples
C# value tuples with named elements and deconstruction: `(Cents share, i32 extra)`.

> Round 2 §15: C# type names are accepted in type positions (BYN1030 is retired). Codes: none.

### 3.8 Results
`Result<T, E>` is a standard-library union (§3.12): a tag plus the larger of the value and the error payload, inline. `fails` desugars onto `Result`. Every error variant in a program has a unique compile-time number, so merging error sets is free.

> Round 2 §1: `Result` and `never` are stdlib unions.

### 3.9 `never`
The empty union in the standard library. Returned by `panic`, `fatal`, `exit` and infinite loops. A `never` expression fits any position (`catch`, `??`, switch arms); code after it is reported unreachable. `fatal` and `exit` are linted as errors in packages that are not `kind: .app`.

A `never` function may declare `fails`: `never stop() fails StopError { … }`. A call of it may fail and never returns normally, so `try stop()` propagates the error and nothing after it on the success path runs. The failing path of a `try` or `catch` on such a call starts from the state before the call (Q1287 (b)): a local moved before the call is moved in the handler (BYN3203), and the code after `stop() catch {}` is reachable. (revised 2026-12-04)

> Round 2 §1, §10: `never` is the empty union; manifest fields use `:`.

### 3.10 Structs

```csharp
/// An order placed by a buyer.
@derive(Id, Builder, Patch)
public struct Order : IEquatable<Order>, IJsonEncode {
    public required BuyerId buyer
    public OrderStatus status = .submitted
    List<OrderItem> items                        // module-visible

    public Money total => items.sumBy(it.price * it.units)   // properties take no `uses` clause
    public bool isEmpty => items.isEmpty

    public Order(BuyerId buyer) {
        this.buyer = buyer
        items = List<OrderItem>()
    }

    public void ship(ref this) fails OrderError {
        fail .alreadyShipped if status is .shipped
        fail .empty if isEmpty
        status = .shipped
    }
}
```

- Fields, the `states` block (§3.17), events, properties, constructors, methods, operators, indexers, static members. The order is the style order (`docs/bayan-style.md`).
- **Field visibility (O11).** A public field is readable anywhere. A field of a struct that has a `requires` rule, a `states` block or the `@sealed` attribute (§4.4) is writable only from the struct's own `ref this` methods or through `with` (§6.4), which re-checks `requires`. This matches `{ get; private set; }` and keeps `requires` and typestate invariants in one place. Writing it elsewhere is BYN3105, whose message names the reason. A plain data struct allows direct field writes everywhere (`modes[depth].braceDepth += 1`).
- **A stored function field is named with a noun for its role** (`handler`, `pricer`, `formatter`), never `onX`. Events are past participles or adjectives (`placed`, `low`, §16). BYN5015 (plan).
- **Type first.** Fields, parameters and return types put the type first (`Sku sku`, `Grams weight(Order order)`); `void` marks a function that returns nothing; visibility (`public`, `static`) leads the whole declaration. A computed property takes a type like a field: `public bool isEmpty => lines.isEmpty`. Union and state payloads follow the same order (`timeout(Duration after)`). The name-first forms `f() -> T`, `f(x: T)`, field `x: T`, payload `case(x: T)`, local `let x: T` and loop `for x: T in e` are input forms (BYN1821). Local and loop bindings put the type first too, after their keyword: `let Grams w = 0g`, `for Item item in items` (§7.1, L22).
- **The receiver.** `this` is the receiver parameter's name; its type is the enclosing struct and is elided. Not written: read-only, any state. `this is .shipped`: read-only, only in that state (§3.17). `ref this`: mutating, any state. `ref this is .placed`: mutating, only in that state.
- **Members are read-only by default.** A member that modifies `this` declares `ref this` as its first parameter (Form V, §5.2); see §10 for the call-site rules.
- `required` fields must be set at construction. Definite assignment as in C#.
- The fields of a struct literal are evaluated in the order they are written, whatever order they are declared in (Q1324).
- A type is **defaultable** only if every field has a default and the type is not `@noDefault`.
- Equality, hashing and debug formatting are derived automatically for every struct whose fields support them (override with `@equality(by: .id)`; opt out of `==` with `@noEquality`, §6.7).
- Structs have **no default `format()`**; see §6.6.
- **A namespace struct** has at least one member and only `static` members (`Json`, `Utf8`, `Hex`): it groups functions and is never constructed. A struct with no members is an ordinary struct and is constructible (`Marker {}`). `Json {}` and `Json()` are BYN2208 (Q1315), and so are the built-in ones (`Hex {}`, `Fs()`). (revision 0028)

> Round 2 §9, §2, §13: mutation is declared with `ref this`, not inferred; `@noEquality` is the opt-out; display is never implicit. Codes: BYN3113, BYN3115.

> Round 3 §2, revised 2026-10-22: names first was meant only for local bindings (§7.1), where `let`/`var` lead; declarations keep round 2's type-first order. Codes: BYN1821.

> Round 3 §26, §12, O11: a field-shaped member needs no `{ get }`, events are `Event<T>` fields named for what happened, and a public field writable from anywhere would bypass `requires` and state checks. Revision 0007: plain data has no invariant to protect, so only structs with `requires`, states or `@sealed` restrict writes. Codes: BYN3105, BYN5015 (plan).
- `embed T` promotes the embedded struct's fields and methods; the embedded value sits at offset 0 (not in 0.6).
- No implementation inheritance (there is no GC tier).

### 3.11 Move-only types
`struct unique` cannot be copied; use `move`. Cleanup is derived (disposes fields in reverse declaration order) and runs exactly once, at scope end or by the final owner. A `struct unique` may declare `void dispose(move this)`: it runs once, replaces derived cleanup, then fields still owned are disposed in reverse order.

- `unique` is for resources (`File`, `Socket`, `Transaction`, `Lock`). Plain data types (orders, lines) are never declared `unique`. `unique` is unrelated to `const`, and a `unique` type cannot be `const` (BYN3225).

- **A type with a `unique` part is `unique`.** A struct with a `unique` field, a union with a `unique` payload, and a tuple, array or optional of a `unique` type are all `unique`, without being declared so. A struct holding a `List` or a `SecretKey` is therefore move-only. The explicit `struct unique` stays for raw resources, whose fields are not `unique` themselves (a C handle, a file descriptor). A struct holding a mutable reference (`Span<T>`, a `ref` field) is `unique` the same way (§9.4); one holding only read-only references (`ReadOnlySpan<T>`) copies freely.
- **Deep values.** Disposing a value of a recursive type (`struct Node { List<Node> kids }`, `Owned<Link>? next`) uses a bounded amount of stack, whatever its depth. Past a depth the implementation chooses, a `List`, `Map` or `Owned` box is disposed after the parts around it, so the order above holds only down to that depth. A type that holds itself through an `Owned<dyn I>`, a `Result` or an error payload is disposed one stack level per level (Q1413).
- Owning values never copy implicitly. An implicit copy of a `unique` value is a compile error (BYN3223) whose fixes are `move x`, `x.copy()` (when the type has one; `Map` and `StrBuf` name the allocator, `m.copy(to: arena)`) or passing it by `ref`.

> Round 3 §2: head-first `struct unique`; `unique` is the move-only marker, kept apart from `const`. Codes: BYN1822, BYN3225.

> Sūq review A7 (F-12, F-14): the inference already implemented for collections extends to every `unique` field; copies are always explicit. Codes: BYN3223.

### 3.12 Unions

```csharp
union Shape {
    circle(f32 r)
    rect(f32 w, f32 h)
}
union PaymentResult {
    approved(string transactionId)
    declined
    pending
}
union OrderStatus {
    pending
    paid

    bool isFinal => this is .paid
}
union Mode {
    read = 1
    write = 2
}
```

- `union` and `union error` share one grammar; `error` only allows use in `fails` clauses and `catch switch` (§8).
- Case names are **camelCase**. A payload-free union is the enum form; cases may carry data.
- Cases are separated by newlines; the one-line form is rejected (BYN1105, §2.5).
- **Payloads are named in the declaration** (`percentOff(Percent rate)`), so whole-value binding (§6.5) can read them (`p.rate`). Construction may omit the label when the case has exactly one payload (`.percentOff(10%)`); with several, labels are required (`.buyXGetY(buy: 2, free: 1)`). A payload without a name is BYN1106.
- Members may follow the cases (not in 0.6).
- **Closed:** no integer casts. Outside data enters only through `T.tryParse(text)`, which fails on unknown input (not in 0.6). `.name` gives the case name (not in 0.6 on a plain union; an enum, §3.13, and a `union error`, §8, have it).
- Payload-free cases may declare explicit integer values for C interop (`read = 1`). A value must be an integer constant, only on a payload-free case, and unique in the union.
- `switch` on a union is exhaustive; a missing case is an error naming the case. A `_` arm on a union declared in the same package is a lint warning (it hides future cases).
- Layout: tag plus largest payload, inline, no heap, no boxing.
- `Result<T, E>` and `never` are standard-library unions (§3.8, §3.9).

> Round 2 §1: unions are the one closed sum type; camelCase cases match values; explicit values exist only for C interop. Codes: BYN4100, BYN2613, BYN2614, BYN2612, BYN4902.

### 3.13 Enums (Java-style)

```csharp
public enum Planet(f64 mass, f64 radius) {
    mercury(3.303e23, 2.4397e6)
    earth(5.976e24, 6.37814e6)

    public f64 surfaceGravity => G * mass / (radius * radius)
}
```

- A value is a small integer tag; associated data lives in `.rodata` tables.
- Constant-specific bodies compile to jump tables.
- Generated: `length`, `values`, `name`, `parse` (perfect hash), `fromOrdinal` (returns `T?`), `ordinal`.
- `EnumMap<T, V>` (inline array).
- Associated data must be constant.
- `enum open` allows unknown values (C interop only). Public enums are closed unless marked `extensible`, which forces callers to include a fallback case (not in 0.6: neither `enum open` nor `extensible` on an enum is parsed).
- **Extensible error sets.** `union error extensible Name { … }` and `union error extensible Name = A, B except .c` mark an error set that may gain cases; leading modifiers stay in front (`public union error extensible IoError { … }`), and `extensible union error Name` is BYN1822. A set composed from at least one extensible set is extensible without the mark. A `switch` or `catch switch` over an extensible set needs a fallback arm for each extensible set the subject is or is composed from: `_`, `default:` in a statement `switch`, or a set arm naming the set (`IoError e => …`). Naming every case that exists today is not enough; a missing fallback is BYN4104, reported instead of BYN4100 for that set. The rule applies in every package, the declaring one included. The other `catch` forms, `try`, `fails` and `==` are not checked.
  - Mark a set that mirrors something outside the program: the operating system now; network, process and database conditions later. The built-in `IoError` is extensible; `Utf8Error`, `ParseError` and the other built-in sets are closed, and a user set is closed unless marked.
  - A closed public set gains a case only at a minor version, listed as breaking in `CHANGELOG.md`; this binds the built-in sets and is the convention for packages. An extensible set may gain a case in any release, and the changelog names the case.
  - New conditions do not arrive as `other(detail)` with a platform code: the meaning would move into numbers that differ by platform (17 is `EEXIST` on Linux and macOS and nothing a reader can name), the checker cannot catch a wrong number, a caller that needs "already exists" as a named branch (the wave-brief lock, Q1140) cannot have one, and promoting a code to a real case later makes every `.other(17)` test silently stop matching. `other` stays as the case for conditions not yet modelled.
- **Static functions and constants (Q1370).** After the members, an enum body may declare `static` functions and `const` constants, each `public`, `private` (visible only in the enum's own static functions and the constant initializers of its file) or neither (its module). Callers write `E.named("a")` and `E.limit`; the bare name is not in scope, inside the body too. A static or constant named after a member or a generated name (`count`, `values`, `fromOrdinal`, `parse`) is BYN2002. Instance functions, properties (such as `Planet`'s `surfaceGravity` above), fields and constructors are BYN1107 until union members land (not in 0.6).
- No cast from integer to enum.
- **No flags construct.** `Set<T>` of a payload-free union with at most 64 cases is guaranteed to be a single bitmask. `Set` supports `|`, `&`, `-`, `contains`, `containsAll`, `.bits` (`u64`) and `T.tryFromBits(bits)` (fails on bits matching no case) (not in 0.6).

```csharp
union Permission {
    read
    write
    delete
    admin
}
let Set<Permission> editor = [.read, .write]
return .forbidden unless user.grants.containsAll(editor)
```

> Round 2 §1: a bitmask `Set<T>` covers flags with one construct, so `flags enum` and `EnumSet<T>` are removed.

### 3.14 Errors
`union error` declares an error set, with or without payloads, and composes or narrows other sets. See §8.

```csharp
union error CarrierError {
    timeout(Duration after)
    rejected(string reason)
}
union error StockError {
    outOfStock(Sku sku)
}
union error ShipError = CarrierError, StockError          // composed
union error Retryable = CarrierError except .rejected     // narrowed
```

- Composed sets are **flattened**: `ShipError` has cases `timeout`, `rejected` and `outOfStock`. A component error converts implicitly to the composed set.
- Two components sharing a case name is a compile error (BYN4202).
- Different instantiations of one generic error set compose: `ValidationError<SignupForm>` and `ValidationError<Address>` are distinct components, matched by type (`ValidationError<SignupForm> e => …`). A bare case arm (`.invalid e`) is accepted when only one instantiation is in the set, and is ambiguous (BYN2622) otherwise.
- Generic error sets compose the same way: `union error DecodeError<T> = JsonError, ValidationError<T>` (§7.9).
- `error enum` and `error union` are input forms for `union error` (BYN1822); `error set S = A | B` is the round-2 input form (BYN4803).

> Round 2 §5: commas everywhere a list of errors appears. Codes: BYN4803.

> Round 3 §2, §7: one head-first declaration covers defining, composing and narrowing error sets, so `set` is gone. Codes: BYN1822, BYN4202.

### 3.15 Interfaces

```csharp
interface IShape {
    f32 area()
    string describe() => $"shape with area {area()}"   // default method
}
interface IParse<TSelf> where TSelf : IParse<TSelf> {
    static abstract TSelf parse(string s) fails ParseError
}
interface IEnumerator {
    type Item                                  // associated type
    bool moveNext(ref this)
    Item current                               // read-only property, returned by value
}
```

- Interfaces declare mutating members with `ref this`, like structs (§3.10); implementations must match.
- An interface method's `uses` clause is an upper bound; implementations may use fewer effects (§14).
- **Property requirements are bare `Type name`.** Interfaces have no fields, so a field-shaped member is a read-only property requirement, satisfied by a field or a computed property. `Type name { get }` is an input form (BYN1825). Settable property requirements are not part of round 3; mutation goes through a `ref this` method.
- **Static members and `Self`.** Interfaces may declare static members and use `Self` for the implementing type; generic code calls them as `T.fromRow(…)`.
- **Default methods** (bodies) are how C# extension-method families are written (§16).

> Round 2 §9: `ref this` is part of an interface member's signature. Codes: BYN3115.

> Round 3 §26: a bare `Type name` says "read-only property" without C#'s `{ get }` ceremony. Codes: BYN1825.

- Nominal, explicit conformance (`struct Circle : IShape`). Interface names take an `I` prefix.
- Used as constraints (static dispatch) by default; `dyn ref IShape` / `dyn IShape` for dynamic dispatch through a fat pointer (no allocation).
- Interfaces with generic methods or `static abstract` members cannot be used with `dyn` (checked, with explanation).
- Retroactive conformance (`extension Money : IJsonEncode`) only when the module owns the type or the interface.

**Supported subset (spec 006).**
- `current` and `get` return `Item` by value; a `for … in` loop variable is a `let` copy. `unique` items are BYN9200 until ref-returning getters exist.
- Static dispatch through `where` constraints (`where T : I, J`), monomorphized.
- `dyn ref I` and `dyn ref readonly I`; the latter permits only members without `ref this` (BYN2734).
- Default methods, cloned per conformer.
- Associated types, `type Item;` without bounds; a conformer binds it with `type Item = T;`.
- Conformance by structs only; unions and enums are BYN9206.
- Dyn-safe interfaces have no generic methods and no associated types; using an interface name as a plain type is BYN2013.
- `for … in` over user `IIndexable` and `IEnumerator` conformers. Codes: BYN2013, BYN2712–BYN2724, BYN2733, BYN2734, BYN5205, BYN9203–BYN9206.
- A generator without `uses` conforms to `IEnumerator` (`type Item = T`) by the compiler, with no declaration; one with `uses` does not, since `IEnumerator.moveNext` is pure (BYN6007, §7.4).
- Deferred: retroactive conformance, `static abstract` members, generic interface methods called through constraints.

**Self-hosting gaps** (what spec 009's port must work around):
- No heterogeneous child lists: no `dyn I` by value and no borrowed fields means no `List<dyn ref I>`; the tree is unions plus `Owned`, visited by `switch`.
- By-value `current`/`get`: user iterables cannot yield `unique` items, so node lists are index loops, not `for … in`.
- No generic interface methods: no `T accept<T>(…)` visitor; visitors are `dyn ref IVisitor` with one non-generic `visit` per node kind, or `switch`.
- No interface inheritance: shared members are repeated per interface or reached through a default.
- No union/enum conformance until union members land: a union that must conform is wrapped in a struct.
- No borrowed enumerators: an `IEnumerator` either owns its data or a collection conforms to `IIndexable`.
- No associated-type bounds: `type Item;` only.

### 3.16 Lambdas and function types (partial in 0.6: a lambda outside a function body is not supported)

```csharp
users.where(it.isActive)
lines.sumBy(it.price * it.qty)
xs.select(x => x * 2)
pairs.select((a, b) => a + b)
type Predicate<T> = T -> bool
type OrderFilter = Order -> bool
```

- **Lambda forms:** `x => x * 2`, `(a, b) => a + b`, block bodies, and `it` for a one-parameter lambda (`select(toDto(it))`). One parameter takes no parentheses (`t => …`); two or more take them (`(a, b) => …`). Parameters are names only: the types come from the expected function type, and a typed parameter (`Token t => …`, `(Token a, Token b) => …`) is BYN1000. `it` and `t =>` are ellipsis levels of one construct. `it` inside a lambda that already uses `it` is an error; name one lambda.
- `.member` has one meaning: a member of the **expected type** (`return .notFound`, `color: .red`). It is never lambda shorthand.
- **One function-type syntax** replaces `Func`/`Action`/`delegate`: `i32 -> i32`, `(i32, i32) -> i32`, `User -> void`, `() -> void`, `() -> T fails DbError`, `Order -> void uses net`, `() -> T uses alloc fails DbError`. Aliases use `type`. A function type followed by a name is parenthesized, in fields and parameters: `(Line -> Money uses net) pricer`, `by (Token -> bool) p`; an alias avoids the parentheses (`type Pricer = Line -> Money uses net`, then `Pricer pricer`). `delegate` is a teaching error pointing to a function type.
- `->` marks the return in a function type; a declaration puts its return type first (§3.10), so `->` after a declaration's parameters is an input form (BYN1821). `=>` means "evaluates to" (lambdas, expression bodies, switch arms).
- A stored function type's `uses` clause is an upper bound (§14). A closure parameter's effects flow to the caller: `select` inherits its closure's effects, `suspend` included (§13), so there is no `trySelect` and no variant for effectful closures.
- Lambdas passed as parameters are monomorphized and inlined; captures borrow; zero allocation.
- A stored lambda is non-capturing (a function pointer) or an explicit `dyn (A -> B)` allocated from `context.allocator`.
- `move () => …` moves captures in; it needs an expected `dyn (A -> B)` (below). Capturing a `var` follows the borrow rules (§9.4).
- No multicast delegates; `Event<T>` replaces `event` (§16).
- 0.5 ships the subset below (spec 007); the rest of this section is not in 0.5.

> Round 2 §8: one function-type syntax and one shorthand (`it`); `.member` keeps a single meaning; storage cost is explicit. Codes: BYN1824, BYN2025.

> Round 3 §13, O5: round-2 function types used `=>`, which collided with the lambda arrow; `->` becomes the function-type arrow and `=>` keeps "evaluates to". Declarations return type-first. `A => B` as a type is an input form. Codes: BYN1832.

**Supported subset (spec 007).**

```csharp
type Pred = i64 -> bool

bool any(ReadOnlySpan<i64> xs, by Pred p) {
    for x in xs {
        if p(x) {
            return true
        }
    }
    return false
}

i64 apply(i64 x, by (i64 -> i64) f) => f(x)

bool isBig(i64 x) => x > 2

void main() {
    let Span<i64> xs = [1, 2, 3]
    let base = 10
    print($"{any(xs, by: it > 2)} {any(xs, by: x => x > 5)} {any(xs, by: isBig)}")   // true false true
    print($"{apply(1, by: x => x + base)}")                                          // 11
}
```

- **Function types** `A -> B`, `(A, B) -> C`, `() -> void`, with `uses e, f` and then `fails E, F` after the return type (the other order is BYN1104). `->` is right-associative; `?` and `[N]` bind to the type they follow (`A -> B?` returns `B?`). Two function types are the same type when parameters, return, error sets and effects are equal; there is no variance. A type displays in source form, error sets with their type arguments (`() -> Form fails ValidationError<Form>`); a bare `ValidationError` is BYN2703 and an unknown effect BYN6001.
- **Placement:** a parameter type (parenthesized before the name, `by (Token -> bool) p`, or through an alias), a `type` alias target and a local's type (`let Pred f = isBig`). A struct field, a list or array element and a map value may also have a function type, and hold a named function or a lambda that captures nothing (a capturing lambda there is BYN3315). A return type, type argument, constant, property, union or error payload, map key, or the value of an optional, span or tuple of a function type is BYN9207, as is a collection whose element type is inferred from a function value (`[f, g]`). Generic type aliases (`type Predicate<T> = T -> bool`, `type Pair<A, B> = (A, B)`) expand at each use site with their type arguments (BYN2703 on arity mismatch, BYN2033 on cycles).
- **Named functions as values:** a module-level, non-generic function whose signature matches exactly. Particles are part of the name, not the type: `i32 clamp(i32 x, to i32 max)` is a `(i32, i32) -> i32`. A built-in, generic function, method, constructor or variant named as a value is BYN2516 (wrap it in a lambda); a signature mismatch is BYN2300 showing both signatures. `Panic.handler` keeps its own rule (§7.6).
- **Lambdas** are `x => …`, `(a, b) => …` or `() => …` with an expression or block body. Parameters are names only; a typed, modified or particle-labelled parameter is BYN1000. A lambda takes its parameter types, return type and error sets from the function type expected where it appears: none expected is BYN2364, a parameter count that differs is BYN2514. `return`, `break`, `continue` and `defer` in the body are the lambda's own; a non-`void` expression body where `void` is returned is BYN3403.
- **`it`:** an argument that mentions `it`, where a one-parameter function type is expected, is a lambda with the parameter `it`. A second `it` shorthand inside it, or one inside a `requires` rule (where `it` is the checked value), is BYN2025; name one lambda. `.member` where a function type is expected is BYN2515 with a fix to `it.member`.
- **Captures are by copy**, not by borrow: a lambda may read the enclosing `let`, `const`, `for`, pattern and `catch` bindings and parameters without a modifier, copied when the lambda is created. A `var`, a `var` pattern binding, a `ref`/`out`/`in` parameter and `this` (explicit or through a field) are BYN3313; a `unique` value is BYN3223. A captured borrow keeps its source borrowed while the lambda lives (BYN3323 on a structural change).
- **Lifetime:** a function value is a borrow of the frame that made it: a local, an argument or a callee, never stored or returned. A capturing lambda held into the next loop iteration is BYN3305; one returned from a lambda is BYN3306. The value is a code and environment pointer pair; the environment lives in the creating frame, and nothing is allocated. A plain function parameter is **for the call only** (decision 035): a function that stores one (in a `ref`/`out` argument, a field, a list, array or map, or a local that holds function values), returns one inside a value, or captures one in a stored `dyn` closure is BYN3318 where it does so; to keep a function, take `dyn F`. A plain function value a lambda captured is lent to that lambda the same way. So a call never keeps a passed lambda's environment (what its captures borrow may still flow), and a nested builder `ui.column(by: (ref u) => u.text(name))` is accepted in a loop whatever `Ui` holds (Q367). A lambda may store what it is passed, or text it builds, where something it captured points (`(v) => { s[0] = v }`); a call of any function value with the same parameter types then counts as storing it there, so passing text that ends sooner is BYN3305 (Q1444).
- **Calls through a value** are positional; a named or particle-labelled argument is the missing-parameter diagnostic. A call through a `fails` type is handled with `try` or `catch` like any failing call (BYN4300).
- **Effects:** a function-typed parameter is effect-polymorphic: a call through it adds nothing to the function that declares it, and the call that passes a function or lambda carries that argument's effects (BYN6003 on a public caller that does not declare them). A parameter whose function type has `uses E` is the exception: a `public` callee declares `uses E` too (BYN6006, §14). A function-typed local's `uses` is an upper bound: a function or lambda beyond it is BYN6005, and a call through the local has the declared effects. Function types match exactly, so a local with a `uses` bound passed to a parameter without one is BYN2300.
- **Input forms:** `A => B` in a type is BYN1832 with a fix to `A -> B`; `delegate bool F(Order o)` is BYN1824 with the fix `type F = Order -> bool`. `bayan format` applies both.
- (not in 0.6: `ref` captures of `var`, function values that outlive their frame other than a `dyn (A -> B)` closure, built-in collection methods that take a lambda beyond `List`'s `where`, `select`, `first`, `any`, `count` and `sort(by:)` (`sumBy`; §16), effect variables)
- **Closures (0.5.7, design `docs/design/2026-12-10-closures-on-owned-dyn.md`, Q1334, Q1396).** `dyn F` for a function type `F` (in place, `dyn (i64 -> void uses console)`, or an alias, `dyn Clicked`) is a closure: an owned, `unique` value holding its captures in a box from `context.allocator` at the lambda, released with its owner (a local, a field, a list element, a map value, an optional). `Owned<dyn F>` is BYN2806; `dyn` before anything but a function type or an interface is BYN2735. A `move` lambda where a `dyn F` is expected becomes one: a `var` it captures becomes its own mutable state and the outer `var` is moved-from (BYN3203 on a later read), a unique capture (`List`, `StrBuf`, `Owned`, another closure) is moved in, a `let` capture is a read-only copy (BYN3317 on an assignment), and a borrow (`dyn ref I`, a `ref` parameter, `this`) is BYN3313. A capturing lambda without `move` is BYN3316; a `move` lambda where a plain function type is expected is BYN2518. A named function or a lambda that captures nothing converts implicitly (one box). `f(x)` calls the closure (`ref this` on its place, so BYN3323 applies while its root is borrowed); it has `F`'s `uses` and `fails`. A closure place passed where a plain `F` is expected is borrowed (no allocation), except to an `extern` callee whose result or `ref`/`out` parameter could keep a function value (BYN9200, Q1396). A closure borrows what its captures borrow and, under `provide`, the arena its box comes from (BYN3305, BYN3306). No `==` (BYN2404), no copy (BYN3223), no channel item, no C crossing. Its debug view is `dyn (F) at file.byn:line:column`, never its captures.
- Laws: L013 "Direct and indirect calls agree", L014 "Capture by copy never aliases the source". Codes: BYN1824, BYN1832, BYN2025, BYN2514–BYN2516, BYN3313, BYN9207. Questions 345–369.

**Self-hosting gaps** (what spec 009's port must work around):
- No stored callbacks: a visitor table, a `Dictionary<TokenKind, Func<…>>` or a parser rule table becomes a `switch` or a function-typed parameter threaded through the calls.
- No function-typed fields or return types: no combinator style; helpers take their callback as a parameter on each call.
- No `ref` captures: a lambda that must update a counter becomes a `ref` parameter of the called function, or the loop is written out.
- `where`/`any`/`sort(by:)` only on `List` since 0.5.7, and `select` on `List` since 0.5.8 (§16): the port writes `any`, `indexWhere` and a sort over spans once in its own prelude.
- No generic aliases: `type Predicate<T>` is spelled per type (`type TokenPred = Token -> bool`).
- No effect variables: a function-typed local that may use an effect declares it (`let (string -> string uses fs) hook = …`); parameters need nothing.
- No lambdas in `const` initializers and no function values in static data: keyword tables stay arrays of names, not of handlers.
- No `this` capture: a method that passes a lambda copies the fields it needs into `let` values first.

### 3.17 Typestate (kāna / ṣāra)

States are declared in one `states` block inside the struct, after the fields:

```csharp
@derive(Json)                  // not Row: `lines` is not flat (§5.3)
struct Order {
    OrderId id
    List<Line> lines

    states {
        draft
        placed
        paid(PaymentId payment)
        shipped(PaymentId payment, TrackingId tracking)
        cancelled(string reason)
    }
}

type Fulfilled = Order is .paid or .shipped

public void pay(ref this is .placed, Payment p) uses net becomes .paid fails PaymentError {
    let id = try p.charge(total)
    become .paid(payment: id)
}

public Url trackingUrl(this is .shipped) => carrierUrl(tracking)      // `tracking` is a payload field
public Label label(Order.shipped order) { … }
public Url receiptUrl(Order order is .paid or .shipped) { … }
public Order.shipped ship(move Order.paid order, by Carrier carrier)
    uses net fails CarrierError { … }
```

1. `T.s` is the type of `T` values in state `s`. It is valid anywhere a type is: parameters, returns, fields, locals and generics (`List<Order.paid>`). Passing a value not known to be in that state is an error (BYN7003).
2. Several states: `Type name is .a or .b` inline in a parameter or field, `let T x is .a or .b` in a local, or an alias (`type Fulfilled = Order is .paid or .shipped`). Return types use `T.s` or an alias.
3. The receiver keeps its own form: `this is .s`, `ref this is .s`, `move this is .s`, and the same with `or` (§3.10, §10).
4. Widening is implicit and free: `Order.paid` → `Fulfilled` → `Order`. Narrowing happens only through `is`, `switch`, or a `becomes` call on a `var`. A state changes in place only through `become`, or by consuming a value and returning a new one (`move Order.paid` → `Order.shipped`); so a call to a method without `becomes` leaves what the caller knows unchanged.
5. Narrowing results: `if o is .paid { … }` gives `Order.paid`; `.paid p => …` binds `p: Order.paid`.
6. A payload field is readable only when the type guarantees its state (BYN7004). With several states, a field is readable if every listed state has it with the same type (`payment` is readable on `Fulfilled`, `tracking` is not). Payloads name their fields in the declaration (BYN1106, §3.12).
7. Literals name a state: `Order.paid { id: i, lines: l, payment: p }`. A plain `Order { … }` on a struct with states is an error (BYN7006). An unknown state is BYN7001.
8. Runtime: `T.s` has the same layout as `T` (a `u8` tag plus a payload union) and is erased in C. Widening is a no-op; the checks are compile-time only.
9. Canonical spelling: one state is always written `T.s`. `bayan format` rewrites `Order order is .paid` → `Order.paid order` and `type X = Order is .paid` → `type X = Order.paid` (BYN7801). The receiver is exempt.
10. State names are camelCase and may not equal a static member name of `T`, otherwise `Order.empty` would name both a type and a factory (BYN7007).
11. `becomes .state` declares a transition; `become .state(…)` performs it. Only a `ref this` method may declare `becomes`: a `move this` or `this` receiver leaves the caller with no value whose state could change (BYN7018). A method that calls a `becomes .t` method on `this` declares `becomes` including `.t` itself, and the call counts as `become .t` (BYN7016). A `becomes` method can't be called on a `ref` parameter (BYN7013). A whole-value assignment to `this` or to a `ref` parameter keeps its state: allowed only when the target's type names one state and the new value is in it (BYN7014). A `become` to a state the signature does not declare is an error (BYN7016). **A failed transition leaves the state unchanged.** A method that declares `becomes .s` must `become` on every path that returns normally; a path that fails leaves the state unchanged (BYN7017). After a `becomes` call on a `var` (with no live borrows), the variable's static type changes: after `try order.pay(card)`, `order` is `Order.paid`. A `let` cannot call `ref this` methods, so it needs no tracking.
12. A state switch is exhaustive, so adding a state is a compile error at every non-exhaustive switch (BYN7005).
13. `states` is a contextual keyword at the start of a member declaration when followed by `{`, so fields named `state` or `states` still work. At most one `states` block per struct. The per-line `state x` form is an input form (BYN7802). `becomes` is contextual after a parameter list.
14. States are named as participles or adjectives (`paid`, `shipped`) and are exempt from the `-ed` copy-pattern rule (§5.2), which applies only to members.

> Round 3 §14, §12, O8, payload names: a lifecycle stated in the type moves "order not paid yet" bugs to compile time at no runtime cost; one `states` block and `Order.paid` replace per-line `state` and the `Order is .shipped order` form, which collided with whole-value binding. Codes: BYN7802, BYN1106, BYN7003, BYN7004, BYN7016, BYN7005, BYN7006, BYN7801, BYN7001, BYN7007, BYN7018, BYN7013, BYN7014.

---

## 4. Declarations and modules

### 4.1 Visibility

| Keyword | Visible to |
|---|---|
| `private` | The declaring type; at module scope (a function, constant or type outside any type), the file ("file-private") |
| *(none)* | The module (directory) |
| `public` | Other packages |

Lint: a type with `@noDefault` or a constructor-like pattern (`parse`, `validate`) whose fields are not `private` gets a warning.

### 4.2 Module-level declarations
- Functions may be declared at module level.
- Module-level `let` must be a compile-time constant.
- A named constant is declared with `const` and the type first, and takes the visibility keywords of §4.1: `public const i64 MaxGuests = 40` is readable from other packages (not in 0.6: at module level `public const` is BYN1000, Q1316). (revised 2026-12-04)
- **A mutable module-level `var` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal`** (§13.10; not in 0.4, phase 2 of spec 027). Such a `var` is module storage in any module: a module member, visible across modules by §4.1's rules, with a constant initializer. A `Mutex<T>` is initialized as `Mutex(<constant>)` (`Mutex([])`, `Mutex(0)`), in static storage that lives until exit; `Atomic<T>` holds its value inline; a `@threadLocal` `var` has one copy per worker, initialized when the worker starts. Any other top-level `var` outside the entry module is BYN6407; in the entry module it is a statement of the program's `main` and declares a local of `main`, not module storage. `@threadLocal` on a local, a field or a `let` is BYN1103. (rev 0029)

  ```csharp
  var Atomic<i64> served = Atomic(0)
  var Mutex<List<string>> arrivals = Mutex([])
  @threadLocal var string greeting = "Salam, world!"
  var List<string> guests = []      // error BYN6407 outside the entry module: module-level `var guests` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal`
  ```
- **No runtime static initializers.** Runtime setup uses `static let x = lazy load()` (thread-safe, runs once on first use).

### 4.3 Extensions (not in 0.6: `extension` declarations are reported as unsupported, BYN9200)

```csharp
extension string {
    public bool isBlank => trimmed().isEmpty
}
extension<T> Span<T> where T : INumber<T> {
    public T sum() { … }
}
extension static Duration {
    public static Duration fromHours(f64 h) => Duration(h * 3600s)   // proposed: float-to-unit conversion is not specified
}
```

Resolved statically. Instance members win over extensions. Extensions cannot add fields.

### 4.4 Attributes and purpose clauses
Attributes use `@`: `@derive(Json, Row)`, `@allow(BYN5902)`, `@cases(…)`, `@sealed` (a struct whose fields only its own methods and `with` may write, §3.10; no arguments, no `because`), `@positional` (a struct that gets a constructor taking every field in declaration order, `Point(3, 4)` ≡ `Point { x: 3, y: 4 }`, fallible like the literal when the struct has `requires`; not on a struct with `states`; no arguments, no `because`; revision 0008). `@discardable` (a method whose result a caller may leave out, decision 035: `ui.label(text, to: row)` as a statement, with no `let _ =`; only for a builder, which is a `ref this` method that adds something and returns a small handle to it: the result is a struct of plain values such as numbers, `bool` and enums, and the method does not declare `fails`; any other place is BYN1103; no arguments, no `because`). Attribute names are camelCase (`@derive`, `@allow`); derivation names stay PascalCase (`Json`, `Row`). `[Name(args)]` is an input form (BYN1823): a line starting with `[` is a collection literal (§2.5). User-defined attributes are `struct attribute Route { string path }` (not in 0.6). Arguments must be compile-time constants. Attributes are readable only at compile time. A statement may be preceded by attributes from an allow-list, which applies to the next statement only; the list is `@unobservable` (§20). Any other attribute before a statement is BYN1503 (revision 0014).

**Purpose clauses** (mafʿūl li-ajlihi): `because "…"` is required wherever code bypasses a safety rule. A missing `because` is a compile error (BYN8003); ordinary attributes (`@derive`) take none.

- `@allow(X) because "…"`
- `@json(expose) because "…"` on a `Secret` field (§15.2)
- `xUnchecked() because "…"`, including `trustUnchecked()` (§15.1)
- `unsafe because "…" { … }`

`bayan audit` lists every bypass in a project with its reason (§19.3).

> Round 3 §4: `[…]` at line start collides with collection literals once `;` is gone; a written reason makes every bypass reviewable. Codes: BYN1823, BYN8003, BYN1503.

---

## 5. Naming and morphology (ishtiqāq)

### 5.1 Casing
- **Types** (structs, unions, enums, interfaces, units, derived noun types): `PascalCase`.
- **Everything else** (methods, properties, fields, locals, parameters, enum members, union cases, error variants): `camelCase`.
- Acronyms: `HttpClient`, `IO` (two letters stay uppercase).
- Interface names: `I` prefix.

> Round 2 §1: union cases are camelCase.
- Enforced as errors in new code; ported C# compiles with warnings; `bayan migrate --rename` fixes casing.

### 5.2 Every type is a root; patterns are a closed set
Users may create roots, never patterns. Derived members are generated only when referenced. Pattern names are reserved: a hand-written member with a pattern name must satisfy the pattern's contract. The naming decision tree, the ḥāl rule for statement modifiers and the source of each rule are in `docs/bayan-grammar.md`.

**Verb patterns (members, `camelCase`):**

| Pattern | Arabic source | Meaning | Contract | Checked by |
|---|---|---|---|---|
| `x()` | Form I | Base act | Returns a value, may `fails` | |
| `x(ref this)` | Form V | Reflexive: mutates self | Named with a verb | BYN5901 (lint) |
| `xed()` | mafʿūl (participle) | Result of the act: **a view if possible, otherwise a copy** | Names a changed copy or a view; never takes `ref this` and does not need a plain verb to exist | BYN5905 |
| `tryX()` | Form X | Attempt | Returns `bool` or `T?`; derived from `x() fails` (partial in 0.6: a hand-written `tryX` is checked; none is derived) | BYN5005 |
| `ensureX()` | Form II | Causative, idempotent | Returns `void` or `fails` | |
| `xWith(T other)` | Form III | Act with another | Takes `T other` | |
| `xInto(ref dst)` | particle إلى | Write into a destination | Takes `ref StrBuf` or `Span<T>`; `x()` allocating form derived from it (adds `alloc`) (partial in 0.6: only `formatInto` → `format`) | |
| `xOp(…)` | maṣdar | The act as a value | Derived; type `Op<T, E>` (not in 0.6) | |
| `isX` / `hasX` / `canX` | ṣifa | State | `bool`, no arguments, no `ref this`; a `bool` property takes one of these prefixes | BYN5003, BYN5902 (lint) |
| `xUnchecked()` | — | Skips validation | Requires a checked sibling `x()`; calls take `because "…"` (§4.4) | BYN8003 |

> Round 2 §9, §17, §19: `ref this` replaces mutation inference; each pattern contract names the checker rule that enforces it (errors `BYN50xx`–`BYN52xx`, lints `BYN59xx`, which never block builds); derived `withF(v)` is removed because `x with { f: v }` is the one copy-with-changes form, so `with…` is no longer a reserved name. Codes: BYN5905, BYN5003, BYN5005, BYN5901, BYN5902.

**Composition order:** `[try] verb [Into] [Op]` — e.g. `tryFormatInto`, `parseOp`, `tryFormatIntoOp`.

**Derived effects:** `-ed` adds `alloc` only for types that own heap memory (`xs.sorted()` on a list allocates; `v.normalized()` on a `Vec3` and `x.clamped(…)` on a scalar copy without allocating), the allocating form derived from `xInto` adds `alloc`, and `tryX` keeps the original's effects (§14). `bayan expand` will show them (§21.2).

**Noun patterns (types, `PascalCase`)** (not in 0.6: no noun type is derived; the `derivation` mechanism is not in 0.5, §5.3):

| Pattern | Arabic source | Meaning |
|---|---|---|
| `T.Builder`, verb + `er` (`Json.Parser`) | fāʿil | Stateful doer |
| `T.Hasher`, `T.Comparer`, `T.Codec` | mifʿāl | Stateless instrument |
| `T.Field` | mafʿal | Enum of the type's fields |
| `T.<Verb>ed` (`Order.Shipped`) | faʿla | Event: one occurrence |
| `T.Id` | — | Identity (distinct type) |
| `T.Patch` | — | Partial changes |

- **`T.X` vs `X<T>`:** `T.X` with a PascalCase `X` is a different shape derived from `T` (`Builder`, `Patch`, `Field`, `Id`). `T.x` with a camelCase `x` is `T` in state `x` (`Order.paid`, §3.17). `X<T>` is the same value with a different status (`Untrusted`, `Secret`).
- **States** (§3.17) are participles or adjectives and are exempt from the `-ed` copy-pattern rule, which applies only to members.
- **Events** (§16) are named for what happened: a past participle (`placed`, `changed`) or an adjective (`low`). The `on` prefix (`onChange`, `onPaid`) is rejected, and so is any stored function field named with it: a member is named with a verb or a noun, a stored function field with a noun for its role (`handler`, `pricer`, `formatter`), and subscribing is spelled `subscribe(by:)` (BYN5015, plan).
- **Particle words are not member names.** `at(k)`, `to(x)`, `by(f)` fail the grammar check; members are verbs or nouns (BYN5014).
- **No `toX` or `asX` instance members.** `as` and `to` are particles, and a member named `asSpan` or `toList` spells a conversion that already has a form: a view is a noun (`xs.span`), an owned copy is `copy()`, a conversion is `T(x)` (§16, §6.2) (BYN5014). Beside `copy()`, an independent value, `share()` makes another handle to the same shared thing: `sender.share()` is a second `Sender<T>` for the same channel (§13.6). (rev 0027)
- **Nouns with no arguments are properties** (`x.abs`, `v.magnitude`, `rows.isEmpty`); with arguments or type arguments they are calls (`x.pow(2)`, `t.floor<Seconds>()`). A generic member stays a call when its type argument is inferred (`let Seconds s = t.floor()`). A noun member that needs `ref this` is a call (`xs.mutableSpan()`), because mutable access must be visible at the call site. Static factories keep `from` (`T.fromJson(…)`, `T.tryFrom(x)`, `fromBounds(start, until:)`): a factory names the source a `T` is built from.
- **Math vocabulary is a documented naming exemption** (a naming rule, not a synonym): `abs`, `sign`, `sqrt`, `cbrt`, `pow`, `exp`, `ln`, `log2`, `log10`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan2`, `radians`, `degrees`. There is no `log` member: `log` is the logging verb.
- **Effect names are a documented naming exemption** (decided 2026-12-04, L20): the effect words `alloc`, `suspend`, `net`, `fs`, `clock`, `random`, `env`, `process`, `console` (§2.4) are contextual keywords, short like the rest of the keyword list, and the `provide` handler for an effect uses the same word (`provide alloc:`, §7.7).
- **No abbreviations** applies to tools as well: the formatter is `bayan format` (§21.2).
- **Logging:** `log` is the verb and the level is a particle argument (`log(msg, as: .debug)`, §14). `Log.debug` fails the grammar check, because `debug` is a level, not the act (BYN5013).

> Round 3 §11, §12, §27: `T.Validated` is gone because `requires` makes every value valid at construction; the new rules name what `T.X`, states, events, particles, conversions and logging mean, so a name never hides which of them it is. Codes: BYN5905, BYN5013, BYN5014, BYN5015 (plan).

> Revision 0002 item 17: `bayan expand` is deferred until after v0.1, so this text says what it will show. Codes: none.

- **Checker scope (O15).** The pattern rules that check structure and make derived forms work (the return type of `tryX`, `xInto`, state members that change `this`, particles; `BYN50xx`–`BYN52xx`) apply to all code. The English naming rules, the `-ed` rule (BYN5905) and the `BYN59xx` checks that judge a member's name by its words, are lints and apply to public package API only (revised 2026-12-04; BYN5905 is the only code of the family, Q1319): a private helper or a script may name a member `sorted`, `read` or `split` however it likes. The naming-style rules (`BYN59xx`) apply to `public` declarations only. The `-ed` example in its valid form: `public List<Token> sorted()` (read-only receiver, returns a copy); `sorted(this)` is BYN7803, since `this` is never written bare (§3.10). A name forced by an outside system (a JSON field, a C symbol, a database column) uses the derivation's rename attribute (`@json(name: …)`, `@column(…)`), which exempts it from `BYN59xx`, or `@allow(…) because "…"` (§4.4).
- **Project dictionary.** The checker classifies each word of a member name as a verb, noun or adjective. Words it does not know (domain terms such as `upsert`, `sku`, `kyc`) are declared in `grammar` in `package.byn` (§19.2), merged with the built-in word list; an unknown word is a warning (BYN5921) whose fix adds it there.
- **Wording.** Grammar diagnostics are phrased in plain English ("nouns name values, verbs name actions; `get` adds nothing here"). The Arabic source of a rule appears only in `bayan explain` (a "Where this comes from" section) and `docs/bayan-grammar.md`.

> Round 3 §12, O15: pattern rules are what derived forms depend on, so they hold everywhere, while naming style matters where others read the names; domain words are declared once instead of suppressed per member, and a reader needs no Arabic to act on a diagnostic. Codes: BYN5921.

### 5.3 Derivations
Open set, written in Bayan with `derivation Name for T { … }` (§12.5). Standard derivations: automatic equality/hash/debug, `Order`, `Id`, `Builder`, `Patch`, `Events`, `Observable`, `Json`, `Csv`, `Row` (generates `readRow(ref Reader)`), `CopyIn` (generates binary COPY writers), `Binary` (CBOR), `Proto`, `Query`, `Config`, `Args`, `Gen`, `Diff`, `Ts`. Derivations only add members; they never change existing ones. (not in 0.6: neither the `derivation` mechanism nor `@derive` is implemented)

- A derivation that would read a `Secret<T>` field is a compile error unless the field opts in with `@json(expose) because "…"` (BYN8203, spec-only). `debug` still prints `***`.
- `@derive(Row)` rejects non-flat fields (nested structs, lists) (BYN2213, spec-only).
- Decoders (`fromJson`) check `requires` at construction and collect every violation (§7.9). The derivation also exposes `T.rules` (§7.9).
- Form-encoded decoding (`@derive(Form)`) belongs to the future web framework, not the standard library.

> Round 2 §19: `CopyIn` joins the standard set for database row types.

> Round 3 §11, §16: `Validate` is gone (construction validates); a derivation must not leak a secret by default, and `Row` reads flat rows only. Codes: BYN2213, BYN8203.

---

## 6. Expressions

### 6.1 Operators
C# operators and precedence, plus the operators below, with one exception: `a..b` and `a..=b` bind looser than every arithmetic and shift operator and tighter than comparison, `is`, `in` and `??`. So `0..=n - 1` is `0..=(n - 1)` and `a + 1..b` is `(a + 1)..b`, where C# would read `(0..=n) - 1`. (rev 0022)

| Operator | Meaning |
|---|---|
| `+% -% *%` | Wrapping arithmetic |
| `+\| -\| *\|` | Saturating arithmetic |
| `a..b` / `a..=b` | Exclusive / inclusive range (everywhere: loops, slices, patterns) |
| `^n` | Index from end |
| `x ?? return …` / `?? break` / `?? continue` | Early exit on none |
| `x catch …` / `catch switch { … }` / `catch (E.v) …` | Handle failure (§8) |
| `try x` | Propagate a failure: a prefix operator over the postfix chain (§8) |
| `x in a..=b` | Boolean range test |
| `xs except p` | Subtract a pattern from a sequence, set or error set (§6.8) |
| `!` `&&` `\|\|` / `not` `and` `or` | Boolean operators, two spellings (§7.2) |

`with` binds looser than every prefix operator, as in C#: `move tx with { … }` is `(move tx) with { … }` (revision 0008). `try` is the exception: `try f with { password: p }` handles the check that the `with` runs (§8, Q1422). Whether an operand of `move` can be moved is a semantic check (BYN3204). Calling a `move this` method ends its receiver, so the same check applies to the receiver; a built-in one (`close`, `join`, `wait`, `unlock`) empties the place it is called on, and may also end a field, tuple item or list element of something that can be written (Q1420).

No user-defined operator symbols. Operator implementations must not allocate, suspend or fail (checked). Overloading and equality: §6.7.

> Round 2 §5, §7: `catch (e)` is gone; errors bind per arm of `catch switch`; `in` on a range is a boolean test. Codes: BYN4804.

### 6.2 Casts and conversions

| Conversion | Rule |
|---|---|
| `i8` → `i16` | Implicit (lossless widening) |
| `i8` → `i32` | Implicit (lossless widening) |
| `i8` → `i64` | Implicit (lossless widening) |
| `i8` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `i8` → `u8` | Explicit (`u8(x)`); traps in every build mode if negative. `u8.tryFrom(x)` returns `u8?` (`null` when negative) |
| `i8` → `u16` | Explicit (`u16(x)`); traps in every build mode if negative. `u16.tryFrom(x)` returns `u16?` (`null` when negative) |
| `i8` → `u32` | Explicit (`u32(x)`); traps in every build mode if negative. `u32.tryFrom(x)` returns `u32?` (`null` when negative) |
| `i8` → `u64` | Explicit (`u64(x)`); traps in every build mode if negative. `u64.tryFrom(x)` returns `u64?` (`null` when negative) |
| `i8` → `usize` | Explicit (`usize(x)`); traps in every build mode if negative. `usize.tryFrom(x)` returns `usize?` (`null` when negative) |
| `i8` → `f32` | Implicit (lossless widening) |
| `i8` → `f64` | Implicit (lossless widening) |
| `i8` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `i16` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `i16` → `i32` | Implicit (lossless widening) |
| `i16` → `i64` | Implicit (lossless widening) |
| `i16` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `i16` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `i16` → `u16` | Explicit (`u16(x)`); traps in every build mode if negative. `u16.tryFrom(x)` returns `u16?` (`null` when negative) |
| `i16` → `u32` | Explicit (`u32(x)`); traps in every build mode if negative. `u32.tryFrom(x)` returns `u32?` (`null` when negative) |
| `i16` → `u64` | Explicit (`u64(x)`); traps in every build mode if negative. `u64.tryFrom(x)` returns `u64?` (`null` when negative) |
| `i16` → `usize` | Explicit (`usize(x)`); traps in every build mode if negative. `usize.tryFrom(x)` returns `usize?` (`null` when negative) |
| `i16` → `f32` | Implicit (lossless widening) |
| `i16` → `f64` | Implicit (lossless widening) |
| `i16` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `i32` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `i32` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `i32` → `i64` | Implicit (lossless widening) |
| `i32` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `i32` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `i32` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `i32` → `u32` | Explicit (`u32(x)`); traps in every build mode if negative. `u32.tryFrom(x)` returns `u32?` (`null` when negative) |
| `i32` → `u64` | Explicit (`u64(x)`); traps in every build mode if negative. `u64.tryFrom(x)` returns `u64?` (`null` when negative) |
| `i32` → `usize` | Explicit (`usize(x)`); traps in every build mode if negative. `usize.tryFrom(x)` returns `usize?` (`null` when negative) |
| `i32` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `i32` → `f64` | Implicit (lossless widening) |
| `i32` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `i64` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `i64` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `i64` → `i32` | Explicit (`i32(x)`); traps in every build mode if out of range. `i32.tryFrom(x)` returns `i32?` (`null` when out of range) |
| `i64` → `isize` | Explicit (`isize(x)`); both are 64-bit signed, so `isize(x)` and `isize.tryFrom(x)` always succeed |
| `i64` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `i64` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `i64` → `u32` | Explicit (`u32(x)`); traps in every build mode if out of range. `u32.tryFrom(x)` returns `u32?` (`null` when out of range) |
| `i64` → `u64` | Explicit (`u64(x)`); traps in every build mode if negative. `u64.tryFrom(x)` returns `u64?` (`null` when negative) |
| `i64` → `usize` | Explicit (`usize(x)`); traps in every build mode if negative. `usize.tryFrom(x)` returns `usize?` (`null` when negative) |
| `i64` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `i64` → `f64` | Explicit (`f64(n)`); rounds the mathematical value once to nearest, ties to even |
| `i64` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `isize` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `isize` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `isize` → `i32` | Explicit (`i32(x)`); traps in every build mode if out of range. `i32.tryFrom(x)` returns `i32?` (`null` when out of range) |
| `isize` → `i64` | Explicit (`i64(x)`); both are 64-bit signed, so `i64(x)` and `i64.tryFrom(x)` always succeed |
| `isize` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `isize` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `isize` → `u32` | Explicit (`u32(x)`); traps in every build mode if out of range. `u32.tryFrom(x)` returns `u32?` (`null` when out of range) |
| `isize` → `u64` | Explicit (`u64(x)`); traps in every build mode if negative. `u64.tryFrom(x)` returns `u64?` (`null` when negative) |
| `isize` → `usize` | Explicit (`usize(x)`); traps in every build mode if negative. `usize.tryFrom(x)` returns `usize?` (`null` when negative) |
| `isize` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `isize` → `f64` | Explicit (`f64(n)`); rounds the mathematical value once to nearest, ties to even |
| `isize` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `u8` → `i8` | Explicit (`i8(x)`); traps in every build mode if above `127`. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `u8` → `i16` | Implicit (lossless widening) |
| `u8` → `i32` | Implicit (lossless widening) |
| `u8` → `i64` | Implicit (lossless widening) |
| `u8` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `u8` → `u16` | Implicit (lossless widening) |
| `u8` → `u32` | Implicit (lossless widening) |
| `u8` → `u64` | Implicit (lossless widening) |
| `u8` → `usize` | Implicit (lossless widening; 64-bit `usize`) |
| `u8` → `f32` | Implicit (lossless widening) |
| `u8` → `f64` | Implicit (lossless widening) |
| `u8` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `u16` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `u16` → `i16` | Explicit (`i16(x)`); traps in every build mode if above `32767`. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `u16` → `i32` | Implicit (lossless widening) |
| `u16` → `i64` | Implicit (lossless widening) |
| `u16` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `u16` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `u16` → `u32` | Implicit (lossless widening) |
| `u16` → `u64` | Implicit (lossless widening) |
| `u16` → `usize` | Implicit (lossless widening; 64-bit `usize`) |
| `u16` → `f32` | Implicit (lossless widening) |
| `u16` → `f64` | Implicit (lossless widening) |
| `u16` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `u32` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `u32` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `u32` → `i32` | Explicit (`i32(x)`); traps in every build mode if above `2147483647`. `i32.tryFrom(x)` returns `i32?` (`null` when out of range) |
| `u32` → `i64` | Implicit (lossless widening) |
| `u32` → `isize` | Implicit (lossless widening; 64-bit `isize`) |
| `u32` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `u32` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `u32` → `u64` | Implicit (lossless widening) |
| `u32` → `usize` | Implicit (lossless widening; 64-bit `usize`) |
| `u32` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `u32` → `f64` | Implicit (lossless widening) |
| `u32` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `u64` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `u64` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `u64` → `i32` | Explicit (`i32(x)`); traps in every build mode if out of range. `i32.tryFrom(x)` returns `i32?` (`null` when out of range) |
| `u64` → `i64` | Explicit (`i64(x)`); traps in every build mode if above `9223372036854775807`. `i64.tryFrom(x)` returns `i64?` (`null` when out of range) |
| `u64` → `isize` | Explicit (`isize(x)`); traps in every build mode if above `9223372036854775807`. `isize.tryFrom(x)` returns `isize?` (`null` when out of range) |
| `u64` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `u64` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `u64` → `u32` | Explicit (`u32(x)`); traps in every build mode if out of range. `u32.tryFrom(x)` returns `u32?` (`null` when out of range) |
| `u64` → `usize` | Explicit (`usize(x)`); both are 64-bit unsigned, so `usize(x)` and `usize.tryFrom(x)` always succeed |
| `u64` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `u64` → `f64` | Explicit (`f64(n)`); rounds the mathematical value once to nearest, ties to even |
| `u64` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `usize` → `i8` | Explicit (`i8(x)`); traps in every build mode if out of range. `i8.tryFrom(x)` returns `i8?` (`null` when out of range) |
| `usize` → `i16` | Explicit (`i16(x)`); traps in every build mode if out of range. `i16.tryFrom(x)` returns `i16?` (`null` when out of range) |
| `usize` → `i32` | Explicit (`i32(x)`); traps in every build mode if out of range. `i32.tryFrom(x)` returns `i32?` (`null` when out of range) |
| `usize` → `i64` | Explicit (`i64(x)`); traps in every build mode if above `9223372036854775807`. `i64.tryFrom(x)` returns `i64?` (`null` when out of range) |
| `usize` → `isize` | Explicit (`isize(x)`); traps in every build mode if above `9223372036854775807`. `isize.tryFrom(x)` returns `isize?` (`null` when out of range) |
| `usize` → `u8` | Explicit (`u8(x)`); traps in every build mode if out of range. `u8.tryFrom(x)` returns `u8?` (`null` when out of range) |
| `usize` → `u16` | Explicit (`u16(x)`); traps in every build mode if out of range. `u16.tryFrom(x)` returns `u16?` (`null` when out of range) |
| `usize` → `u32` | Explicit (`u32(x)`); traps in every build mode if out of range. `u32.tryFrom(x)` returns `u32?` (`null` when out of range) |
| `usize` → `u64` | Explicit (`u64(x)`); both are 64-bit unsigned, so `u64(x)` and `u64.tryFrom(x)` always succeed |
| `usize` → `f32` | Explicit (`f32(n)`); rounds the mathematical value once to nearest, ties to even |
| `usize` → `f64` | Explicit (`f64(n)`); rounds the mathematical value once to nearest, ties to even |
| `usize` → `dec` | Explicit (`dec(n)`); exact and infallible (§3.1) |
| `f32` → `i8` | Explicit (`i8(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i8.saturatingFrom(x)` saturates to `i8`'s bounds and maps `nan` to `0`. `i8.tryFrom(x)` returns `i8?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `i16` | Explicit (`i16(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i16.saturatingFrom(x)` saturates to `i16`'s bounds and maps `nan` to `0`. `i16.tryFrom(x)` returns `i16?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `i32` | Explicit (`i32(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i32.saturatingFrom(x)` saturates to `i32`'s bounds and maps `nan` to `0`. `i32.tryFrom(x)` returns `i32?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `i64` | Explicit (`i64(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i64.saturatingFrom(x)` saturates to `i64`'s bounds and maps `nan` to `0`. `i64.tryFrom(x)` returns `i64?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `isize` | Explicit (`isize(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `isize.saturatingFrom(x)` saturates to `isize`'s bounds and maps `nan` to `0`. `isize.tryFrom(x)` returns `isize?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `u8` | Explicit (`u8(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u8.saturatingFrom(x)` saturates to `0..=255` and maps `nan` to `0`. `u8.tryFrom(x)` returns `u8?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `u16` | Explicit (`u16(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u16.saturatingFrom(x)` saturates to `0..=65535` and maps `nan` to `0`. `u16.tryFrom(x)` returns `u16?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `u32` | Explicit (`u32(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u32.saturatingFrom(x)` saturates to `u32`'s bounds (`0` for negative) and maps `nan` to `0`. `u32.tryFrom(x)` returns `u32?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `u64` | Explicit (`u64(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u64.saturatingFrom(x)` saturates to `u64`'s bounds (`0` for negative) and maps `nan` to `0`. `u64.tryFrom(x)` returns `u64?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `usize` | Explicit (`usize(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `usize.saturatingFrom(x)` saturates to `usize`'s bounds (`0` for negative) and maps `nan` to `0`. `usize.tryFrom(x)` returns `usize?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f32` → `f64` | Implicit (lossless widening) |
| `f32` → `dec` | Rejected: `dec(x)` is BYN2304 (fix-it `0.1dec` on an unsuffixed literal; help naming `dec.fromF64(x, digits: n)` with no fix-it on a runtime value; §3.1, Q1376) |
| `f64` → `i8` | Explicit (`i8(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i8.saturatingFrom(x)` saturates to `i8`'s bounds and maps `nan` to `0`. `i8.tryFrom(x)` returns `i8?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `i16` | Explicit (`i16(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i16.saturatingFrom(x)` saturates to `i16`'s bounds and maps `nan` to `0`. `i16.tryFrom(x)` returns `i16?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `i32` | Explicit (`i32(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i32.saturatingFrom(x)` saturates to `i32`'s bounds and maps `nan` to `0`. `i32.tryFrom(x)` returns `i32?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `i64` | Explicit (`i64(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `i64.saturatingFrom(x)` saturates to `i64`'s bounds and maps `nan` to `0`. `i64.tryFrom(x)` returns `i64?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `isize` | Explicit (`isize(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `isize.saturatingFrom(x)` saturates to `isize`'s bounds and maps `nan` to `0`. `isize.tryFrom(x)` returns `isize?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `u8` | Explicit (`u8(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u8.saturatingFrom(x)` saturates to `0..=255` and maps `nan` to `0`. `u8.tryFrom(x)` returns `u8?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `u16` | Explicit (`u16(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u16.saturatingFrom(x)` saturates to `0..=65535` and maps `nan` to `0`. `u16.tryFrom(x)` returns `u16?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `u32` | Explicit (`u32(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u32.saturatingFrom(x)` saturates to `u32`'s bounds (`0` for negative) and maps `nan` to `0`. `u32.tryFrom(x)` returns `u32?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `u64` | Explicit (`u64(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `u64.saturatingFrom(x)` saturates to `u64`'s bounds (`0` for negative) and maps `nan` to `0`. `u64.tryFrom(x)` returns `u64?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `usize` | Explicit (`usize(x)`); truncates toward zero and traps in every build mode on `nan` or if out of range. `usize.saturatingFrom(x)` saturates to `usize`'s bounds (`0` for negative) and maps `nan` to `0`. `usize.tryFrom(x)` returns `usize?` (`null` on `nan`, out of range or a nonzero fraction) |
| `f64` → `f32` | Explicit (`f32(x)`); rounds the mathematical value once to nearest, ties to even (overflow gives `±∞`) |
| `f64` → `dec` | Rejected: `dec(x)` is BYN2304 (fix-it `0.1dec` on an unsuffixed literal; help naming `dec.fromF64(x, digits: n)` with no fix-it on a runtime value; Q1376); `dec.fromF64(x, digits: n)` and `dec.tryFromF64(x, digits: n)` convert with explicit decimal places (§3.1) |
| `dec` → `i8` | Explicit (`i8(d)`); truncates toward zero and traps in every build mode if out of range. `i8.tryFrom(d)` returns `i8?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `i16` | Explicit (`i16(d)`); truncates toward zero and traps in every build mode if out of range. `i16.tryFrom(d)` returns `i16?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `i32` | Explicit (`i32(d)`); truncates toward zero and traps in every build mode if out of range. `i32.tryFrom(d)` returns `i32?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `i64` | Explicit (`i64(d)`); truncates toward zero and traps in every build mode if out of range. `i64.tryFrom(d)` returns `i64?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `isize` | Explicit (`isize(d)`); truncates toward zero and traps in every build mode if out of range. `isize.tryFrom(d)` returns `isize?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `u8` | Explicit (`u8(d)`); truncates toward zero and traps in every build mode if out of range. `u8.tryFrom(d)` returns `u8?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `u16` | Explicit (`u16(d)`); truncates toward zero and traps in every build mode if out of range. `u16.tryFrom(d)` returns `u16?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `u32` | Explicit (`u32(d)`); truncates toward zero and traps in every build mode if out of range. `u32.tryFrom(d)` returns `u32?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `u64` | Explicit (`u64(d)`); truncates toward zero and traps in every build mode if out of range. `u64.tryFrom(d)` returns `u64?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `usize` | Explicit (`usize(d)`); truncates toward zero and traps in every build mode if out of range. `usize.tryFrom(d)` returns `usize?` (`null` if out of range or if `d` has a nonzero fraction) |
| `dec` → `f32` | Explicit (`f32(d)`); rounds the mathematical value once to nearest, ties to even |
| `dec` → `f64` | Explicit (`f64(d)`); rounds the mathematical value once to nearest, ties to even |
| Truncation | `x.truncate<u8>()` (low bits of an integer) |
| Bit reinterpretation | `bitcast<T>(x)` (same size; non-plain types require `unsafe`) |
| Units / distinct types | `Seconds(raw)`, `i64(t)` |
| `rune` ↔ integer | `u32(r)`, `i64(r)` (implicit widening does not apply; `r.value` is `u32`); `rune(n)` traps outside Unicode scalars (`0..=0x10FFFF` excluding `0xD800..=0xDFFF`) |
| Enum ↔ number | `.ordinal` / `.value`; `T.fromOrdinal(i)` returns `T?` |
| Views | `Span<T>` → `ReadOnlySpan<T>` implicit; as a call argument, `List<T>` and `T[N]` → `Span<T>` / `ReadOnlySpan<T>`, and `string` → `ReadOnlySpan<u8>`. Never `ReadOnlySpan<T>` → `Span<T>`. |
| User types | `T(x)` calls `IFrom<T, U>.from` (infallible). A fallible conversion (`ITryFrom`, or a type with `requires`) is `try T(x)`; `T.tryFrom(x)` returns `T?` (like `u8.tryFrom`); `T.tryParse(text)` reads text |
| `List<T>` → `Span<T>` | Implicit **only as a function argument**; otherwise the view `xs.span` (read-only, allowed on a `let`) or `xs.mutableSpan()` (needs `ref this`, so only on a `var`) |
| Owned copy | `xs.copy()` returns an owned `List<T>` from a span or list (`uses alloc`); a conversion from a sequence is `List(seq)` |
| Text | `string(x)` or `$"{x}"` formats through `IDisplay`, for every type, including byte spans (`[104, 105]`); there is no `x.toString()` (§6.6, §16.4) |
| Integer → text in a radix | `string(n, as: .hex)`; `as:` takes a `Radix` and defaults to `.decimal`; output is lowercase with no prefix (§3.2). Integers only |
| Text → integer | `u64.tryParse(text)` returns `u64?`; `tryParse(text, as: .hex)` accepts the same `Radix` |
| Text → float | `f64.tryParse(text)` returns `f64?` (`f32.tryParse` likewise; no `as:`): the float literal form without `_`, an optional leading `-`, no spaces, no `inf`/`nan`/hex; correctly rounded; out of range gives `±∞` (revision 0015) |
| Text → `dec` | `dec.tryParse(text)` returns `dec?`: optional `-`, digits, optional `.` and 1..=28 fractional digits, no exponent, no `_`, no spaces; preserves scale (§3.1) |
| Bytes → text | A codec: `try Utf8.decode(bytes)` (fails `Utf8Error`), `Utf8.tryDecode(bytes)` (`string?`), `Utf8.decode(bytes, invalid: .replace)` (lossy, never fails); `try Latin1.decode(bytes)` (`kit`), `try Utf16.decode(units)` (`std.text`) (§3.2). Hex and base64 are codecs too: `Hex.encode(bytes)`, `try Hex.decode(text)` |
| User-defined implicit conversions | Not allowed |

There are no implicit user conversions; a conversion is `T(x)` (`T(x)` on a value already of type `T`, or on a type that widens implicitly to `T`, is also accepted), never an instance `toX` or `asX` member (§5.2), and any cast outside the table is BYN2304. Every explicit conversion that rounds (`i32`/`u32`/`i64`/`u64`/`isize`/`usize` → `f32`, `i64`/`u64`/`isize`/`usize` → `f64`, `f64` → `f32`, `dec` → `f32`/`f64`) rounds the mathematical value once to the target type, to nearest, ties to even. `checked(expr)` evaluates a whole expression with overflow detection and returns `T?` (`null` on overflow). Unlike C#, where `checked` throws, it never traps. Float-to-integer `I(x)` truncates toward zero and traps in every build mode on `nan` or when the truncated value is out of `I`'s range, like every other narrowing (revision 0028); `I.saturatingFrom(x)` accepts both floats and integers (Q1333), clamping to `I`'s bounds (`0` for negative inputs to unsigned types) and mapping `nan` to `0`; `I.tryFrom(x)` returns `null` on `nan`, out of range or a nonzero fractional part. Integer and `dec` division by zero traps. (not in 0.6: `checked(expr)`; rev 0024)

The C# cast `(T)x` is an input form for `T(x)` (BYN1842).

A conversion to an integer type whose operand is a compile-time constant that does not fit is BYN2313, not a run-time trap (Q1332): `u8(300)`, `u8(200 + 100)`, a constant's name, and a float constant that is `nan`, infinite or whose truncation is out of range (`u8(300.0)`, `u8(-1.0)`). The boundary is the run-time check's: `u8(-0.5)` and `u8(255.9)` are accepted.

```csharp
union Radix {
    binary
    octal
    decimal
    hex
}
```

> Round 2 §2, §3: overflow traps in every mode (§17), so narrowing does too; `checked` returns `T?` and the C# difference is stated.

> Sūq review A4, A7 (F-19): a conversion reads as a call, so it needs no parentheses rule of its own (`if i32(big) > 3`), and every type is built the same way. Codes: BYN1842.

> Round 3 §27, O13: `tryParse` takes the same `Radix` as `string(n, as:)`, so formatting and parsing a number name the base the same way, and bytes become text through the constructor forms every type uses. Codes: BYN2801.

> Revision 0003 §1 (amends revision 0002 item 24): in generic code only the `IDisplay` bound is known, so `string(x)` always formats and every binary-to-text conversion is a codec. Codes: BYN2801.

### 6.3 Target-typed literals
`[…]`, `["k": v]`, `{ f: v }` and `.member` take their type from context (variable type, parameter type, return type). If more than one overload accepts a target-typed literal, it is an error, never a silent pick. A ternary inside a collection literal must be parenthesized. `{` at the start of a statement is a block.

Field initialization uses `:` everywhere: `Money { cents: 250 }`, nested `unitPrice: { cents: 250 }` (type from the field), `with { lastName: "Doe" }`, named arguments `take: 10`. `{ cents = 250 }` is an input form (§21.5). There is no VB-style `with` block and no standalone `.field = value` statement.

> Round 2 §10: one separator for every field initialization, the same as named arguments. Codes: BYN1841.

### 6.4 Copy-and-update
`order with { status: .shipped }`. This is the only copy-with-changes form; there is no derived `withF(v)` (§5.2).

> Round 2 §10, §19: user decision 2026-10-21; two forms for one meaning broke "one form, one meaning". Codes: BYN1841.

### 6.5 Patterns (partial in 0.6: no list patterns, no deconstruction (positional) patterns, no variables inside `or` patterns, no named patterns)
All C# patterns: constant, relational, `and`/`or`/`not`, property and extended property, positional, list patterns with slices (`[var first, .. var rest]`), `var`, `_`, `when` guards. A binding is `let x` (immutable) or `var x` (mutable), as for locals, and the lint that suggests `let` for a never-reassigned `var` (§7.1) applies to pattern bindings too. An arm whose whole pattern is irrefutable (`_`, `let x`, `var x`) covers every case, like `default:`; an arm with a `when` guard never counts toward exhaustiveness. Additions:

```csharp
x is 500..=599                          // range
line is .removed or .backordered        // words only: `or`, `and`, `not`
path is "/api/v1/" + var rest           // string prefix / suffix / infix (zero-copy)
input is Email(var e)                   // active pattern from Email.tryParse
msg is .text(let body)                  // union destructuring
```

> Round 2 §1: union cases are camelCase.

A union case pattern binds its payload by position (`.circle(let r)`) or binds the whole value by name: in `.percentOff p => p.rate`, `p` is the value narrowed to `.percentOff`, the same shape as `DbError e =>` in `catch switch` (§8).

> Sūq review A3: a name reads better than positions for payloads of three or more fields.

`+` inside a pattern splits a string into a literal part and a binding; it is not concatenation. The round-2 ban (§3.2) covers `+` on string values only.

> Round 2 §12: string patterns stay; the `+` ban targets hidden allocation, and a pattern allocates nothing.

Type patterns apply only to `dyn` values and unions. `switch` must be exhaustive over unions, enums and `bool`.

Patterns combine with words only: `is not null`, `.removed or .backordered`, `not .draft`.

An empty property pattern with no type does not bind: `X is { } k` is an error (BYN1844). Bind an optional with `if let k = X`, `while let k = X` or `let k = X ?? return …`; `X is { }` alone stays a non-null test. `bayan fix` rewrites the old form (revision 0036).

**`not null let x`** matches a present value and binds it unwrapped, as a `T`, in a `case`, an arm of a `switch` expression and inside another pattern, where no `if let` reaches (Q1387):

```
switch db.find(id) {
    case not null let guest: seat(guest)
    case null: print("no such guest")
}
```

It covers what `not null` covers, so `null` still needs its case, and on a value that is never null it is the same error (BYN4103). Ownership follows `if let` (§7.2): on a `switch` subject that is a new unique value, `x` owns it; under `switch move v`, `x` owns the value `v` gave up; otherwise `x` is a view of the subject. A nested one owns its part only under `switch move`. `case { } x:` is BYN1844 there too, and `bayan fix` rewrites it. As the whole pattern after `is` it is not a form: write `if let x = X`.

**Named patterns** are `const` values of pattern type, named in camelCase. `pattern` is a contextual keyword, valid only after `=` in a `const` declaration:

```csharp
const inactive = pattern Line { status: .removed or .backordered }
for line in order.lines except inactive { … }
```

> Round 3 §2, §5: naming a pattern lets `except`, `is` and `switch` share it; pattern combinators stay words so a pattern never reads as a boolean expression.

### 6.6 Interpolation
`$"{x}"` uses an interpolation handler; formatting writes into the destination buffer. `$"{e}"` on an error prints the variant's doc-comment summary (fallback: its name; public errors without docs warn). `log($"user {user.id}")` captures `user.id` as a structured field.

**Floats** (`f64`, `f32`) format as the shortest digits that round-trip to the same value. Fixed notation when `1e-5 ≤ |x| < 1e15`, exponential outside it, spelled lowercase with no `+` and no leading zeros (`1e15`, `1.5e-7`, `-2.25e20`), so the text is a valid Bayan literal and valid JSON. Integral values print without a decimal point (`42`); `-0.0` prints `-0`; special values print `nan`, `inf`, `-inf` (`Json.encode` rejects them with `JsonError.nonFinite`).

**Floats with `digits:`** (revision 0030): `{x, digits: n}` on `f64` and `f32` prints the exact decimal value of the binary float, rounded once to `n` fractional digits, ties to even on that exact value. Only exact binary fractions tie (`{2.5, digits: 0}` → `2`, `{0.125, digits: 2}` → `0.12`); decimal-looking halves are not ties (`0.15` is `0.1499999999999999944…`, so `{0.15, digits: 1}` → `0.1`). The notation is always fixed (`{1e20, digits: 2}` → `100000000000000000000.00`); the cutoffs above apply to the shortest form only. The sign is kept when a negative value rounds to zero and for `-0.0`: `{-0.001, digits: 2}` and `{-0.0, digits: 2}` are both `-0.00`. `digits: 0` prints no point (`{1.5, digits: 0}` → `2`). `nan`, `inf` and `-inf` ignore `digits:`. An `f32` is rounded from its own exact value. `n` has no limit in the language: digits past fractional place 1074 (`f64`) or 149 (`f32`) are zeros (`n` is a non-negative integer constant; negative values are BYN2313).

**`format()` replaces `toString()`.** There is no `toString()`. A type displays through `IDisplay.formatInto(ref StrBuf buffer, as FormatSpec spec)` (§16.4); the allocating `format()` is derived from it (§5.2). Interpolation calls `formatInto` directly. Calling `toString()` / `ToString()` is a teaching error pointing to `format()`. The conversion spelling is `string(x)` (or `$"{x}"`): a conversion is `T(x)`, never an instance `toX` member (§5.2).

- **Specs** are named arguments inside the hole, replacing the C#-style specifiers: `{n, as: .hex}`, `{x, digits: 2}`, `{id, width: 6, fill: '0'}`, `align:`, `grouping:`, `case:`, `as: .debug`; `for: culture` exists only in `kit.intl` (§16.4). The compact forms `{n:hex}`, `{x:.2}`, `{d:iso}`, `{x:debug}` are input forms (BYN1843).
- Distinct types format as their underlying value; payload-free union cases as their name; error unions as their doc comment; `Secret<T>` as `***`.
- **Structs have no default `format()`.** Interpolating a struct without `formatInto` is a compile error suggesting `format()` or `{x, as: .debug}`.
- **Debug** (the automatic `debug` derivation): `dbg(x)` and `$"{x, as: .debug}"` print the struct-literal form, which is valid Bayan and round-trips (snapshot tests can read it back). `Secret<T>` still prints `***`. `dbg` is an error in release builds (§21.2). (not in 0.6: the derived `format()`; the `as: .debug` spec is built, §16.4)

> Round 2 §13: one display protocol, no allocating default, explicit debug output. Codes: BYN2802, BYN2306.

> Revision 0003 §6: specs are named arguments, like every other option, so the hole reads as a call; the compact forms stay as input forms. Codes: BYN1843.

### 6.7 Operator overloading and equality

| Rule | Operators |
|---|---|
| Overloadable | `+ - * / %`, unary `-`, `[]`, and `compare` |
| Derived | `+=` from `+`; `==` `!=` field by field; `<` `<=` `>` `>=` from one `static Ordering compare(T a, to T b)` |
| Not overloadable | `&& \|\| ?? is = ?.`, and `+% +\|` (built-in integers only in v1) |

- Operators are `static`, cannot `fails`, and cannot take `ref this`.
- No implicit conversions; a conversion is written `T(x)` (§6.2).
- `==` is derived for every struct whose fields all support `==`. Opt out with `@noEquality`. Distinct types compare only with the same distinct type. `Secret<T>` has no `==`; it has `equalsConstantTime(other)`.
- Lint: `==` against a partial struct literal ("missing fields default to …; did you mean `is`?").
- Strings have no `+` (§3.2).
- (not in 0.6: operator overloading)

> Round 2 §2: a small fixed overload set with derived relatives keeps operators cheap and predictable. Codes: BYN3116.

### 6.8 `except` (istithnāʾ) (partial in 0.6: only the error-set form; sequence `except` parses but is reported as unsupported, BYN9200)

```csharp
for line in lines except inactive { … }
let present = users except null
union error Retryable = CarrierError except .rejected
```

- Subtracts a pattern from a **sequence, set or error set**.
- Takes **patterns only**, never boolean expressions: `orders except o.total > 100` is an error whose help points to `where` (BYN1414).
- Never inside a `case` pattern: `case _ except .draft` is an error with a fix-it to `case not .draft` (BYN1413).
- The loop variable narrows (`except null` gives a non-null type). Taint is preserved (§15.1).
- A line starting with `except` continues the previous statement (§2.5).

> Round 3 §7: subtraction by pattern reads as the sentence it is; limiting it to patterns keeps it from becoming a second `where`. Codes: BYN1413, BYN1414.

---

## 7. Statements

A statement may be preceded by attributes from an allow-list (§4.4), one per line, which apply to the next statement only. The list is `@unobservable` (§20). Any other attribute before a statement is BYN1503.

### 7.1 Bindings
`let` (immutable), `var` (mutable), `const` (comptime; any type). A lint suggests `let` for never-reassigned `var`s. Parameters are immutable (copy to a `var` to modify).

```csharp
let w = 0g              // immutable, inferred
let Grams w = 0g        // immutable, explicit type
var Grams w = 0g        // mutable, explicit type
```

Local bindings put the type first, like every declaration (fields, parameters, returns, payloads; §3.10): the keyword leads, then the type, then the name. `let w: Grams = 0g` and `Grams w = 0g` in a function body are input forms (BYN1821); the formatter writes `let Grams w = 0g`, or `var Grams w = 0g` for a binding the block assigns later. In a struct body `Grams w = 0g` is a field with a default, which is canonical.

**Shadowing** is allowed with `let`, in the same scope, only when the type changes. Same-type shadowing is a lint warning.

> Round 2 §4: shadowing names a value's new form without inventing names; same-type shadowing hides a bug more often than not. Codes: BYN2003, BYN2911.

### 7.2 Conditionals

**No parentheses around conditions; braces are mandatory.** Parentheses only group. When a condition has a brace at its top level (a struct literal, a property pattern), the whole condition is wrapped in parentheses; otherwise the formatter removes them.

```csharp
if n > 0 { … } else if n < 0 { … } else { … }
if (p is { x: 0, y: 0 }) { … }
unless user.isVerified { sendVerification(user) }
if unlikely buf.isFull { flush() }
if never state is .corrupt { panic("corrupt") }
switch day {
    case .sat or .sun: relax()
    default: work()
}
```

- **`unless`** has no `else`. `unless !x` and `unless not x` are errors. A top-level `&&` or `||` (or `and`, `or`) in its condition is an error with a fix to `if`. `unless x is null` is not allowed; write `if x is not null`. `unless` takes no likelihood word.
- **`if !x { … }` and `unless x { … }` are both allowed** paraphrases; neither is rewritten.
- **Boolean spellings:** `!` `&&` `||` and `not` `and` `or` are both allowed in boolean expressions, the one documented synonym exception (§0). `bayan format` normalizes each project to the spelling in `style.booleans` (`.symbols` or `.words`, §19.2). Patterns use words only (§6.5).
- **`if unlikely`** is a layout hint only (the block is cold); semantics are unchanged. A lint fires when it guards an error return (already cold). (not in 0.6: emitting the hint to C)
- **`if never`** panics if the condition is true, **in every build mode**, and lays the block out cold.
- **Null checks** are `is null` / `is not null`. `x ?? return …`, `?? break` and `?? continue` exit early.
- **Narrowing targets:** after `is not null`, on the false side of `is null`, on the right side of `&&` after `is not null` (and of `||` after `is null`), and for the rest of a block after an `if` whose other branch exits, a `T?` is narrowed to `T`. Every exit counts: `return`, `break`, `continue`, `fail` and a call that returns `never` (`panic`), so after `if p is null || p.age < 18 { return }` the path `p` is narrowed. After an `if`, a path narrowed where each branch that goes on ends stays narrowed: `if iftar.guest is null { iftar.guest = Guest { name: "Aisha" } }` narrows `iftar.guest` after it. A bare `{ … }` block is not a branch: when control leaves it normally, any narrowing on a path whose root is declared outside the block carries into the enclosing block unless ended inside it (including by its `defer` bodies on exit). The target is a `let` or `var` local, a loop variable, a parameter, or a path of stored fields `root.f1.….fn` whose root is one of those: `if iftar.guest is not null { table.seat(iftar.guest) }`. Locals and field paths follow the same rules. Data is structs only, so nothing outside the function can change the path. Index (`guests[i]`) and call results are never narrowed; bind them with `?? return` or `if let`.
- **Ending a narrowing:** in program order within the narrowed region, the narrowing of path `p` ends at an assignment of `null` or of a `T?` value to `p`, or an assignment to a prefix of `p`; passing `p` or a prefix as `ref` or `out`; moving a prefix of `p` (`move iftar`); a call of a user method whose receiver is `p` or a prefix and which takes `ref this` or `move this`; `take()` on `p` or a prefix; and a `spawn` (once bound) that captures `p` or a prefix. Writing `guest` or calling `guest.reset()` ends `guest.plusOne`. A use after the end has type `T?` again, and its type error has a note naming the statement that ended the narrowing. One rule covers assignment: storing a `T` in `p` (`p = value` of type `T`, `p ??= value`, and `op=`, `++` and `--` on a narrowed `p`) keeps the narrowing or starts one. A write to a longer path (`p.plates = 2`) or to a sibling field does not end the narrowing of `p`, nor does a built-in method that changes `p`'s value in place (`iftar.dishes.append("dates")` on a narrowed `List<string>?`). `take()` on a narrowed `p` is the optional's own `take`, which leaves `p` null, not the `take` of the value inside; since `p` held a value, the call returns the payload `T`, not `T?` (`let List<string> dishes = iftar.dishes.take()`). Un-narrowed, `p.take()` returns `T?`. (BYN2247, which warned about this call, is retired.) Moving `p` itself needs no rule: a moved value cannot be read until it is assigned again (BYN3203), and the assignment ends the narrowing. In a `defer` body the narrowings of paths rooted at a `var` local or a `ref` or `out` parameter do not hold, since the body runs after any later write; those rooted at a `let` local or a plain parameter do. A check inside the body narrows as usual: `defer { if guest is not null { seat(guest) } }`. The guard of `defer stmt if c` is read at registration (§7.6), so it narrows nothing in the statement for those paths. A body that ends a narrowing (`take()`, assignment) ends it from the `defer` statement on, since the body may run at any scope exit after it.
- **Narrowing in loops:** before a loop is checked, every statement in its body and in a `while` or `do`-`while` condition that ends a narrowing (above), nested loops and `continue` and `?? continue` included, ends the narrowing of that path, and of every longer path, at the loop's top, since the loop may repeat after it. A `for` loop's iterable runs once before the loop and is not part of this. So `while guest is null { … }` after `guest.take()` in the body checks again on every pass, and a read of `guest` as `T` at the top of a loop whose body takes it is BYN2300, with a note naming the statement that ends the narrowing and a help to test first (`while guest is not null { … }`, or `guest ?? break`). After the loop, a path holds where it holds at every exit: each `break` to the loop and, unless the condition is the constant `true`, the condition being false.
- **Null tests on a narrowed path:** `is null`, `is not null`, `??` (and `??=`), `if let` and `while let` test a path as its declared type. On a declared `T` they stay errors (BYN4103, BYN2324; BYN2327 for `if let`, BYN2326 for `while let`). On a declared `T?` that is narrowed where the test is, the test is legal and gets warning BYN2921 with a note at the check or assignment that narrowed it: "`guest` always holds a value here, so `is null` is always false" (`is not null` is always true; the `??` fallback is never used; the `if let` always matches; the `while let` always matches). A `while let` whose body ends the narrowing is not narrowed at the loop's top (above) and gets no warning. `let` and `var` locals follow the same rule. When the path is a `let` or `var` local (not a parameter, field or field path) that nothing in the function sets to `null` or to a `T?` value, that is never the receiver of `take()`, never passed as `ref` or `out`, and never the receiver of a `ref this` or `move this` method, the warning's help says to declare it `T` and drop the check.
- **`if let`:** `if let name = expr { … }`, with optional `else if` and `else`, binds a call's result for the hit branch when both branches go on (a miss that leaves stays `?? return`): `if let guest = guests.find("Aisha") { table.seat(guest) } else { print("no guest") }`. `expr`'s declared type must be `T?`, as for `while let` (§7.4); `name` is `T` and is in scope in the first block only. When `expr` makes a new unique value (a call, `.take()`, `null` in a `catch`), `name` owns it: it may be moved or closed, and is released at the end of the block. Otherwise `name` is a view of the place and may not (BYN3204). `while let` binds the same way, on each pass (Q1420). One binding; there is no `unless let`. `try` is allowed inside `expr`, and a condition holding a brace needs parentheses as above. It does not combine with `&&` or `||`.

> Round 2 §4: conditions read without C punctuation; braces remove the dangling-statement class of bugs; `if never` is a check, so it cannot depend on the build mode. Codes: BYN1811, BYN1205, BYN1215, BYN1216, BYN1217, BYN2804, BYN4903.

> Round 3 §5: rewriting `if !x` to `unless` replaced one paraphrase with another for no gain, so BYN1032 retires; each boolean spelling reads well in some code, so a project picks one instead of the language.

### 7.3 Postfix modifiers
Postfix modifiers are the one-line form. Allowed on **simple statements only**: `return`, `fail`, `break`, `continue`, `panic`, a single call, a single assignment, `++`/`--`. Not on blocks, not chained.

```csharp
let order = db.find(id) ?? return .notFound
return .badRequest("Cart is empty") unless cart.hasItems
fail .outOfStock if line.qty > stock
let user = users.find(id) ?? fail .unknownUser
flush() if unlikely buf.isFull
d++ if debtor.amount == 0
```

**The condition is evaluated first;** the statement runs only if it applies. The modifier is on the statement's line (BYN1803). `stmt unless not cond` is rejected with a fix-it to `stmt if cond` (BYN1214).

> Round 3 §3, §5: a modifier on the next line would read as a new statement; `unless not` is a double negative. Codes: BYN1214, BYN1803.

> Round 2 §4: a call's non-null result is bound with `?? return`, not the C# `is { } order` idiom.

### 7.4 Loops

```csharp
for i in 0..n { … }
for x in xs { … }
for Token x in tokens { … }                   // loop bindings put the type first (§7.1)
for line in order.lines except inactive { … }
for (i, x) in xs.indexed() { … }
for (key, value) in prices { … }
outer: for row in grid {
    for cell in row {
        break outer if cell.isTarget
    }
}
while queue.hasItems { … }
do { … } while try socket.hasMore()
```

- A typed loop binding puts the type first, like a local: `for T x in e`. `for x: T in e` is an input form (BYN1821). A tuple pattern destructures: `for (a, b) in pairs`.
- `for x in xs except p` subtracts a pattern from the sequence and narrows the loop variable (§6.8).
- **`for` and `for try` are pattern-based**, like C#'s `foreach`: any type with `bool moveNext(ref this)` and `current` iterates, and the loop takes the effects and error set of the concrete `moveNext`. `IIterator<T>` stays as the bounded interface for generic code; `Rows<T>` does not claim to implement it.

**Fallible iteration:**
- `for try x in seq`: every step may fail and failures propagate. Iterating a fallible sequence without `for try` is a compile error with a fix-it.
- Queries and readers are **lazy**: opening happens on the first step, so one `try` covers both. If creating the sequence can fail eagerly, both are written: `for try line in try File.open(p).lines() { … }`.
- The loop owns the sequence and drops it on every exit.
- `while try cond { … }`: the condition may fail on each evaluation.
- `while let x = expr { … }` loops while `expr` (a `T?`) is non-null, binding `x`. It works with `try`: `while let row = try rows.next() { … }`.
- A fallible sequence is a value with the `moveNext`/`current` pattern; `for try` steps it until `moveNext()` returns `false`. Iterating one without `for try` reports BYN2423 with a fix-it inserting `try`.
- (not in 0.6: lazy queries and readers)

**Generators** (revision 0029):

```csharp
Seq<i32> evens(i32 limit) {
    var i = 0
    while i < limit {
        yield i
        i += 2
    }
}

for n in evens(10) { … }                      // 0 2 4 6 8
var g = evens(3)                              // runs nothing yet
while g.moveNext() { print($"{g.current}") }
```

- A function whose own body (not a nested lambda) holds `yield e` is a generator, and declares `Seq<T>` as its return type. `Seq<T>` names no other type in v1: as a parameter, field or local annotation it is BYN4716; `var g = evens(3)` infers it. `Seq<T>` without a `yield` is BYN4703; `yield` in a function not declared `Seq<T>` is BYN4713 (fix-it: the return type). `yield e` is a statement; `e` converts to `T` as a `return` value would. A bare `yield` is BYN1208 (`Fiber.yieldNow()` lets other fibers run).
- The call runs none of the body and returns a value of a struct made for that function (diagnostics show `Seq<i32> (from evens)`) holding its parameters, a state number, the last item and the body's locals; its size is visible, and it allocates nothing. `moveNext()` runs the body to the next `yield` and returns `true`, or to the end and returns `false`, then keeps returning `false`. A bare `return` ends the sequence; `return e` is BYN4705. Reading `current` before the first item panics; after the end it is the last item. Copying the value copies its state.
- v1 limits: free or `static`, non-generic functions only (BYN4704); parameters by value only, none that may borrow (`ref`, `out`, `rest`, `string`, spans, function types: BYN4706); no parameter or local that needs cleanup (`unique` types, `Owned<T>`, collections, buffers, handles: BYN9213); an item type that neither borrows nor needs cleanup (BYN9214, so `Seq<string>` waits). No `yield` in a lambda, an `if never` block or a `provide`, `scope` or `shield` block (BYN4714); no `defer` of any form and no `using` (BYN9215); no failure: a `fails` clause, `fail`, `try`, `for try` or a partial `catch` (BYN4707). A generator whose value would hold itself, directly or through other generators, is BYN4708: use an explicit stack.
- Borrows across `yield` follow §9.4 rule 10. Effects: the call is pure; the generator's `uses` clause is its `moveNext`'s, which the `for` takes; a generator never infers its effects. Only a generator without `uses` conforms to `IEnumerator` (§3.15); an effectful one where `IEnumerator` is needed is BYN6007.

> Revision 0029 (spec 030): generators are state-machine structs, not fibers, so their cost is visible and no stack moves; the borrow rule answers spec 023 OQ8. Codes: BYN1208, BYN4703–BYN4716, BYN9213–BYN9215, BYN6007.

> Round 2 §4: one `for x in xs` form with no parentheses; fallibility is marked once, at the loop head. Codes: BYN1811, BYN1205, BYN1812, BYN9200, BYN2326.

> Round 3 §25, §7: a loop binding is a local, so the name leads; `except` removes a filter loop for the common case. Codes: BYN1821, BYN1413, BYN1414.

> Revision 0002 item 2: a pattern lets a cursor whose `moveNext` fails and uses effects (`Rows<T>`) iterate without claiming an interface whose bound it exceeds. Codes: none.

### 7.5 `switch` statements
No fall-through. `break` is optional at the end of a section and, if used, leaves the `switch` (C# semantics). Combined patterns replace stacked labels (`case .sat or .sun:`). `goto case` does not exist; leave an enclosing loop with a labeled `break`.

### 7.6 Cleanup

```csharp
defer arena.reset()                           // every exit
defer failing tx.rollback()                   // exit by failure
defer panicking (p) log($"{p}", as: .error)   // panic in progress
```

- A `unique` value is cleaned up exactly once when its single owner goes away; `using let` / `using var` binds a scoped resource (such as `using let arena = Arena()`) whose cleanup runs at scope exit.
- `defer stmt` runs at scope exit, always.
- `defer failing stmt` / `defer failing (e) { … }` runs only when the function exits by failing; it is allowed only in functions that `fails`. Bare `defer failing stmt` also runs on fiber cancellation; `defer failing (e) { … }` runs only on failure, because cancellation has no error value (§13.3).
- `defer canceling stmt` runs only when the fiber is canceled (§13.3), and is allowed in functions that do not fail; BYN4505's help for a bare `defer failing` in such a function points to it. A `defer` body that can suspend runs as an implicit `shield` (§13.4). (rev 0027)
- `defer panicking stmt` / `defer panicking (p) { … }` runs only while a panic is in progress, and is allowed anywhere.
- A postfix modifier on a deferred statement is evaluated once, when the `defer` is **registered**, and its value is captured, the same rule as for any `if`/`unless` modifier (§7.3): in `defer failing tx.rollback() unless dryRun`, a later change to `dryRun` has no effect. To decide at exit, test inside the body: `defer { if dryRun { … } }`.
- `failing`, `panicking` and `canceling` are contextual words, valid only after `defer`. Future statement modifiers follow the same ḥāl rule: head verb, then a participle.
- All run in reverse registration order. Bodies **cannot fail** (no `try`).
- **On a panic, only `defer panicking` handlers run** (innermost first); plain `defer` and `defer failing` do not, because a panic aborts without unwinding. Order: the panicking fiber's `defer panicking` handlers, then `Panic.handler`, then the default trace, then abort. The test runner is its own entry point with its own handler (it fails the test).
- **Panic handler bodies are restricted:** no `alloc` or `suspend` effect (§14; logging is ambient); no `try`; they read only `let` bindings and parameters; they write only to panic-safe sinks (stderr, panic-safe log sinks). `return`, `break` and assignment are errors ("panic handlers can't recover").
- A panic inside a handler aborts at once and prints both messages.
- Handlers are a per-fiber linked list of records, pushed and popped only in scopes that declare one.

**Process-wide hook:**

```csharp
type PanicHandler = Panic -> void uses console     // stored function type: an upper bound

void main() {
    Panic.handler = p => print(p, to: .stderr)
    run()
}
```

- `Panic.handler` is a noun naming the role, not `onPanic` (a stored function field is named for its role, §3.10). `defer panicking (p) { … }` stays the scoped form; `Panic.handler` is the process-wide hook.
- Allowed only as the **first statement of the entry method**, at most once; libraries cannot set it. Anywhere else is a compile error. Same body restrictions as `defer panicking`.
- The handler's bound is `uses console`: it may write to stderr (`print(p, to: .stderr)`; `Stderr.write` stays as the raw, unformatted writer), and it may not allocate, suspend or do other I/O. This is round 2's "implicitly `noalloc` and `nosuspend`" expressed as effects.
- In 0.3 the hook takes a named function `void f(Panic p)` (`Panic.handler = onCrash`); the lambda form needs §3.16 (not in 0.6).
- A panic in any fiber aborts the process; no `scope` catches a fiber's panic (§13.8). (rev 0027)

**Process cleanup hook (0.5.8):** `Process.cleanup = restoreTerminal` names a `void f()` that restores process-wide state (a terminal mode, a lock file) on every way out that the runtime sees. A scoped `defer` is not enough: plain `defer` does not run on a panic or on a fatal signal.

- Set like `Panic.handler`: only in the **leading statements of the entry `main`**, beside `Panic.handler` in either order, at most once; libraries cannot set it (BYN4603). Its body has the restrictions of a panic handler (BYN4604, BYN4605), and its function may not use `alloc` or `suspend`, declared or inferred (BYN4604): it may make `unsafe` `extern c` calls and write to stderr, and it must be async-signal-safe.
- It runs **at most once**, whichever comes first: when `main` returns (after `main`'s `defer`s, before the final flush); when `main` fails (after its `defer failing`s, before the error is reported); on a panic (after the `defer panicking` handlers and `Panic.handler`, before the trace and the abort, the memory-limit panic included); on an unclaimed fatal signal (SIGINT, SIGTERM, SIGHUP, SIGQUIT on POSIX; every console control event on Windows).
- On a POSIX fatal signal the runtime's handler forwards the signal to its managed child process groups and live `Io.start` children (signaled by pid, since `Io.start` children share the parent's group; §13.7), runs the cleanup in the handler (Q1404), then restores the default disposition and re-raises the signal, so the exit status is the signal's (`128 + n`). An inherited `SIG_IGN` is kept. On Windows the console handler runs it and returns to the default handler.
- It does not run on SIGKILL, on a raw C `abort()`, or for a signal an open `SignalReceiver` claims (§13.11). A panic inside it aborts at once, without running it again.

> Round 2 §6: `errdefer` becomes `defer failing`, one head verb with participles; panic handlers run in a known order with restrictions that keep a dying process safe. Codes: BYN4805, BYN4503, BYN4505, BYN4604, BYN4605, BYN4603.

> Revision 0002 items 5, 28: the entry function is written `void main()`, and stderr goes through `print`'s `to:` stream (§10), so a panic is formatted like any other output. Codes: none.

> Round 3 §12, §13: `onPanic` broke the rule against the `on` prefix and repeated the type's name; `handler` names the role, and `uses console` states the old restriction as an effect bound. Codes: BYN2801, BYN4603, BYN5015 (plan).

> Round 3 §19: capturing the modifier at registration means the cleanup decision matches the state the scope was entered with.

### 7.7 `provide` and `context` (partial in 0.6: only the `alloc` and `io` handlers; the other handlers get BYN9200)
`provide alloc: arena, io: Io.Evented(workers: 1) { … }` (`io:`: §13.1) sets implicit context values and effect handlers for the block (§14). `context` is only the value (`context.Io`, `context.allocator`). The `context (…) { … }` block form is rejected with a fix-it to `provide` (BYN6802).

```csharp
let net = FakeNet(label)
provide net: net, clock: FakeClock(at: Date(year: 2026, month: 12, day: 1)) {
    try shipAll(order, by: carrier)
}
assert net.calls == 1

let logs = LogRecorder()
provide log: logs { … }
```

- Handler names are the effects `alloc`, `net`, `fs`, `clock`, `random`, `env`, `process`, `console`, plus `log` and `io` (the `Io` implementation, §13.1); any other name is BYN6101, and `suspend` has no handler. (rev 0027)
- `alloc:` is the one spelling of the allocator handler, the same word as the effect. `provide allocator: arena { … }` is an input form: BYN6805, and `bayan format` and the fix-it rewrite it to `alloc:`. `context.allocator` stays the value (§14). (revised 2026-12-04)
- Inner `provide` blocks override individual handlers and inherit the rest. Handlers are one-shot, so they compile to context passing at zero cost.
- The test runner provides `console` per test as a capture buffer; output is shown when a test fails, or always with `bayan test --verbose`.

> Round 3 §13: `context` named both a value and a block; `provide` is the verb for the block. Codes: BYN6802.

### 7.8 `goto`
Does not exist. `become` performs typestate transitions (§3.17); the spelling of guaranteed tail calls is deferred.

### 7.9 Validation: `requires` (partial in 0.6: not on a plain `type` alias or a generic struct)
On types and fields, `requires` has one meaning: **checked at construction.** A value of a type with `requires` cannot exist in an invalid state.

```csharp
type distinct Email = string requires it.isEmailShaped

@derive(Json)
struct SignupForm {
    Email email
    string username
        requires it.runeCount in 3..=32
        requires it.isAsciiAlphanumeric
    string password
        requires it.runeCount in 8..=128
    i32 age
        requires it in 13..=120

    requires password != email.value  at .password
    requires password != username     at .password
}
```

- `it` is the value being checked; `requires value…` is an input form (BYN7811).
- Each `requires` line is a separate rule and reports its own violation.
- **Field or struct level is decided by content:** a `requires` that refers only to `it` belongs to the field above it; one that refers to other fields is struct-level wherever it appears. A struct-level rule attaches to a field with `at .field` (target-typed to `T.Field`). A `requires` that reads `it` and other fields is an error (BYN7106); split it into an `it` rule under the field and a struct-level rule with `at .field` (revisions 0002 item 27, 0004 item 1).
- **Struct literals of a type with `requires` are fallible:** `try SignupForm { … }` (BYN7107). A distinct type with `requires` is built with `try Email(raw)`; a constant argument is checked at compile time. Construction fails with `ValidationError<T>`, a generic `union error` with one case; decoders report malformed input in the same set:

  ```csharp
  union error ValidationError<T> {
      invalid(List<Violation<T>> violations)
  }
  struct Violation<T> {
      T.Field field
      Rule rule
  }
  union error DecodeError<T> = JsonError, ValidationError<T>
  ```
- `ValidationError` always takes its type argument: a bare `ValidationError` is BYN2703, since without `T` there is no `T.Field`. A function that validates two types lists both: `fails ValidationError<SignupForm>, ValidationError<Address>` (§3.14), and diagnostics print the type arguments.

- **Decoders collect every violation:** `static T fromJson(Untrusted<string> body) uses alloc fails DecodeError<T>`. A caller matches both: `catch switch { .invalid e => … e.violations, .syntax s => … }`.
- Fields of a struct with `requires` cannot be assigned one at a time (BYN7108). Updates go through `with`, which re-checks: `try f with { password: p }`.
- **Drafts** use `T.Patch` (all fields optional, no `requires`); `patch.complete()` returns `T fails ValidationError<T>`. The two-step flow (`T.Patch.fromJson`, then `complete()`) is a paraphrase of `fromJson`: both report the same errors.
- **Rules as data:** the derivation exposes `T.rules: List<(T.Field field, Rule rule)>` at compile time, for web frameworks (HTML5 attributes). A recognized expression shape maps to a `Rule` case; anything else is `custom` and is checked only on the server:

  ```csharp
  union Rule {
      length(Range<i64> bounds)     // it.runeCount in a..=b
      range(Range<i64> bounds)      // it in a..=b
      required                      // non-nullable field
      kind(TypeId id)               // Email, Url, Date (`type` is a keyword)
      custom(RuleId id)
  }
  ```

- (not in 0.6: `pattern(Regex re)` (`it.matches(re)`), with `std.regex` (§15.4))
- Violations are structured (field, rule, parameters) with **no message strings**; frameworks localize them.
- A type with `requires` has **no default value** unless the default satisfies the rules.
- **Preconditions on functions are `expects`,** not `requires`. A type with `requires` is the reusable rule (it fails at construction); `expects` is a relation between parameters:

  ```csharp
  type distinct Count = i64 requires it > 0
  public List<T> take(Count n) uses alloc                  // reusable rule: fails at construction

  public Span<T> slice(Index start, until Index end)
      expects start <= end { … }                           // relation between parameters: traps
  ```

  | | Type with `requires` | `expects` |
  |---|---|---|
  | Purpose | Validating data | Contract between programmers |
  | On violation | Fails, recoverable (`ValidationError<T>`) | Traps, like a bounds check |
  | Checked | Once, at construction; the proof travels with the value | Every call, in every build mode |

  - The clause must be `bool`, a violation is a bug that **panics in every build mode** (`contract violated: <text>`), and a constant argument that violates it is a compile error. When the caller has proven it (for example, the argument's type carries the rule), the check is removed.
  - The clause is pure (BYN7203): it calls only functions whose declared or inferred effects are empty, and builds no text or collection (`alloc`). A `requires` rule of a type is pure as well, but may allocate. Ambient `log` and `panic` are allowed. For an effect-polymorphic call (§14), the effects of the function passed at that call site count. How many times the check runs, and on which side of the call, is unspecified. (rev 0022)
  - An outside-world fact is a business outcome, not a bug: check it in the body with `fail .x unless …`. (rev 0022)
  - `requires` on a function is an input form for `expects` (BYN7812).
  - An `expects` that reads an `Untrusted<T>` value is a compile error (BYN8104): trapping on outside data would let a request crash the program.
  - A lint flags an `expects` that reads only one parameter and suggests a type with `requires` (BYN7901).

- `x in a..=b` is a boolean range test.
- `requires` drives boundary-test generation (§20).
- Which tool: non-null types (no check), types and fields with `requires` (valid by construction, all violations reported), function `expects` (bugs), `fail .x unless …` (business outcomes).
- (not in 0.6: proof-based check removal, property-test generation from `requires`) BYN2322, which marked `requires` on fields and distinct types as not built, is retired: `docs/diagnostics/BYN2322.md` (revision 0006).

> Round 2 §7: one contract form, and a bug panics in every build instead of being skipped in `fast`. Codes: BYN7103, BYN7104, BYN2322 (retired, revision 0006).

> Round 3 §11, O3, O4: checking at construction makes validity a property of the type, so `T.Validated`, `validated()` and `Validate` are gone; `it` matches lambdas; `at` reuses a particle instead of adding `on`; a function precondition is a different job from validating data, so it gets its own word, `expects`. Codes: BYN7811, BYN7812, BYN7105, BYN7107, BYN7108, BYN7106, BYN7901, BYN8104.

---

## 8. Errors

```csharp
public Money parse(string text) fails MoneyError                 // one set
public User signUp(SignupForm f) fails EmailError, SignupError   // several
public User signUp(SignupForm f) fails SignupFailure             // named set
Response handle(Request r) fails                                 // inferred: private functions only
```

```csharp
let resp = signUp(form) catch switch {
    EmailError      => .badRequest("Invalid email"),
    DbError.timeout => .unavailable,
    DbError e       => .serverError(e),
}
```

- **Public functions must list their errors.** The language server shows inferred sets as inlay hints.
- **`fail .x` leaves with an error; `return` always returns a value.** In `Response handle(Request r) fails DbError`, `return .badRequest` is a `Response` and `fail .timeout` is an error. The case must be in the `fails` clause (BYN4203), and a function that cannot fail cannot `fail` (BYN4303). `fail .x if cond` and `?? fail .x` follow the postfix rules (§7.3). `return .x` in a function that fails, where the return type has no case `.x`, is an input form with a fix-it to `fail .x` (BYN4801).
- Variants are namespaced by their set (`EmailError.invalid` ≠ `UrlError.invalid`); an ambiguous `.invalid` is an error.
- Call sites: `try f()` propagates; `f() catch value`; `f() catch return …`; `f() catch switch { … }` (exhaustive; each arm is a pattern over the error union and binds its own name, `DbError e => …`); `f() catch (Set.variant) …` handles some and propagates the rest (which must appear in the caller's `fails`). There is no `catch (e)`.
- **The fallback reaches to the right** (Q1314): `a catch x && y` would mean `a catch (x && y)`, so a comparison, `&&` or `||` in a fallback that is not inside parentheses is BYN1304; `bayan format` adds them without changing the meaning. A parenthesis right after `catch` holding an operator expression is the fallback, not a `(Set.variant)` filter. Write `(a catch x) && y` to test the result. `??` is unchanged (§6.1).
- `f() catch { … }` runs a block when `f` fails. On a `void` call the block may complete normally. When `f` returns a value, the block has no value to give, so it must not complete normally: it ends in `return`, `break`, `continue`, a panic or another `never` expression (`let n = parse(s) catch { return -1 }`), and a block that can fall through is BYN4403. A brace body of comma-separated `name: value` fields is a target-typed struct literal, not a block: `f() catch { x: 1 }` gives that struct value. `catch {}` is an empty block, so an empty struct handler names its type: `f() catch P{}`.
- Built-in error sets, numbered first in declaration order: `IoError`, which is extensible (§3.13) (codes 1–14; `signaled(i32 signal, string stdout, string stderr)` is 10, `timeout(Duration after, string stdout, string stderr)` 11, `closed` 12, `lineTooLong(i64 limit)` 13, §13.7, and `alreadyExists` 14, from `Fs.rename` onto a non-empty directory and from the calls that refuse a taken name, §15.1), `Utf8Error` (`invalidSequence`, code 15, from `string(bytes)`, §3.2), `ParseError` (`badDigit` 16, `overflow` 17), `DeadlineError` (`exceeded` 18, §13.2) and `ChannelError` (`closed` 19, §13.6); user error variants are numbered from 20. The numbers are not part of the language. (rev 0027)
- **Cancellation is not an error** (§13.3): it is in no `fails` list, and no `catch` handles it; it passes through to the canceled scope's boundary.
- The number of an error case is not part of the language: no expression reads it, it is not the process exit code, and it may differ between two compiler versions; adding a case to a built-in set shifts every later number. What is promised: case names, payload shapes, and the exit code given by `@exitCode` (1 when absent). C code that links the runtime uses the `BYN_IO_*` names from `bayan-rt.h` with the runtime of the same compiler version, and `BYN_RUNTIME_VERSION` is bumped by every change that moves a built-in code.
- **`e.name` is the case's name** (Q1434), a `string`, as on an enum (§3.13): `timeout` for `DbError.timeout`. It works on a caught error, on `Result.err` and on any other error value, of one set or several; a payload case gives its name only. The text is static, so it may outlive the error. `$"{e}"` differs: it prints the first line of the case's doc comment, and the name only when there is none. Where a pattern names the case and binds the error (`.badName e => …`), a payload field named `name` is read instead.
- Payloads: `union error ParseError` with cases `badDigit(Bytes at)` and `overflow`, one per line (§3.14).
- **`try` is a prefix operator**, at the prefix tier with `!`, `-` and `move` (right-associative). Its operand is the postfix chain after it: calls, member access, indexing, `!` and `?.`. `try loadConfig().port` is `try (loadConfig().port)`, and `assert try count("42") == 42` is `assert (try count("42")) == 42`. (revised 2026-12-04)
  - **The chain only.** `try` reaches nothing inside call arguments or index brackets: `f(try g())`, `arr[try idx()]`, never `try f(g())` for a failing `g` alone. It is legal when at least one step of the chain can fail (`try loadConfig().port`, `try parse(s)!`).
  - **Each failing operand needs its own `try`:** `let total = try count("1") + try count("2")`, `try a() ?? try b()`, `try a() and try b()`. Without it the operand's failure is not handled (the call's `fails` is BYN4300). `try x is T` is `(try x) is T`, and `return try f() + 1` is `return (try f()) + 1`.
  - **Prefix operators.** `!try f()` and `-try f()` are fine. `try !f()` and `try -f()` are BYN4305 with the fix-it `!try f()`; `try` before a prefix operator is legal only when that operator can fail.
  - **`with` belongs to the chain.** In `try f with { password: p }` the copy re-checks the `requires` of its struct (§9), and `try` handles that failure as well as one of `f` (Q1422).
  - **Parentheses hide the chain.** `try` never looks inside them: `try (a() + b())` is BYN4305.
  - BYN4305 is "`try` on an operand that cannot fail". `try` binds tighter than `catch`, so `try f() catch g()` propagates on `try f()` and leaves `catch` with nothing to handle (BYN4304); `try (f() catch g())` is BYN4304 if `g()` cannot fail or BYN4305 suggesting `try g()` if `g()` can fail (Q1314 settled).
- Debug builds record **error return traces**.
- `@status(400)` maps a variant to HTTP; the client sees a generic message unless the variant is `@public`. `@exitCode(n)` maps to a process exit code when `main` fails (default 1).
- **Panics abort** with message, error return trace and stack trace. No unwinding in v1; only `defer panicking` handlers and `Panic.handler` run (§7.6). Tests catch panics per test.

> Round 2 §5, §6, §15: errors bind per arm of `catch switch`; `--explicit` is gone, so inferred sets are inlay hints. Codes: BYN4804, BYN4803.

> Round 3 §18: one scope rule for `try`, with no exceptions to memorize. Codes: BYN4305.

> Revised 2026-12-04 (revision 0028): `try` covered everything to its right, so `assert try count("42") == 42` was BYN4305; it now binds like a prefix operator over its postfix chain, and the failing piece needs no parentheses. Codes: BYN4305.

> Sūq review A2: in a function returning a union that also fails, `return .badRequest` and `return .overflow` looked identical. Codes: BYN4801, BYN4203, BYN4303.

---

## 9. Memory

### 9.1 Where values live

| Place | How | Freed |
|---|---|---|
| Stack | Locals, `stackalloc` | Scope end |
| Arena | `context.allocator` or explicit `Arena` | Arena end, all at once |
| Heap | `Owned<T>` via an allocator | When the owner is disposed |
| Static | Literals, `const` | Never (`.rodata`) |

### 9.2 Allocators
`Arena`, `Pool<T>`, `FixedBuffer`, `General` (debug mode detects leaks, double frees, use-after-free), `Page`.

`Arena` is `unique` (§3.11): freeing it frees everything in it, so a second handle would point at freed memory. `let b = a` on an `Arena` is an implicit copy of a `unique` value and is BYN3223, with the fix `let b = move a`; after the move, a use of `a` is BYN3203. Pass an arena by `ref` to share it (Q1317). (revised 2026-12-04)

| Entry point | Default `context.allocator` |
|---|---|
| `main` | `General` |
| HTTP request | Per-request `Arena`, with a memory cap (default 16 MiB) |
| Script | Never-freed `Arena` |
| Test | `General`, leak-checking (a leak fails the test) |
| Spawned child (§13.2) | The child's own child `Arena`, freed when the child ends; its result or error payload is copied into the parent's allocator |

### 9.3 Ownership
`unique` types move with `move` and are disposed exactly once. Using a moved value is a compile error.

- **`x = x with { … }` is a move.** When an assignment's target is the variable its `with` expression reads, the old value is consumed: no copy, no BYN3223, for `unique` and every other struct. Assigning a `with` of a `unique` value anywhere else (`let copy = tx with { … }`) needs `move tx`: `let copy = move tx with { label: "copy" }` (BYN3223 otherwise). Revisions 0007, 0008.

- **Assigning over an owning place disposes of the value it held.** `xs = …`, `h.items = …` and `rows[i] = …` dispose of the old value once the new one is computed, so the assignment is a structural change (§9.4 rule 5: BYN3323 while a borrow of the place is alive); `x = x with { … }` carries the old value over and disposes of nothing. A local or `move` parameter that is returned, or named in the payload of `fail`, moves out before the cleanups run; any other unique value in an error payload needs `move` (BYN3223). (Q1229, revised 2026-12-11)
- **Only a local or a `move` parameter can be moved from.** Moving out of a field, element or plain parameter is a compile error (it would leave a half-moved value). `x.take()` moves the value out of any place it can write and leaves that type's empty value behind: `let items = ledger.items.take()` leaves `ledger.items` an empty list. `take()` exists on `List`, `Map`, `StrBuf` (empty value: an empty one) and on optionals of those (`null`); on any other type it is BYN3205, and on a place that can't be written (a `let` local, a plain parameter) it reports the usual mutation error. `map[k].take()` panics on a missing key, like `map[k]`.
- **Pattern bindings on a `unique` subject borrow.** `switch x` and `x is …` bind borrows of `x`'s parts, so `x` stays usable after the switch. `switch move x` moves `x` into the switch, and its bindings then own their parts; `x` is moved afterwards on every path. The subject must be a local or a `move` parameter (BYN3213 otherwise). An owning pattern may not bind a value and a part of it, through both sides of an `and` or through a designation with bindings inside it (BYN3214): two bindings would own one storage. Two bindings overlap only when one's path is a prefix of the other's, and only bindings of a `unique` type count (`{ a: { b: let x }, a: { c: let y } }` and `{ items: let x, items.length: let n }` are accepted). In a `when` guard of an owning switch the arm's bindings and their parts are read-only (BYN3215): a guard that fails gives the value back to the switch. As an expression the subject needs parentheses, `(move x) switch { … }`: `move x switch { … }` parses as `move (x switch { … })`.

> Round 2 §4: no parentheses around a `switch` subject. Round 3 deliverable 4: `length` is the size name.
- **Debug builds check ownership at runtime.** Each `unique` allocation records its current owner and every move updates it; a second owner, or a read through a moved-from local, panics with both source locations, in the usual panic format: `second owner of List<i64>: owned since a.byn:3` or `use of moved List<i64>: moved at a.byn:4`, followed by `  at a.byn:5`. Safe and fast builds compile the checker out. Rules here hold outside `unsafe`, where raw pointers may alias.

### 9.4 Borrowing and regions (no lifetime annotations in the common case)
1. Every scope that frees memory is a region (function locals, arenas, requests).
2. A borrow (`ref`, `Span<T>`, `string` slice, or a struct containing one) carries its source's region; the compiler infers it.
3. **A borrow cannot be stored anywhere that outlives its region.** Fix: `.copy()` or `.copy(to: arena)` (strings, §3.2; collections, §16) or `move` into an `Owned`.
4. A returned borrow derives from **all** borrowed arguments unless narrowed: `string head(string s, at string sep) borrows s`.
5. **While any borrow into a value is alive, the value cannot be structurally modified.** Passing `x` and `ref x` in one call is an error. A call to a `ref this` method modifies its receiver's root local, so `lexer.push(t)` is an error while a borrow of `lexer` is alive. Loans are tracked per root local, not per field. A `ref this` call on `this` modifies only the fields its body, or a method that calls on `this`, changes: by a structural change, or by storing a value over a field or an item that owns storage (`items[0] = …`, Q1436).
   **A pattern binding borrows the place it views** (Q1436). A name bound by `if let`, `while let`, `not null let`, a `switch` arm or a property pattern, whose value owns storage and is read in place, borrows that place: a field, a nested field, an item, a payload or the value behind an `Owned`. Until its last use, the place, any place containing it and any part of it may not be replaced, cleared or grown (BYN3323) or moved (BYN3324), by an assignment, by a method called on the struct, or by a function that gets the struct or the field by `ref` or as a writable `dyn ref`. A method, or a function that gets the struct by `ref`, changes only the fields its body, or a function or method it passes the struct on to, changes; one whose body is not known (a function value, an interface method) changes all of it. A change of another field is legal. A change in one arm of an `if` or a `switch` does not end the binding for a sibling arm, since one run takes one arm; inside a loop that the binding outlives, or with a `defer` around the change or the use, it does. The rule holds for every borrow. A task that reads the binding holds the place until its `join()` or the end of its `scope`. A change on a branch that then returns or continues still ends the binding: a use on a later line is an error, though no path reaches it after the change; return from the other branch, or copy the value first. In one call, passing a struct by `ref` beside such a binding, a view of it, or a method receiver read inside that struct is an error when the callee changes what these view (BYN3326).
   **A writable view is exclusive** (Q1320). From where a `Span<T>` or a writable `dyn ref` is taken until its last use, only the view may use the place it views: a read, a `length`, another view or a pass-on is BYN3327; a write is BYN3323 and a move BYN3324. The view may be used freely, and other fields of the same struct may be read. A writable view of a list or array whose items own storage may not be taken while another borrow of it is alive (BYN3323), since a store through the view frees the item it replaces. For the same reason a change of an item through the view (`s[0] = …`, `s[0].append(x)`), through a copy of it, or by a call or lambda that is given it is a change of the list or array it views: a borrow of an item's storage, or a `for` over the view, may not be alive then (BYN3323, Q1436). One call may not take a writable view of a place and also the place or another view of it (BYN3327); a plain value read for the same call (`fill(xs.mutableSpan(), count: xs.length)`) is legal, as beside `ref xs` (rule 9).
   A method whose return type is a span may return a borrow of its own receiver's fields: in `struct Lexer` with a field `List<Token> tokenList`, a property `ReadOnlySpan<Token> tokens => tokenList.span`. At the call site the result borrows the receiver, and rules 3 and 5 apply to it as to any borrow of the receiver. A `string` view of an own field, a span inside a returned tuple, and a borrow of a local's storage are still rejected (BYN3306).
6. `arena.reset()` requires exclusive access.
7. Literals and `const` data are static and may go anywhere.
8. **A borrow stored in a struct field binds the struct to the referent's region.** A struct that holds a reference (a `Span<T>`, a `ReadOnlySpan<T>`, a borrowed field) never outlives the referent, cannot be returned past its owner, and its owner cannot be modified while it is alive (rules 3 and 5). `Rows<T>`, `Subscription` and the span views rely on this.
   - A struct holding a mutable reference (`Span<T>`, a `ref` field) is implicitly `unique` (§3.11): it cannot be copied, so two mutable aliases cannot exist. Copying one is the use-after-move error of any `unique` value. Read-only references (`ReadOnlySpan<T>`) copy freely.
   - Fibers (§13.2): a `Task<T>` borrows its `scope`, so it cannot be stored or returned past it. A child may borrow the parent's locals until its task is joined or the scope ends, because no child outlives its scope; while it holds the borrow, rules 3 and 5 apply to the parent and siblings (BYN6214, BYN3323, BYN3324). A task given a view (`xs.span`, a slice) or an item that owns storage holds the place it comes from in the same way: until the task ends, that place may not be changed, neither as a whole nor one item of it (`h.xs[0] = 4`, BYN3323), and no writable view of it may be taken unless the task's own view is writable; other fields of the same struct stay free when the argument names the field it views (`h.xs.span`) or is a `let` whose value does, and count as part of the place when the view comes from a `var` or a call. A narrowed `T?` (`if h.xs is not null`) is the place of the optional itself, for a task's view and a local's alike. A task given a writable view of items that own storage holds the place alone. A `defer` of the `scope` body runs before the tasks are joined, so it counts as a change while they run. A slice that only becomes a `ReadOnlySpan`, or is only read, is a read. A channel item may not hold a reference in phase 1 (BYN6213, §13.6). (rev 0027)
9. **A call's arguments take effect in source order, left to right** (L072). The receiver `this` counts as the first argument. An argument lends its place when it is passed by `ref`, or by value with a type that is not a plain value (a number, `bool`, `rune`, enum, or an aggregate of only those): `string`, `List`, `Map`, `StrBuf`, their optionals and structs holding one. A later argument of the same call may not change a place an earlier argument lends (BYN3323), where a change is an assignment, `take()`, `move`, a `ref` or `out` argument, or a `ref this`/`move this` method:
   - lent by value, any change of the same path, a prefix of it or a path extending it: `greet(guest, by: rename(ref guest))`, `greet(party, by: rename(ref party.host))` and `show(xs, by: xs.take())` are errors;
   - lent by `ref`, only a change of a strict prefix whose storage can move (a list or map element under it, an optional payload, a resizable container), or that switches a union or optional variant or rebinds a handle on it: `bump(ref xs[0], by: grow(ref xs))` is an error, `f(ref c, by: g(ref c))` and `f(ref c.x, by: g(ref c))` are not.
   A value read before a later change (`show(a: xs is null, by: xs.take())`, `count(ys.length, by: ys.take())`) and a change before a later read (`greet(rename(ref guest), by: guest)`) are legal. Two overlapping `ref` arguments (`link(ref c, to: ref c)`, `f(ref c, to: ref c.x)`) are BYN3326 (rule 5). A `catch` handler's changes count unless it diverges, and a `?:` or `??` argument lends every branch: `f(true ? xs : o, by: grow(ref xs))` is an error.
10. **A borrow does not live across a `yield`** (revision 0029, spec 023 OQ8). A generator's value may be moved between two steps, so a borrow of its own storage would dangle. In a generator, a local, pattern binding or capturing lambda whose type may borrow (rule 2, and function types) is an error when a `yield` follows it in its scope, and so is a `for` over a borrowing value whose body yields (`for x in a[0..3] { yield x }`): BYN4715. Parameters are copied into the value and may not borrow (BYN4706), and the item type may not borrow (BYN9214); rule 8 may later let a generator hold a borrowed parameter, bound to the referent's region. Fibers need no such rule: a fiber's stack never moves.

> Round 2 §9: mutation is declared with `ref this`, not inferred. Codes: BYN3113.

> Round 3 §31: a stored reference follows the region rules of any borrow; implicit `unique` rules out two mutable aliases, and the fiber rule keeps a reference from outliving its referent on another fiber. Codes: BYN6213.

### 9.5 Uninitialized memory (not in 0.6)
`stackalloc T[n] uninit` yields `Uninit<T>`, which cannot be read. Writing APIs return the initialized prefix as a `Span<T>`. A runtime-sized `stackalloc` requires a bound: `stackalloc u8[n] max 4KiB`.

> Round 2 §15: C# type names are accepted in type positions (BYN1030 is retired). Codes: none.

### 9.6 Handles (not in 0.6)
`Pool<T>` + `Handle<T>` (index + generation, 8 bytes) for graphs and long-lived data; stale handles are detected.

Trees and graphs use typed indices first (§3.5; the idiom is in `docs/bayan-style.md`), with no per-access cost. Generational handles, which catch a stale index after deletion at the cost of one compare per access, are added only when the selfhost AST or Sūq shows the need.

> Round 3 §31: typed indices cover trees with zero overhead, so handles wait for a demonstrated need.

### 9.7 Bounds and `unsafe`
Bounds checks apply in **every** build mode; the compiler removes only those it proves redundant. Raw pointers, pointer arithmetic, `bitcast` on non-plain types and `extern` calls require `unsafe`, where region checks do not apply to raw pointers. What a callee allocates under a `provide` written there, and stores, is checked as anywhere else (BYN3305, Q1445).

### 9.8 No GC tier
There is no GC tier and no `Gc<T>` handle (revision 0019, round-4 batch 1).

> Round 2, carried over from round 1; the future-GC shape it fixed was withdrawn in round-4 batch 1. Codes: BYN1044.

### 9.9 Process ceiling
Every program, the compiler included, stops with a panic when its process footprint passes a ceiling: `memory limit exceeded: this process holds 4.1 GB, the limit is 4 GB (set BAYAN_MAX_MEMORY, e.g. 16G, or 0 for no limit)`. The ceiling is the environment variable `BAYAN_MAX_MEMORY`, read once at the first check: a whole number of bytes with an optional `K`, `M` or `G` suffix (either case, 1024-based); `0` turns it off; unset or empty is 4 GiB; any other value keeps 4 GiB and prints `bayan: BAYAN_MAX_MEMORY=<value> is not a size; using 4G` once on stderr. The runtime checks after every `min(64 MiB, limit/16)` bytes a thread asks the general allocator or an arena for; the footprint is `phys_footprint` on macOS, `VmRSS + VmSwap` on Linux and `PrivateUsage` on Windows; a target with none of these (wasm32) is not checked. The panic is an ordinary one (`defer panicking` runs, stdout is flushed, children are killed); before it the ceiling rises by 256 MiB, so a program that goes on leaking trips again. (Plan 033, owner 2026-12-13.)

The ceiling is chosen in this order, the first that applies winning: a call to `Memory.setLimit(i64 bytes)`; a `BAYAN_MAX_MEMORY` that is set and not empty; the `memoryLimit` of the program's `package.byn` (§19.2), baked into the executable; 4 GiB. A malformed `BAYAN_MAX_MEMORY` falls back to `memoryLimit` or 4 GiB, and the stderr line names that size. `Memory.setLimit` takes effect at once on every thread: `0` turns the ceiling off, a negative value panics (`Memory.setLimit: <n> is not a size`), and a later trip reads `(set by Memory.setLimit)` instead of the `BAYAN_MAX_MEMORY` hint. `Memory.limit()` is the ceiling in force, `0` for none. Both have the `env` effect (§14; Q1388). `bayan test` and the golden runner give each test process `BAYAN_MAX_MEMORY=2G` unless its package sets `memoryLimit` (a run case's `.env` wins), and pass no inherited value to test processes or to the C compiler; `bayan run` passes the caller's environment. (Plan 036, owner 2026-12-15.)

---

## 10. Parameters and arguments

| Modifier | Meaning |
|---|---|
| *(none)* | Read-only; the compiler passes by value or by reference based on size |
| `ref` | Mutable borrow |
| `move` | Ownership transfer (required for `unique` values) |
| `out` | C# compatibility; prefer returning `T?` or a tuple |
| `in` | Accepted, redundant; removed by the formatter |

Modifiers precede the parameter's type: `ref StrBuf buffer`, `move File file`.

**Argument particles.** A closed set of role particles (Arabic مِن/إلى/بِ) labels a required parameter after the object when one fits its role:

| Particle | Role |
|---|---|
| (none) | The object being acted on |
| `from` | Source or start |
| `to` | Destination or recipient |
| `until` | Exclusive end |
| `through` | Inclusive end |
| `at` | Position or time |
| `by` | Means, or a replacement or fill value |
| `for` | Beneficiary or purpose |
| `as` | Role |
| `with` | Companion, configuration, service or context (never a replacement) |
| `into` | Destination container, filled in place |

```csharp
public void copy(from Path src, to Path dst) uses fs fails FsError
public void transfer(Money amount, from Account payer, to Account payee) fails LedgerError
public void insert(ref this, T item, at Index i) uses alloc
public void remove(ref this, from Index start, until Index end)

copy(from: a, to: b)
try ledger.transfer(amount, from: alice, to: bob)
lines.insert(x, at: 3)
xs.remove(from: 2, until: 5)
```

- A function has at most one unlabeled parameter, the object (BYN5004). **The receiver does not count** as the object. Every other required parameter takes a label, fixed at its declaration: the particle that fits its role (`from`, `to`, …), otherwise its own name. `string? readLine(i64 max)` is called `readLine(max: 4096)`, and `Channel.open(capacity: 64)` likewise. The first required parameter without a particle is read as the object, whose name a call may write or leave out (Q1421). Call sites must write the declared label (BYN5104) and cannot choose another. An unknown particle is BYN5101. BYN5004 and BYN5006 are no longer reported (Q1312, 0.5.9). The style lint `particles.ownName` (BYN5932, `bayan check` only; a suggestion by default) reports an own-name label that says what a particle says: `source`/`src` (`from`), `destination`/`dest` (`to`), `via`/`using` (`with`). (revised 2026-12-04)
- **Optional parameters** are named parameters with defaults. They may take a particle when one fits their role (`log(m, as: .debug)`, `FakeClock(at: …)`); otherwise they use their name (`timeout: 5s`).
- **Exempt:** a `rest` tail (below); the generated constructor of a struct marked `@positional` (§4.4; its static factories and methods are not exempt), whose components are the same kind and universally ordered (`Point(3, 4)`, `Vec3(1.0, 0.0, 0.0)`; not `Date`, which keeps `Date(year:month:day:)`); `extern` declarations; operator declarations; union and state payloads (fields, not parameters); laws.
- **A particle appears at most once per signature (O12, BYN5102).** Group the values in a struct or choose another particle.
- Particle words are not member names (§5.2).
- The particles are part of the function's name (`copy(from:to:)`).
- The set is closed for user code and grows only through spec revisions (`until` and `through` were added in round 3, `with` and `into` in 0.5.8). `for`, `as` and `with` are keywords elsewhere; as particles they appear only in label position (`for:`, `with:`) or before a parameter's type, which is unambiguous.
- `through` is for an inclusive end only: the parameter it labels is a value with an order (an integer, `rune`, enum, unit, …), never `ref` or `out` scratch state or a result. The style lint `particles.through` (BYN5931, `bayan check` only, never a build; a warning by default since 0.5.9) reports the rest. The style lint `params.resultStruct` (BYN2931, `bayan check` only; off by default) reports a function with more than one `out` parameter, or a `ref` parameter that is only ever assigned whole: return a value or a result struct. `with` carries a companion or configuration value (`render(page, with: options)`, `search(text, from: 0, with: ref vm)`; a replacement goes on `by`: `replace(at: r, by: text)`); `into` names the container a call fills in place (`format(value, into: ref buffer)`), as the `xInto` derived names do (§5.2).
- `bool` parameters must be passed by name.
- Particles supersede the same-type naming rule and its exemptions for required parameters; BYN2506 and BYN2307 retire when particles are implemented.
- Overloads may not differ only by `ref`/`out`. Default parameters as in C#.

> Round 3 §15, O6, O12: a particle names the argument's role, so call sites read as sentences and swapped arguments become label mismatches; `until` and `through` name the two ends of a range, and a repeated particle would make a label ambiguous. Codes: BYN5004, BYN5104, BYN5006, BYN5101, BYN5102.

**Overloading.** Overloads may differ by particle set (`move(from:to:)` vs `move(_, by:)`) ; type-based overloads are not in 0.5 (rule 1, BYN2002). The checks run at the **declaration**, so a call never needs C#-style ambiguity resolution:

1. (not in 0.6: type overloads) Until overloads exist, two same-name functions with different parameter types are a BYN2002 duplicate declaration, never first- or last-wins. Overloads that differ only by type must not overlap through any implicit conversion (finer units, integer widening, state widening). `void f(Grams g)` beside `void f(Kilograms k)` is an error, because `Kilograms` converts to `Grams` (BYN2523).
2. (not in 0.6: type overloads, rule 1) Overloads may not differ only by function-type parameters, since `it` lambdas need one target type.
3. (not in 0.6: type overloads, rule 1) Defaults may not make two overloads accept the same argument list.
4. (not in 0.6: type overloads, rule 1) A reference to an overloaded name needs a target type: `let (i32 -> i32) f = abs` (BYN2524, reserved).
5. (not in 0.6: type overloads, rule 1) Type variation over number families uses generics, not overloads: `public T abs<T>(T x) where T : ISignedNumber<T>`.

```csharp
public void remove(ref this, at Index i)
public void remove(ref this, at Range<Index> r)        // ok: no conversion between Index and Range<Index>
```

**Variadic parameters: `rest`.**

```csharp
public void print(rest ReadOnlySpan<IDisplay> items, to Stream stream = .stdout) uses console

print("total", total, "for", order.id)
let p = Path.join(root, "orders", $"{id}.json")        // rest ReadOnlySpan<PathSegment>
let top = max(a, b, c)                                  // rest ReadOnlySpan<T> where T : IOrder<T>
print(..names)                                          // spread an existing collection
```

- `rest` applies to the last positional parameter only. Its type is written out (`ReadOnlySpan<T>`), so the type inside the body is the type in the signature.
- `items` is **borrowed for the call** and cannot be stored; keeping the values needs an explicit copy (`items.copy()`, which returns a `List<T>` and `uses alloc`; BYN3307).
- **Zero allocation:** the caller reserves the argument slots in its own stack frame (the count is known at the call site). Each slot is the value itself, or for an interface element type a 16-byte interface value (data pointer plus vtable pointer) that points at the original, so nothing is boxed or copied. The callee receives a pointer and a length. C# `params object[]` allocates an array and boxes every struct.
- **Spread:** `..x` in an argument position passes an existing collection's span without copying.
- **Named optional parameters may follow the `rest` parameter** and can only be passed by name.
- `params` (C# habit) and `T... items` are input forms for `rest` (BYN1826).

> Round 3 §24: variadic calls without a heap array or boxing, and overloads checked where they are declared. Codes: BYN1826, BYN2523, BYN3307, BYN2524.

> Revision 0002 item 28: `print` takes `to Stream stream = .stdout`, so stderr is written with `print(p, to: .stderr)` through the same formatting; `Stderr.write` stays the raw writer. Codes: none.

**Mutating members: `ref this`.** `mut` is not a keyword.

```csharp
public void add(ref this, CartLine item) fails CartError { … }
public bool isEmpty => lines.isEmpty          // read-only: the default
```

- Read-only is the default for every member. `ref this` must be the first parameter. A member whose body modifies `this` (or calls a `ref this` member on it) without declaring `ref this` is an error with a fix that inserts it. Operators cannot take `ref this` (§6.7).
- Calling a `ref this` member on a `let` is an error with a fix to `var`.
- Passing for mutation uses `ref` at the call site: `fill(ref cart)`.
- Mutating a value while it is borrowed (for example, inside `for line in cart.lines`) is an error (§9.4 rule 5).
- Indexing a `List` or `Map` reads the element: `m["a"]` is a value, and passing it where a writable `Span` or `ref` is expected is BYN3104. To change a stored element in place, call a `ref this` member on it or take `ref map.slot(k)` (§16), with no silent copy: `stats.getOrAdd("api").record(12ms)` changes the stored value. On a `let` collection it is the `let` error above.

> Round 2 §9: mutation is declared, not inferred, so a signature tells the reader what a call can change. Codes: BYN3100, BYN3113, BYN3116, BYN3115.

---

## 11. Generics (partial in 0.6: no generic methods on types, no calls to generic interface methods)

```csharp
T max<T>(ReadOnlySpan<T> xs) where T : IOrder<T> { … }
struct Ring<T, const i32 N> {
    T[N] items
    i32 head
}
interface IRepository<T, K = T.Id> where T : IEntity<T> { … }
```

| Constraint | Meaning |
|---|---|
| `T : IA, IB` | Implements interfaces |
| `T : struct` / `T : unique` | Copyable / move-only |
| `T : default` | Defaultable |
| `const i32 N` | Compile-time value parameter |
| `E.Item : INumber` | Constraint on an associated type |

> Round 2 §15: C# type names are accepted in type positions (BYN1030 is retired). Codes: none.

- Constraints are **checked at definition**.
- **No variance.**
- **Specialization: the specific overrides the general** (Pāṇini). Hand-written beats derived; instance beats extension; concrete beats generic; more specific constraint beats less specific.
- **Generics are monomorphized** in every build mode: each instantiation is compiled for its concrete types (one C function per instantiation, named by its mangled type arguments), so a call through a type parameter is a direct, inlinable call. Interface values (`IDisplay` as a type, `rest ReadOnlySpan<IDisplay>`) are the explicit way to ask for dynamic dispatch, as `{data, vtable}` pairs.
  ```csharp
  public T max<T>(ReadOnlySpan<T> xs) where T : IOrder<T> { … }   // static: one copy per T
  public void print(rest ReadOnlySpan<IDisplay> items, to Stream stream = .stdout) uses console  // dynamic: one copy, vtable calls
  ```
- Inference from arguments; explicit type arguments only when nothing can be inferred.
- `List<T, I>` takes an optional second type argument, the index type (`List<Money, RowId>`); plain `List<T>` indexes with `Index` (§3.5) (not in 0.6).
- No higher-kinded types. Variadic generics: v2 candidate.

> Round 3 §30: one compilation strategy in every mode keeps a debug build's dispatch the same as a release build's; dynamic dispatch is chosen by writing an interface value, never by the build mode.

> Revision 0002 item 28: `print` takes `to Stream stream = .stdout`, so stderr is written with `print(p, to: .stderr)` through the same formatting; `Stderr.write` stays the raw writer. Codes: none.

---

## 12. Comptime (not in 0.6)

### 12.1 Where it runs
`const` declarations, `comptime { }` blocks, `const` parameters, type-returning `comptime` functions, derivations, program queries.

### 12.2 Sandbox
Deterministic. Allowed: pure computation, reading files by **literal path inside the package** (hidden and VCS-ignored files refused unless listed in `comptimeAllow`), type reflection, raising diagnostics. Not allowed: network, clock, randomness, writing files, environment variables (pass through `build.byn`). Every file read is recorded in the lockfile.

### 12.3 Budgets
10,000,000 interpreter steps and 256 MiB per top-level evaluation; raise per function with `@comptimeBudget(n)`. A dependency's budgets cannot be raised by its dependents. Steps, not time, keep results identical on every machine.

### 12.4 Semantics
- Runs on the build machine with the **target's** layout rules (pointer size, endianness, alignment).
- Comptime numeric operations and conversions produce the same bit-for-bit results as the compiled program, except in functions marked `@fastMath`, which comptime ignores (§17). (rev 0024)
- Values crossing into runtime must be const-serializable and land in `.rodata`.
- `typeof(T)` returns `TypeInfo` (name, fields, methods, interfaces, attributes, size, align, kind).
- `comptime for`, `comptime if`, `this.[field]` field access.
- `comptime if Target.os is .windows { … }` replaces `#if`; all branches are type-checked for all targets (spec 031):
  - **Place.** A statement, or a file-level item whose branches hold declarations (functions, types, `extern c` blocks with their `@link`). Not in a type body, a parameter list, an expression, a postfix modifier or around `import`; no `comptime unless`, `comptime if let` or `else comptime if` (BYN0508). Only a function may repeat a name in disjoint branches: a `const`, struct, union or enum of one name in two of them is BYN2002, so a per-target value is a function (a per-target `const` is not in 0.5; Q1384).
  - **Condition.** Only `Target.os is P` / `Target.arch is P` (and `is not`), `P` a case or an `or` of cases, joined by `and`/`&&`, `or`/`||`, `not` and parentheses (BYN0503; `==` gets a fix to `is`). An unknown case is BYN2021 with the nearest case. Each branch has a set of targets (§21 names); an empty one is BYN0901 (warning).
  - **Build.** The build target is `--target`, else the compiler's own machine (BYN9105 when that is no Bayān target). Only the taken branch reaches the C: no code, literal, prototype, `@link` line or test of another branch. A test in a branch not taken counts as skipped ("for other targets"). The C has no `#if` for it.
  - **Checking.** Every branch is checked on every build, so diagnostics do not depend on `--target`. A function declared in branches is usable where its branches cover every target the use can run on (BYN0505); declarations of one name in disjoint branches share one signature (BYN0506); a `public` function is declared for every target (BYN0505).
  - **`@link(…, os:)`** inside a branch: an `os:` no target of the branch has is BYN0507; one every target of the branch has is redundant, BYN0902 (warning), removed by `bayan fix` and `bayan format`; `@link(framework:)` is not refused in a branch taken only on macOS.
- `Os` (`linux`, `macos`, `windows`, `wasi`) and `Arch` (`x64`, `arm64`, `wasm32`) are built-in enums, in scope with no import; `Target.os` is an `Os` and `Target.arch` an `Arch` in all code (`if Target.os is .windows`, `switch Target.arch`), constant with `--target`, chosen by the C preprocessor without it (a C compiler with no Bayān target fails the C compile of a program that reads them). Used as a `string` they are BYN0504, fixed to `is .case` or `$"{Target.os}"`. (spec 031)
- `comptime print(…)`; errors show both the comptime stack and the triggering user code.

### 12.5 Derivations, program queries, generators

```csharp
public derivation Csv for T where T : struct {
    public void writeRowInto(ref StrBuf b) {
        comptime for (i, f) in typeof(T).fields.indexed() {
            comptime if i > 0 { b.append(',') }
            b.appendCsv(this.[f])
        }
    }
}

const routes = comptime Program.functionsWith<HttpRoute>()
```

Derivations are applied with `@derive(Row)`, `@derive(Json)`, `@derive(Csv)` and only add members. `bayan expand T` will show the generated code (§21.2), which must be identical to the hand-written equivalent (for example, ordinal reads for `Row`) (not in 0.6).

> Round 2 §4, §19: loop and condition syntax as in §7 (also `comptime if` in §12.4); derived code is inspectable and no different from hand-written code.

> Revision 0002 item 17: `bayan expand` is deferred until after v0.1, so this text says what it will show. Codes: none.

Tier-3 **generators** run from `build.byn`, read declared inputs, emit Bayan source into `gen/`, are sandboxed (no network), cached by input hash, and checked for determinism by the toolchain.

### 12.6 Library diagnostics

```csharp
diagnostic JQ0001 error "unknown column `{column}` in `{table}`" {
    help: "did you mean `{suggestion}`?",
    explain: """…""",
}
public static Query<T> sql<T>(const string text) {
    comptime { … fail JQ0001(column: c, table: t, suggestion: s, at: text) }
}
```

> Round 2 §10: diagnostic fields use `:` like every field initialization.

Packages reserve a code prefix in `package.byn`; the registry enforces uniqueness. `@whenMissing("…")` customizes unmet-constraint messages. `bayan migrate` reads `@deprecated(by: "…")` when `by:` names a same-shape replacement. `@deprecated(by:, until:)`: the error from `until:` is keyed to the consuming package's edition; a fix-it is offered only when `by:` names a same-shape replacement; without `by:` the attribute requires `because`. Projects may raise a library's warnings to errors but never lower its errors.

---

## 13. Concurrency

Concurrent work runs in fibers: `spawn` starts one inside a `scope` block, and the block does not end until every fiber it started has ended. Fibers are colorless: a function that waits on I/O, a timer or another fiber has the `suspend` effect (§14) and is called like any other. §13.1–§13.8 are phase 1, planned for 0.5.0: one worker thread runs many fibers. Phase 2, after 0.5.0, runs them on several workers and adds what crosses threads: §13.1's worker sizes, §13.9 (sendable and shareable types, `scope(workers: .compute)`) and §13.10 (`Mutex`, `AsyncMutex`, `Arc<T>`, `Atomic<T>`, `@threadLocal`, the debug watchdog); text marked phase 2 describes it. `@blocking` externs and the blocking pool are phase 3, with their own revision; `docs/bayan-concurrency.md` is their design. The compiler's front end and code generation use no fibers; OS-specific driver pools (`mutate` and `test` on Windows) may. (rev 0027, rev 0034)

### 13.1 `Io` implementations

| `Io` | Runs fibers |
|---|---|
| `Io.Evented(workers:, compute:, blocking:)` | On worker threads, each with its own event loop; a parked fiber keeps its stack and its worker runs another. Phase 1 runs one worker |
| `Io.Blocking` | Inline, in order; every wait blocks the thread |
| `Io.Simulated` | On a deterministic single-threaded scheduler with a virtual clock, for tests (§20) |

- **Every entry point uses `Io.Evented`:** `bayan run`, a built program's `main` and scripts. There is no `Io.Threaded`. In phase 1 each runs `Io.Evented(workers: 1)`, and a constant `workers:` other than 1 is BYN6013; another value traps.
- **Worker sizes (phase 2).** `Io.Evented(workers:, compute:, blocking:)` takes each argument optionally, as an `i64` or `.perCore` (`enum WorkerCount { perCore }`, the machine's core count): `workers:` sizes the I/O workers, `compute:` the compute pool (§13.9), `blocking:` the blocking pool of phase 3, read and checked only. A constant below 1 is BYN6205; a computed one below 1 traps. BYN6013 is retired. `package.byn` sets the sizes for a built program:

  ```text
  workers: Workers {
      io: .perCore,         // or n >= 1
      compute: .perCore,
      blocking: 64,
  }
  ```

  Each field is `.perCore` or an integer of at least 1; the defaults are `.perCore`, `.perCore` and 64. A library manifest (`kind: .lib`) with `workers:` is invalid. A built program's `main` runs on `Io.Evented(workers: <io>)` with the manifest's sizes; `bayan run` and scripts run one I/O worker (`#:io evented` keeps that meaning) and a compute pool of the manifest's or default size, so `.compute` works there too. Code overrides any size with `provide io: Io.Evented(…)`.
- **Workers and placement (phase 2).** A fiber never moves: it runs only on the worker it was placed on, and a wake from another worker (a channel item, a cancel, a child's exit, a lock handed over) reaches it through that worker's queue. A plain `spawn` child runs on its parent's worker, so it may borrow the parent's locals (§13.2). A `.compute` child goes to the least-loaded worker of the compute pool: the one with the fewest resident fibers (running, ready or parked), ties to the lowest. The least-loaded rule also places work that arrives with no parent fiber (accepted connections, with the sockets spec); until then I/O workers past the first stay idle. Each worker runs one `poll(2)` loop (an I/O completion port on Windows); kqueue and epoll come with the sockets spec. Fibers on one worker never race, so `Rc`, arenas and `@threadLocal` data need no lock.
- **Workers start and stop with their `Io` (phase 2).** A worker starts the first time a fiber is placed on it, so a program that places nothing elsewhere runs one thread. The workers belong to the `Io.Evented` value that started them: when its `provide io:` block ends (for `main`'s `Io`, when `main` returns, before the final flush), every fiber it placed has ended, and every worker it started is stopped and joined. A nested `provide io: Io.Evented(…) { … }` runs its block on the current thread as worker 0 of its own set, and starts and joins its own workers and compute pool. An abort (§13.8) does not join.
- **A script chooses with one `#:io` line in its entry file:** `#:io evented` or `#:io blocking`. `#:io threaded` is an input form for `#:io evented` (BYN6804); any other word is BYN6301; a `#:io` line in any other file, or a second one in the entry file, is BYN6303. Libraries never choose an `Io`.
- **`provide io: X { … }`** runs its block under `X` (§14).
- **`Io.Blocking`** runs each `spawn` child inline, in order. A wait on another fiber (a channel, `join`, the `limit:` cap) that cannot complete panics at once instead of hanging, naming the blocked fiber and its operation:

  ```text
  panic: fiber `{name}` ({file}:{line}) waits on `{operation}`, which no running fiber can complete
    also parked: fiber `{name}` ({file}:{line}) on `{operation}`
  ```

  One `also parked:` line follows for every other parked fiber of the scheduler, oldest first, at most 16, then `and {n} more parked` when there are more.

  A wait on the operating system (stdin, a child's pipes) blocks the thread; a deadlock through one is not detected.
- **`Io.Simulated`** panics with the same text when every fiber is parked and no timer is pending. **`Io.Evented`** does too when, in addition, no stdin or child wait is registered with its event loop. `Uptime.now()`, deadlines and `Fiber.sleep` read its virtual clock. It refuses `Io.start`, `Io.stdin.read(to:)` and `Io.stdin.readLine(max:)` with `IoError.unsupported`; the blocking `Io.run`, `Io.runBatch`, `Io.stdin.readAll` and `readAllBytes` of §15.1 work as without it.

### 13.2 `scope`, `spawn` and `join`

```csharp
public (User user, i64 orders) load(UserId id) uses net, suspend, alloc fails ApiError, DeadlineError {
    scope(timeout: 2s) {
        var user = spawn fetchUser(id)
        var orders = spawn countOrders(id)
        return (try user.join(), try orders.join())
    }
}
```

- **`scope`, `shield` and `spawn` are contextual keywords** (§2.4). `spawn` outside a `scope` block is BYN6203.
- **A `scope` is a block, not a closure:** `return`, `break`, `continue` and `try` keep their meaning. Leaving the block early cancels its unfinished children and waits for all of them. Leaving it early with `return`, `break` or `continue` still fails with the first child failure. Definite assignment flows out of the block, except from a scope with `cancel:` (§13.3).
- **`spawn f(…)` returns a `unique` `Task<T>`** that borrows its scope, so it cannot be stored or returned past it (§9.4 rule 8). `join(move this)` returns the child's value or propagates its failure. It may be called on a task that stays where it is, such as a list element or the variable of `for t in tasks` (Q1420); joining that task again panics. A bare `spawn f(…)` statement is allowed whatever `T` is (no BYN3403). A `Task<T>` dropped without `join()` cancels nothing: its child runs until it ends or the scope ends.
- **Children may borrow the parent's locals.** While a child holds `ref` to a local (an argument, or the receiver of `spawn obj.method()`), neither the parent nor a sibling may use it (BYN6214; BYN3324 for a move). While a child holds a read-only borrow, neither may mutate it (BYN3323). A spawn that borrows a local of a block nested inside the scope is BYN3305. Each of these carries a help line about the task. A child's borrow lasts until its task is joined or the scope ends.
- **Each child allocates its temporaries from its own child arena** (§9.2), freed when the child ends; its result or error payload is moved into the parent's allocator when it ends: a list or map buffer the child was given from the general heap is handed over, not copied (§13.6).
- **Failure policy.** By default the first child failure, joined or not, cancels the siblings and fails the scope; the scope's error set is the union of its body's and its children's. With `policy: .collectAll` no sibling is canceled, each `join()` returns its own result, a child failure does not fail the scope, and the scope's set is its body's; a bare `spawn` of a function that can fail is then BYN6204, because its failure would be lost.
- **Options** (all optional, any order):

  | Option | Type | Effect |
  |---|---|---|
  | `limit:` | `i64` | At most `n` children spawned directly by the scope are alive (running or parked) at once; `spawn` parks the parent at the cap. A constant below 1 is BYN6205; a value below 1 traps |
  | `timeout:` | `Duration` | Cancels the scope after `d` and fails it with `DeadlineError.exceeded`; `d <= 0` cancels at once |
  | `until:` | `Uptime` | As `timeout:`, at `t`; a `t` already past cancels at once |
  | `policy:` | `.collectAll` | As above |
  | `cancel:` | `CancelSource` | Attaches a source (§13.3) |
  | `workers:` | `.compute` | Runs the children on the compute pool (§13.9; phase 2). Another value is a type mismatch |

  `union error DeadlineError { exceeded }` is in the scope's set only when `timeout:` or `until:` is given; neither needs `clock`. With both, the earlier deadline wins. A child's failure before the deadline wins over it. With `cancel:` and a deadline, whichever comes first decides: a source cancel ends the scope normally, the deadline fails it with `DeadlineError.exceeded`.

### 13.3 Cancellation

- **Cancellation unwinds a fiber at its next suspend point,** running `defer`, bare `defer failing` and `defer canceling` bodies in reverse registration order (§7.6). `defer failing (e) { … }` runs only on failure, never on cancellation. A scope cancels its children by canceling each of them.
- **Cancellation is not an error value:** it is in no `fails` list and passes through every `catch`. Only the boundary of the canceled scope ends the unwind: there control continues after the block, or the scope fails with `DeadlineError.exceeded` when a deadline canceled it.
- **`CancelSource()`** (`uses alloc`) makes a `unique` source; `src.share()` makes another handle to the same source (an atomic count), so a request table can hold one while its scope runs, and a plain copy is BYN3223. `scope(cancel: src) { … }` attaches it. `src.cancel()` cancels that scope, its body and its children, without failing it or affecting any other scope, and control continues after the block; a local first assigned inside the block is therefore not definitely assigned after it. `src.isCanceled` says a cancel was requested, not that the block was cut short: code that needs the block's result assigns a `T?` local inside and tests it.
- A source may be canceled before, during or after its scope; after, it does nothing. A canceled source stays canceled: attaching it to another `scope(cancel:)` cancels that scope at once. A cancel of an enclosing scope pending at the same time continues outward.

### 13.4 `shield`

- **`shield(timeout: d) { … }`** (default `5s`) delays a pending cancel until its block ends; an explicit `shield` always has `DeadlineError` in its error set. At timeout its region is canceled: a pending cancel continues outward, otherwise the shield fails with `DeadlineError.exceeded`. A nested shield is capped at the enclosing one's remaining time.
- **Every `defer` body that can suspend runs as an implicit shield** (default `5s`) whose timeout counts only while a cancel is pending, so a cancel arriving mid-body gets the full grace. It never adds `DeadlineError`, and a panic unwind gets no grace. When a body's grace runs out, the rest of that body is abandoned and the next `defer` runs with its own.

### 13.5 `Fiber`

- `Fiber.yieldNow()`, `Fiber.sleep(for: d)` (a `Duration`) and `Fiber.checkCanceled()` are suspend points and use `suspend`. `Fiber.checkCanceled()` unwinds on a pending cancel and otherwise does nothing. `Fiber.isCanceled()` is pure: it returns `true` when a cancel is pending for the calling fiber and never unwinds.
- **Suspend points** are `scope` exits, `join`, `send`, `receive`, `Fiber.yieldNow`, `Fiber.sleep`, `Fiber.checkCanceled`, `Io.start`, the reads and writes of §13.7, dropping a running `Child` and `AsyncMutex.lock` (§13.10; phase 2). Each has `suspend`, and so does a `defer` body that reaches one. Public functions declare `suspend`; private functions infer it (BYN6003, §14). `scope(timeout:)` needs `suspend`, not `clock`.

### 13.6 Channels

```csharp
var (sender, receiver) = Channel<Job>.open(capacity: 64)
scope {
    spawn produce(move sender)
    while let job = receiver.receive() { handle(job) }
}
```

- **`Channel<T>.open(capacity: n)`** (`uses alloc`) returns a `unique` `Sender<T>` and a `unique` `Receiver<T>`. A constant `n` below 1 is BYN6205; a value below 1 traps.
- **`sender.share()`** makes another sender for the same channel, so many fibers send (§5.2); `copy()` keeps its meaning of an independent value and does not apply. `sender.close(move this)` ends that sender, as dropping it does. Called on a field, tuple item or list element (`link.sender.close()`), it empties that place, so the place must be writable: through a `let` it is BYN3100, as any change is (Q1435). The same holds for `close`, `wait` and `unlock` of the other handles.
- **`send(value)`** parks when the channel is full and fails `ChannelError.closed` when the receiver is gone (`union error ChannelError { closed }`).
- **`receive()` returns `T?`:** it parks when empty, drains the buffered items after every sender is closed or dropped, then returns `null`. `T` may not be optional (BYN2323). `T` must be sendable (BYN6403, §13.9), so a sender and the receiver may be on different workers; phase 1 reports a borrowed reference in `T` as BYN6213, which phase 2 retires with BYN3221.
- Both are suspend points that unwind on cancel.
- **A value the sender gives up is moved, not copied.** `send(move xs)`, or `send` of a fresh value, hands over the buffers of its lists and maps when they are in the general heap; buffers in an arena, and every `string` (whose type does not say who owns its bytes), are copied once, by the sender. `receive()` hands the value over as it is; a receiver that allocates in an arena copies the texts there. A list or map sent without `move` stays the sender's, and is copied. What the channel took and nobody receives is released: when a `send` fails or is canceled, and when the receiver is dropped with items buffered.

### 13.7 Child processes and stdin

- **`Io.start(program, args:, directory:, env:)`** (`uses process, suspend, alloc`, `fails IoError`) starts a child and returns a `unique` `Child` while it runs. It keeps `Io.run`'s rules (§15.1): no shell, `.bat`/`.cmd` refused on Windows, the parent's `PATH` and working directory for lookup, and an `Untrusted<T>` argument is BYN8103. The child starts with default signal dispositions and an empty signal mask, whatever the parent ignores or blocks.
- **`child.takeStdin()`, `takeStdout()` and `takeStderr()`** split off a `unique` `ChildStdin` or `ChildReader`, once each (a second call returns `null`), so separate fibers write and read at once. A single reader uses `child.read(max:)`, which returns the next chunk of stdout or stderr, whichever is ready, and cannot deadlock on a full pipe.
- **Line reads have a required byte cap:** `readLine(max:)` returns the line without its `\n` or `\r\n`, fails `IoError.lineTooLong` past `max:` and `IoError.invalidUtf8` on a line that is not UTF-8. Chunk reads return raw bytes. Every read returns `Untrusted<…>` and `null` at EOF; `max:` below 1 traps.
- **`ChildStdin.write`** parks on back-pressure, never raises `SIGPIPE` in the parent, and fails `IoError.closed` once the child closed its stdin. `close(move this)` or dropping it signals EOF.
- **`child.wait(move this)`** closes an untaken stdin, then returns the exit code or fails `IoError.signaled` with empty strings.
- **Dropping a running `Child`,** on any exit of its owner (return, failure or cancel), kills it and waits a bounded time for it before the owner continues. On POSIX the child alone is killed: it is in its parent's process group, and a process it started itself is left running. On Windows its Job object ends its whole process tree.
- **`Io.stdin.read(to:)` and `Io.stdin.readLine(max:)`** (`uses console, suspend`) return the bytes or line available without waiting for EOF. `read(to:)` fills a buffer the caller owns and returns the filled part as an `Untrusted` view of it (§15.1; Q1326); `readLine(max:)` returns an `Untrusted<string>?`. They behave the same with or without fibers: under `Io.Blocking` a read blocks the thread, under `Io.Evented` it parks only the reading fiber while others run. No read sets `O_NONBLOCK` on file descriptors 0–2. Writes to stdout and stderr stay blocking.

### 13.8 Panics, abort and `wasm32`

- **A panic in any fiber aborts the process:** only `defer panicking` handlers and `Panic.handler` run (§7.6, §7.7); no scope catches a fiber's panic. Out of memory aborts. On abort the runtime kills every live child, as a drop does (§13.7), before exiting.
- **On the `wasm32` target, a program in which any function has `suspend`,** declared or inferred, is BYN9104.
- **`async` and `await` stay reserved:** in source they are an input form, BYN6803, whose help writes `scope { spawn … }` and `join()`.

### 13.9 Sending and sharing (not in 0.6; phase 2)

```csharp
List<string> diffLines(move Untrusted<string> left, move Untrusted<string> right) uses alloc { … }

i64 reply(ref Sender<string> replies, move Untrusted<string> left, move Untrusted<string> right) uses suspend, alloc fails ChannelError {
    var List<string> lines
    scope(workers: .compute) {
        let job = spawn diffLines(move left, move right)   // the arguments are sendable
        lines = job.join()                                 // the result is relocated on this worker
    }
    for line in lines {
        try replies.send(line)
    }
    return lines.length
}
```

- **Only channels, `.compute` scopes and `Arc<T>` cross threads.** What crosses is checked at compile time by two properties derived from a type's fields; nobody writes them. `ISendable` means a value can move to another thread; `IShareable` means it can be read from several threads at once.
- **Sendable:** primitives, `string` and enums; a struct, tuple, union, `List<T>`, `Map<K, V>`, `T?` or `Untrusted<T>` whose parts are sendable; `Sender<T>` when `T` is; `CancelSource`; `Arc<T>` when `T` is sendable and shareable; `Atomic<T>`; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable; a function value that captures nothing; a type marked `@sendable because "…"`. **Not sendable:** every borrow (`Span<T>`, `ReadOnlySpan<T>`, text views, `dyn ref`, `ref` captures, `Task<T>`, guards), `Receiver<T>`, `Child`, `ChildStdin` and `ChildReader` (each bound to one worker's event loop), and borrows of `@threadLocal` data (§13.10).
- **Shareable:** every plain value whose parts are shareable; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable (the lock hands `T` to whichever thread holds it); `Atomic<T>`; `Arc<T>` when `T` is sendable and shareable; `Sender<T>` when `T` is sendable; `CancelSource`; a read-only borrow of a shareable value. **Not shareable:** `Span<T>` and every other mutable borrow, `Receiver<T>`, `Child` and its split handles, and anything not sendable for a reason other than holding a borrow.
- **The error names the field path.** A value that is not sendable reaching a channel item (§13.6), a `.compute` argument, result or error set, or `Mutex(…)`/`AsyncMutex(…)` is BYN6403; a read-only borrow into `.compute` or an `Arc<T>` content that is not shareable is BYN6404:

  ```text
  error[BYN6403]: `Session` can't move to another thread: `Session.cache` is `Rc<UserCache>`
  ```
- **`@sendable`** on a type declaration (a struct, union, enum or distinct type) locks the property: bare, it asserts that the derivation holds, and BYN6405 names the field path where it does not, so a library sees the loss of sendability, not its users. `@sendable because "…"` makes the type sendable whatever thread-bound handles its fields hold (`Receiver<T>`, `Child`, `ChildStdin`, `ChildReader`, and C handles from §18); its fields must still hold no borrow and no `Owned<T>`, since the reason vouches for thread safety, not for moving the value (BYN6403 at the attribute, naming the field). An empty reason is BYN8003; `@sendable` on anything else is BYN1103. `bayan audit` lists every `@sendable because` with the other bypasses, and `bayan audit --sendable` compiles the package and prints every public type's sendability, sorted, so a change shows in the diff of two runs.
- **`CancelSource` crosses threads:** `src.cancel()` works from any worker and reaches its scopes on every worker.
- **`scope(workers: .compute)`** runs its children on the compute pool (§13.1), each in its own child arena on its compute worker. Its spawn arguments are moved values, which must be sendable, or read-only borrows, which must be shareable; a `ref` argument is BYN6206. The result and every error of the error set must be sendable. The parent relocates the result at `join()` and then frees the child's arena; list and map buffers in the general heap pass both ways without a copy, as through a channel (§13.6). The other options and the failure policy are §13.2's. Under `Io.Blocking` and `Io.Simulated`, `.compute` children run inline, in order.

### 13.10 Locks and shared state (not in 0.6; phase 2)

```csharp
var Mutex<List<string>> arrivals = Mutex([])      // module level (§4.2)

void arrive(string guest) uses suspend, alloc {
    let list = arrivals.lock()
    list.value.append(guest)
    list.unlock()
    Fiber.yieldNow()                               // suspends; the lock is already released
}

void arriveLate(string guest) uses suspend, alloc {
    let list = arrivals.lock()
    Fiber.yieldNow()                               // error BYN6413: the `Mutex` guard `list` is held across `Fiber.yieldNow()`, which suspends
    list.value.append(guest)
}
```

- **`Mutex(move value)`** (`uses alloc`) moves `value` into a lock; a `T` that is not sendable is BYN6403. `m.lock()` takes the OS lock and returns a `unique` `MutexGuard<T>` that borrows `m` (§9.4 rule 8), so it cannot be stored or returned past `m` (BYN3305, BYN3306). `guard.value` is a `ref` to the content for the guard's life. The lock is released when the guard's block ends, or early by the consuming method `guard.unlock()` (declared `unlock(move this)`); a use of the guard after it is BYN3324. There is no `Mutex.with`.
- **No `Mutex` guard lives across a suspend point.** Holding an OS lock while the fiber parks would block every fiber of its worker, so a guard alive at a suspend point (§13.5), or alive when a `defer` body that suspends would run, is BYN6413. Release it first, or use `AsyncMutex`. A `lock()` by the worker that already holds the mutex panics, naming the mutex and the line of the first lock, instead of hanging. Two mutexes taken in opposite orders on two workers can deadlock and are not detected: take locks in one order.
- **`AsyncMutex(move value)`** (`uses alloc`) parks the fiber instead of the thread: `lock()` uses `suspend`, waits in FIFO order while the mutex is held, and unwinds on cancel, leaving the queue. Its `AsyncMutexGuard<T>` reaches the content through `.value`, may be held across suspend points, and hands the mutex to the first waiter when dropped or unlocked with `guard.unlock()`. A second `lock()` by the fiber that holds it panics.
- **`Arc(move value)`** (`uses alloc`) moves `value` into a counted block shared by every handle; `arc.share()` makes another handle (§5.2), and `arc.value` reads the content, read-only. The last handle dropped, on whichever thread, drops the content, so `T` must be sendable and shareable (BYN6404 otherwise). `Arc<T>` is `unique`; `Arc<Mutex<T>>` shares mutable state.
- **`Atomic(value)`** holds a `bool` or an integer type inline; another `T` is BYN6415. It is `unique`, because a copy would be a second, independent cell. Its members are `load()`, `store(value)`, `add(value)` (returns the old value), `exchange(value)` (returns the old value) and `compareExchange(expect: old, to: new)` (returns whether it stored), all sequentially consistent; there are no memory-order parameters.

  ```csharp
  var Atomic<i64> served = Atomic(0)              // module level (§4.2)

  i64 serve() {
      return served.add(1) + 1
  }
  ```
- **`@threadLocal`** marks a module-level `var` (§4.2) with one copy per worker, I/O and compute alike, initialized from its constant initializer when the worker starts; a `.compute` child sees its compute worker's copy, not its parent's. A borrow of it is not sendable, and one alive at a suspend point is BYN6414, since the fiber may resume after another fiber of the same worker changed it.
- **Shared places live in the general heap.** The content of a `Mutex<T>`, `AsyncMutex<T>`, `Arc<T>` and a `@threadLocal` variable outlives every fiber that touches it, so it is never in a child or request arena: every value stored into it is relocated into the general heap first, and none holds a reference into an arena.
- **A value moved out of a lock is free of it.** `guard.value.items.take()` and `guard.value.items.removeLast()` move the value out without a copy, and since what a lock holds refers to nothing outside it, the result may outlive the guard and the lock.
- **Process-wide behavior.** `Symbol.intern` is safe from every worker, and equal texts get equal symbols. One `print` call's bytes are never split by another worker's. A panic on any worker aborts the process once (§13.8).
- **Debug builds watch the workers.** In a debug build of a program with `suspend`, a watchdog thread reports on stderr, once per occurrence: a fiber that has run past 100 ms without a suspend point, naming it and its spawn site; a cancel not finished after 1 s, naming the `defer` that holds it; and a deadlock, when a scope tree's fibers are all parked on `join()`, scope exits or `AsyncMutex` locks held inside the tree, or every fiber of the program is parked on such waits with no timer, descriptor or child pending. A deadlock through a channel is not reported. The thresholds are provisional. The watchdog never stops the program; it is off under `Io.Simulated` and `Io.Blocking`, which report their own deadlocks (§13.1), and safe and fast builds contain none of it.

---

### 13.11 Signals (0.5.8)

Signals arrive as events a fiber receives, not as callbacks:

```bayan
public enum Signal { resize, stop, resume, interrupt, terminate, hangup, quit }

public struct unique SignalReceiver {
    public Signal? receive() uses suspend
    public void close(move this) uses process
}

public struct Signals {
    public static SignalReceiver open(ReadOnlySpan<Signal> signals, i64 capacity = 16) uses process, alloc fails IoError
    public static void stopNow() uses process
}
```

- `Signals.open` claims the listed signals (POSIX: SIGWINCH, SIGTSTP, SIGCONT, SIGINT, SIGTERM, SIGHUP, SIGQUIT) for the receiver it returns. It fails `IoError.alreadyExists` when an open receiver claims one of them already. A `capacity` below 1 traps, and a constant one is BYN6205, as with `Channel.open`.
- A `SignalReceiver` is `unique` and bound to the worker that opened it, like a `Receiver<T>` or a `Child`. Repeats of one signal coalesce: each case has at most one pending bit until it is received. `receive()` parks the fiber until a claimed signal is pending; a cancel unwinds it cleanly (a deadline included) and a later signal is still delivered. Under `Io.Blocking` a `receive()` with nothing pending panics at once with the §13.1 message.
- A claimed signal goes only to its receiver: no child forwarding (§13.7), no `Process.cleanup` (§7.6), no exit (Q1405: the receiver takes precedence over forwarding to a running child). Dropping or closing the receiver restores each signal's previous disposition; INT, TERM, HUP and QUIT go back to the runtime's fatal-signal handler while `Process.cleanup` or child forwarding needs it.
- `.stop` (SIGTSTP) does not stop the process: the program restores the terminal and calls `Signals.stopNow()`, which raises SIGSTOP; SIGCONT then arrives as `.resume`.
- Delivery is a per-receiver non-blocking self-pipe plus an atomic pending mask, written by the one runtime signal handler. Worker threads keep every signal blocked; children start with default dispositions and an empty mask.
- Windows (0.6.0, Q1406): `SetConsoleCtrlHandler` maps `CTRL_C_EVENT` and `CTRL_BREAK_EVENT` to `.interrupt`, and `CTRL_CLOSE_EVENT`, `CTRL_LOGOFF_EVENT` and `CTRL_SHUTDOWN_EVENT` to `.terminate` (blocking in the console handler after delivery so the program can handle `.terminate` and exit cleanly); the other cases are accepted and exclusively claimed across open receivers even though console events do not raise them, and `stopNow()` is a no-op.

## 14. Effects and capabilities

One effect system covers allocation, suspension and package capabilities.

```csharp
public ParcelId book(Parcel parcel, by Carrier carrier)
    uses net, alloc, suspend fails CarrierError { … }

public u32 crc(ReadOnlySpan<u8> data) { … }   // no `uses`: no alloc, no suspend, no I/O
```

- **Closed effect list:**

  | Effect | Covers |
  |---|---|
  | `alloc` | Heap allocation |
  | `suspend` | Parking the current fiber (waiting on I/O, a timer or another fiber): `scope`, `join`, channels, `Fiber.yieldNow`, `Fiber.sleep`, child processes, incremental stdin reads and `AsyncMutex.lock` (§13.5, §13.10); the effect is checked, fiber parking is not in 0.4 |
  | `net` | Any socket: TCP, UDP, Unix domain sockets, named pipes |
  | `fs` | Files and directories |
  | `clock` | Reading the time |
  | `random` | Randomness |
  | `env` | Environment variables and process-wide settings |
  | `process` | Spawning and controlling other processes |
  | `console` | Program input and output: stdin, stdout, and stderr written by `print` |

  The list grows only through spec revisions. An unknown name is BYN6001.
- **Effect aliases** name a set without adding a capability: `effect db = net, fs`. An alias expands to its primitives everywhere (capabilities, bounds, and `bayan expand` once it lands, §21.2). `std.db` declares `db`.
- **No `uses` clause means pure.** `noalloc`, `nosuspend` and `suspends` are removed (BYN6801).
- **Public functions declare their effects; private functions infer them,** as for error sets. Tests are private, so they infer. `main` and scripts infer too, bounded by the package capabilities. The entry function is exempt from BYN6003 whatever its visibility. There is no file-level or struct-level `uses`: a public signature is a contract, and an inherited effect would be invisible at the declaration. A function that uses an effect its signature does not declare is BYN6003.
- `panic` is **not** an effect.
- `fails` stays a separate clause because it carries a type.
- **Function-typed parameters with no `uses` are effect-polymorphic:** the call inherits the effects of the function passed. `select` inherits its closure's effects; there is no `trySelect`, and waiting in a closure is `suspend`, not a different function (§13).
- **A parameter's function type with `uses E` is a bound the callee must carry:** a `public` function that takes `i64 -> i64 uses console f` declares `uses console` itself (BYN6006 otherwise), since it can call `f` (Q1318). (revised 2026-12-04)

  ```csharp
  public List<U> select<U>((T -> U) f) uses alloc
  let names = users.select(it.fetchName())   // this call also uses net, suspend
  ```

  A function-typed parameter that the callee stores (it escapes the call) is not polymorphic: it takes the bound of the place it is stored in (`Event<T>.subscribe`, §16).
- **Stored function types, interface methods and event types declare an upper bound.** No `uses` there means pure. Implementations may use fewer effects. Exceeding the bound is BYN6005. An effect bound in a type (`Event<T> uses …`) is the only form of effect parameter; general effect variables are deferred.

  ```csharp
  interface IPricer {
      Money price(Order o) uses net, alloc
  }
  struct Checkout {
      Event<Order.paid> paid uses net
  }
  type Pricer = Line -> Money uses net
  type OrderPlaced = Event<Order.placed> uses net, alloc, suspend
  ```

- **Derived forms compute their effects** (§5.2): `-ed` adds `alloc` for heap-owning types, the allocating form derived from `xInto` adds `alloc`, `tryX` keeps the original's. `bayan expand` will show them (§21.2); inferred effects are inlay hints.
- **Logging is ambient:** allowed in pure functions, never allocates (the interpolated message is formatted through a handler into a fixed buffer, only when the level is enabled), escapes control characters, and is interceptable:

  ```csharp
  log($"weighing {order.id}")                // default level: info
  log($"retry {n} of {max}", as: .debug)
  ```

  `print` is program output, not diagnostics: it `uses console`.
- **Handlers use `provide`** (partial in 0.6: only `alloc`, `allocator` and `io`; the other handlers get BYN9200)**;** `context` remains only the value (`context.Io`). Handler names are the effects plus `log` and `io` (BYN6101 otherwise; `io`: §13.1); `suspend` has no handler. Inner `provide` blocks override individual handlers and inherit the rest. Handlers are one-shot, so they compile to context passing at zero cost.

  ```csharp
  let net = FakeNet(label)
  provide net: net, clock: FakeClock(at: Date(year: 2026, month: 12, day: 1)) {
      try shipAll(order, by: carrier)
  }
  assert net.calls == 1

  let logs = LogRecorder()
  provide log: logs { … }
  ```
- **The test runner provides `console` per test as a capture buffer.** Output is shown when a test fails, or always with `bayan test --verbose`.

**Package capabilities are an upper bound:** `package.byn` declares `capabilities: [.fs, .net, .process, .env, .ffi]`. A package without `.net` cannot contain any function that `uses net`, transitively (BYN6004). An update that adds a capability is flagged in the lockfile diff.

A dependency's `capabilities` must be a subset of those of every package that lists it in `deps` (§19.2), so the package being built bounds its whole dependency graph. A dependency with no `capabilities` list is unbounded, and only a package with no list may depend on it. An empty list is a list: a package with `capabilities: []` is bounded to no capability effects. The dependency's own functions are then checked against its own list (BYN6004), which is within the importer's.

> Round 2 §10, carried over: manifest fields use `:`.

> Round 3 §13: three mechanisms (`noalloc`, `nosuspend`, capabilities) for one idea become one checked clause, and the default is the cheapest promise. Codes: BYN6801, BYN6003, BYN6001, BYN6004, BYN6005, BYN6802.

> Revision 0002 items 5, 21: the entry function has no caller to declare effects to, so it is exempt from BYN6003; `suspend` parks the fiber itself and has nothing to intercept, so it has no handler. Codes: BYN6003, BYN6101.

> Revision 0002 item 17: `bayan expand` is deferred until after v0.1, so this text says what it will show. Codes: none.

---

## 15. Security

### 15.1 Trust: two layers

**Layer 1: sinks take dedicated types, never `string`.** Passing a `string` where a sink type is expected is BYN8105 (spec-only), with a fix-it to the literal or escaping constructor. This applies whatever the origin of the data, so it also blocks stored XSS from the program's own database.

```csharp
public i64 execute(ref this, Sql sql, rest ReadOnlySpan<ISqlValue> args) uses db, suspend fails DbError
public void render(Html h) …
public void run(Path program, List<Arg> args = []) uses process fails ProcessError   // optional setting

let users = try db.query<User>(sql"SELECT * FROM users WHERE name = $1", term).all()   // literal plus parameters
let page = Html.escape(name)                                                            // escaping constructor
```

Only parameterized `sql"…"` literals with `$n` placeholders are in scope now; interpolating prefixed literals (`sql"…{x}…"`, `html"…"`) stay deferred.

**Layer 2: `Untrusted<T>` for values from outside**, where escaping is impossible. An `Untrusted<T>` reaching one of these sinks without the required type is BYN8106 (spec-only):

| Sink | Required |
|---|---|
| File path segment | `PathSegment` (no `..`, no separators) |
| Redirect URL | `Url` with an allowlisted host |
| Outbound HTTP target | Host allowlist under `net` (SSRF) |
| Sizes, capacities, loop bounds | A `requires` bound |
| Regex pattern | Trusted, or `Regex.escape` |
| HTTP header values | `HeaderValue` (no control characters) |
| Process arguments | `Arg` (a leading `-` needs a trusted value) |
| Decoding | Depth and size limits in `fromJson` and `fromForm` |
| `expects` | Never reads an `Untrusted` value (BYN8104, §7.9) |

- **Sources** return `Untrusted<T>` in their signatures: request query, body, headers, cookies, route parameters, uploaded files, third-party API responses, stdin, text from C. Command-line arguments, file contents, startup environment and config, literals, constants and the program's own database rows are trusted; arguments and file contents are never marked (Q60, decision 037), and lints on the sinks are planned for 0.6.
- Operations on an `Untrusted` value return `Untrusted` (strings and structs derived from it). Facts like `isEmpty`, `length` and `equals` are clean, so branching on untrusted data is allowed.
- Filtering (`except`, `where`, patterns) preserves taint. **Only construction of a type with `requires` removes it.**
- `T.fromJson(untrusted)` returns a trusted `T` only if every field's type is either a type with `requires` or a non-text scalar (numbers, bools, units, plain unions); any free `string` or byte field makes the result `Untrusted<T>`.
- Explicit escape: `x.trustUnchecked() because "…"` (§4.4). `trust(x, reason: …)` is an input form (BYN8801).
- This model is provisional and must be exercised in the reference application.
- **Processes.** `Io.run(program, args: args)` never goes through a shell, and refuses `.bat`/`.cmd` files on Windows (`cmd.exe` re-parses their arguments). `Io.runBatch(path, args: args)` runs a batch file: it runs the system directory's `cmd.exe /d /e:ON /v:OFF /s /c` with the path and each argument in double quotes, and fails with `invalidInput` without starting anything when the path does not end in `.bat`/`.cmd`, has no `/` or `\` (a bare name would make `cmd.exe` search the current directory and `PATH`; write `.\build.cmd`), or the path or an argument holds NUL, CR, LF, `"` or `%`. Off Windows it fails with `unsupported`. The arguments of both are a sink: an `Untrusted<T>` program, path or argument (or a list, span or array of them) is a compile error (BYN8103). `Io.run` involves no shell, but an untrusted program path runs whatever the attacker names, and option injection (`--upload-pack=…` to `git`, `-oProxyCommand=…` to `ssh`) makes the program itself run attacker-chosen commands. `IoError` gains `invalidInput` and `unsupported`; with `crossDevice` (from `Fs.rename`), `isDirectory` (from `Fs.copy`), `signaled` and `timeout` its codes are 1–11, and `Utf8Error` is 12 (0.4; with `closed`, `lineTooLong` and `alreadyExists` they are 1–14 and `Utf8Error` is 15, §8). A child killed by a signal fails with `.signaled`, which carries the signal number (never an exit code of 128 + n) and what the child wrote to stdout and stderr before it died (both empty if either is not UTF-8). The program is found with the parent's `PATH` and current directory: neither the child's `env:` nor its `directory:` changes which program runs (Q1247). A child still running after `timeout:` is stopped and the call fails with `.timeout`, which carries the limit and what the child wrote to stdout and stderr before it was stopped (both empty if either is not UTF-8). With `timeout:`, each stream keeps at most its first 64 KiB and its last 64 KiB, as `bayan test` does for a test's output; the bytes between are dropped and replaced by one line, `\n… N bytes omitted …\n`, where N is the exact count dropped (U+2026 on both sides). When bytes are dropped, the kept head and tail are decoded separately, so a character cut at either edge becomes U+FFFD. Without `timeout:` every byte is kept, so a caller that needs a child's whole output (`bayan run`, a `git` call) gets all of it (Q1227).
- **Standard streams.** `Io.stdout.write(text)` and `Io.stderr.write(text)` write without a newline (stdout is buffered with `print`). `Io.stdin.readAll()` returns `Result<Untrusted<string>, IoError>` (§15.1): the rest of standard input, bytes as-is (binary mode on Windows), allocated from `context.allocator`; it fails with `invalidUtf8` when they are not UTF-8, as `Io.readText` does. `Untrusted<List<u8>> Io.stdin.readAllBytes() fails IoError`: the same bytes, not checked for UTF-8, from `context.allocator`; handled with `catch` or `try` like `Io.readFile`. `Untrusted<ReadOnlySpan<u8>>? Io.stdin.read(to: Untrusted<Span<u8>> buffer) uses console, suspend fails IoError` fills a buffer the caller owns and returns the filled part as an `Untrusted` view of it (the shape of `ChildReader.read`, Q1326): one read, which waits (the fiber parks) until at least one byte is there and may fill fewer bytes than the buffer holds; `null` means standard input is closed; an empty buffer is a trap, as for `ChildReader`; bytes as-is, binary mode on Windows; it allocates nothing. Under `Io.Simulated` (`test` blocks, §20) the read fails `IoError.unsupported` without reading; a test feeds input with `provide io:`. The chunk borrows the buffer, so the next read into the same buffer while the chunk is still used is BYN3323, returning it past a `stackalloc` buffer is BYN3306, and a channel of chunks is BYN6213. The old form, a plain `Span<u8>` that returned a count, is gone (BYN2300). It writes out what stdout has buffered before it reads, so a reply is not held back while the program waits for the next message. A `readAll` or `readAllBytes` after `read` returns the rest of the input. It is the first member of the stream API (Q1141); framing and size limits belong to the caller (spec 019 R20, OQ8). For now `readAll` returns a plain `string`, not `Untrusted<string>`. (Validation and `readAllBytes`: user, 2026-11-06 and 2026-11-07, runtime audit HIGH 2.)
- **Streamed processes and incremental stdin** (§13.7). `Io.start(program, args:, directory:, env:)` starts a child under `Io.run`'s rules (no shell, `.bat`/`.cmd` refused, the same lookup, BYN8103 on an `Untrusted<T>` argument) and returns a `unique` `Child`; `takeStdin()`, `takeStdout()` and `takeStderr()` split off a `unique` `ChildStdin` or `ChildReader`, and `child.read(max:)` returns a `ChildChunk` from whichever stream is ready. `Io.stdin`, `ChildReader` and `Child` read without waiting for EOF: `Io.stdin.read(to:)` fills a buffer the caller owns and returns `Untrusted<ReadOnlySpan<u8>>?`, the filled part of it (Q1326; shown above), `ChildReader.read(to:)` fills a buffer the same way (and `Child.read(to:)` returns a `ChildChunk`), and `readLine(max:)` returns `Untrusted<string>?`, `null` at EOF; `max:` is required on `readLine` and a longer line fails `IoError.lineTooLong`. A write to a child's stdin after the child closed it fails `IoError.closed`. These are stdin and child-output sources like the others above. (rev 0027)
- **Open files.** `File Io.open(path)` (an existing file, read only), `File Io.create(path)` (made or emptied, read and write) and `File Io.append(path)` (opened or created for appending without truncating, read and write; Q1390) (`uses fs, alloc`, `fails IoError`) return a `unique` `File`, closed when its owner ends: a local at the end of its block or when reassigned, a field or element with the value holding it, a call result no name holds (or a value holding one) at the end of its statement, or once the loop condition or `switch` subject that made it has its value; a task cannot borrow a `File` no local holds (BYN6215); there is no second handle and no explicit close. Other processes may still read, write, rename and delete the file; the handle is not inherited by children. `i64 size()`, `i64 read(at: i64 offset, to: Span<u8> buffer)`, `void write(ReadOnlySpan<u8> bytes)` (`ref this`), `void sync()` and `(i64 size, i64 modified, u64 device, u64 file) identity()` all `uses fs` and `fails IoError`. `read` reads at the offset it names (no cursor moves), fills the buffer unless the file ends first and returns the count, 0 at or past the end; a negative offset traps. `write` writes all its bytes after the previous write's (or atomically at end of file on a handle from `Io.append`: POSIX `O_APPEND`, Windows `OVERLAPPED` `0xFFFFFFFF`/`0xFFFFFFFF`); `write` and `sync` on a file from `Io.open` fail `invalidInput`. `identity()` is the size, the last write time in nanoseconds since the Unix epoch (saturated at the `i64` range), and the file's identity on its device (POSIX `st_dev` and `st_ino`; Windows the volume serial number and file index). Opening a directory fails `isDirectory`, a path holding NUL `invalidInput`. For now the bytes read are not `Untrusted` (Q1390). (Design: `docs/design/2026-12-17-std-file-handle.md`.)
- **Folder entries.** `List<DirEntry> Fs.entries(string path) uses fs, alloc fails IoError` lists a directory in one call: each entry's `name` (not its path), `kind` (`EntryKind`: `file`, `directory`, `symlink`, `other`), `size` (a file's byte count, 0 for any other kind), `modified` (`Instant`, the last write) and `hidden`, sorted by name in byte order without `.` and `..`. `DirEntry` and `EntryKind` are types of the builtin module (a program's own type of the same name comes first). The entry itself is read, never a link's target: macOS `getattrlistbulk`, many entries for each system call, with one `fstatat` per name for mount points and firmlinks, and for all when the file system answers `ENOTSUP` (Q1425); elsewhere on POSIX `fstatat` per name on the open folder; Windows the `FindFirstFileW` data, where only a symbolic link or a junction is `symlink` (an AF_UNIX socket is `other`) and a dotfile is not hidden; on Windows the path is first made full as `GetFullPathNameW` makes it (`C:` is that drive's working folder, not its root; a long path gets the `\\?\` prefix); a `size` past the `i64` range saturates; `hidden` is a leading `.` on POSIX, on macOS also the Finder's hidden flag (`UF_HIDDEN`, `chflags hidden`), and `FILE_ATTRIBUTE_HIDDEN` on Windows. It fails as `Io.listDir` does (`notFound`, `notADirectory`, `invalidUtf8` for a name that is not UTF-8, `invalidInput` for a path holding NUL); an entry removed between the listing and its `fstatat` is left out. `Io.listDir` is unchanged (Q1392). (Design: `docs/design/2026-12-17-std-dir-entries.md`.)
- **Exclusive names.** `void Fs.rename(string path, to: string target, replacing: bool = true)`: with `replacing: false` a `target` that exists, of any kind, fails `alreadyExists` and nothing moves, except that renaming a path onto the same file or directory entry (including case-only renames on case-insensitive file systems) succeeds everywhere (Q1423). The system refuses it in the rename itself (macOS `renameatx_np` with `RENAME_EXCL`, Linux `renameat2` with `RENAME_NOREPLACE`, Windows `MoveFileExW` without `MOVEFILE_REPLACE_EXISTING`), so no other program can take the name in between; a system or file system that cannot fails `unsupported`, and the call never checks first and renames after (Q1423).
- **New files and directory flushes.** `File Io.create(string path, replacing: bool = true)`: with `replacing: false` the file is made only if nothing has the name, a dangling link included (`O_CREAT | O_EXCL`, `CREATE_NEW`); otherwise the call fails `alreadyExists` and leaves what is there. `void Fs.syncDirectory(string path) uses fs fails IoError` flushes a directory to the device, which is what makes a rename or a new name in it last through a power cut (`fsync`, as `File.sync()` for a file); it fails `notADirectory` on anything else and `unsupported` where the file system cannot. On Windows it checks the path and flushes nothing: no call flushes one directory, and NTFS journals its names (Q1424).
- **Links and file facts.** `string Fs.readLink(string path) uses fs, alloc` gives the text in a link, not resolved (`Fs.realPath` resolves), and fails `invalidInput` on anything else; on Windows it reads symbolic links and junctions, without the `\??\` prefix. `void Fs.symlink(string path, to: string target) uses fs` makes the link `path` holding `target`, which need not exist; a taken `path` is `alreadyExists`. On Windows `/` in the target becomes `\`, the link is a folder link when the target is a folder at that moment, and without developer mode or the privilege the call is `permissionDenied`. `FileInfo Fs.info(string path, followingLinks: bool = true) uses fs` reads what a path is, or with `followingLinks: false` what the link itself is: `kind` (`FileKind`: `file`, `directory`, `symlink`, `fifo`, `socket`, `characterDevice`, `blockDevice`, `other`), `size` (a file's byte count, 0 for any other kind), `modified`, `accessed`, `Instant? changed` (null where a Windows file system keeps none), `Instant? created` (null on Linux, and where the file system keeps none), `u32? mode` (the POSIX permission bits, null on Windows), and `u64 device` and `u64 file`, the identity `File.identity()` gives. All `fails IoError`. `FileInfo` and `FileKind` are types of the builtin module; `EntryKind` keeps its four cases (Q1426). (Design: `docs/design/2026-12-24-std-file-system.md`.)
- **Extended attributes.** `List<u8>? Fs.extendedAttribute(string path, name: string) uses fs, alloc` reads one (null when the file has none of that name), `void Fs.setExtendedAttribute(string path, name: string, to: ReadOnlySpan<u8> bytes) uses fs` makes or replaces one, `List<string> Fs.extendedAttributes(string path) uses fs, alloc` lists the names in byte order, and `void Fs.removeExtendedAttribute(string path, name: string) uses fs` removes one (`notFound` when it is not there). All `fails IoError` and follow a link. A name is written as the system spells it: on Linux with its namespace (`user.`), and one without is `unsupported`. Windows, and a file system without extended attributes, is `unsupported` (Q1427).
- **Clones.** `void Fs.clone(string path, to: string target) uses fs fails IoError` makes `target` a file that shares the blocks of the file `path` until one of them is written, with its mode, last write and extended attributes (macOS `fclonefileat`, on APFS). It never copies the bytes: a file system that cannot, and for now Linux and Windows, is `unsupported`, and another volume `crossDevice`; call `Fs.copy` then. A taken `target` is `alreadyExists`, a directory `isDirectory` (Q1428).
- **Random.** `u64 Io.randomU64() uses random` returns 64 bits from the operating system's CSPRNG, the source of the map hash seed (`getrandom` on Linux, `arc4random_buf` elsewhere on POSIX, `BCryptGenRandom` on Windows); a failure to read it panics. It is not a seeded generator and has no handler yet. (User, 2026-11-13, plan 011.)
- Terminal output and logs escape control characters in untrusted values.
- **Implemented so far:** `Untrusted<T>` has the C representation of `T`; `Untrusted(x)` wraps (of an `x` that is already untrusted it is `x`) and `x.trustUnchecked() because "…"` unwraps, with a non-empty string literal as the reason; the old `trust(x, reason: "…")` form is BYN8801. There is no implicit conversion either way. Sources wrapped so far: all of standard input (`Io.stdin.readLine`, `read(to:)`, `readAll()` and `readAllBytes()`, Q60) and a child process's line and chunk reads; command-line arguments, files and the environment are not (Q60).

> Round 3 §17, O10: a dedicated sink type stops injection regardless of where the text came from; `Untrusted<T>` covers the sinks escaping cannot protect; an `expects` that trapped on outside data would let a request crash the program. Codes: BYN8801, BYN8105, BYN8106, BYN8303, BYN8104.

### 15.2 Secrets (not in 0.6)
`Secret<T>` and `@secret` fields: excluded from debug output, logs, `dbg`, `Json`, `Diff` and every derivation (formatted as `***`); no `==`, only `equalsConstantTime(other)`; zeroed on dispose. A derivation that would read one is a compile error unless the field opts in with `@json(expose) because "…"` (BYN8203, spec-only); `debug` still prints `***`.

> Round 2 §2, §13: constant-time comparison is a named method so `==` cannot leak timing.

> Round 3 §16: exposing a secret is a bypass, so it takes a written reason. Codes: BYN8203.

### 15.3 Randomness and cryptography
`Random` (seeded, reproducible) and `CryptoRandom` are separate types; token, key and nonce APIs accept only `CryptoRandom`. Cryptography APIs are misuse-resistant (AEAD with nonce management; no ECB; raw block ciphers only in `unsafe`).

### 15.4 Resource limits
Decoders default to safe limits (JSON nesting depth 128, maximum size). Per-request arenas have a memory cap. Regexes (`std.regex`) run in linear time with no backtracking (no ReDoS). `\w`, `\d`, `\b` and `\s` cover all scripts: a UTS #18 word character, a decimal digit (Nd), a change between `\w` and not `\w`, and Unicode `White_Space` (`U+000B`, `U+00A0` and `U+3000` included); `\W`, `\D`, `\B` and `\S` are their negations, inside classes too (Q1391); a pattern built from `Untrusted` input still needs `Regex.escape` (§15.1).

### 15.5 Invariants versus validation
Function `expects` contracts (§7.9) detect bugs and panic in every build mode (§0). **Construction of a type with `requires` is the security boundary:** it is checked in every build, reports every violation, and is the only way to remove taint (§15.1).

> Round 2 §7: contracts are no longer skipped in `fast`. Round 3 §11 makes construction the validation boundary and `expects` the contract word.

---

## 16. Strings and collections conventions

**Naming follows the grammar (§5.2):** a plain verb acts on `ref this`; `-ed` names a changed copy or a view. The `-ed` form does not require a mutating verb to exist: an immutable type (`string`) has `trimmed()` and `lowercased()` with no `trim` or `lowercase`. A mutable type with both forms keeps both (`xs.sort()` / `xs.sorted()`).

| Mutating (`ref this`) | Result form (`-ed`, derived: a view if possible, otherwise a copy) |
|---|---|
| `append(x)`, `prepend(x)`, `insert(x, at:)`, `appendAll(xs)` | `appended`, `prepended` |
| `sort()`, `sort(by)`, `reverse()` | `sorted`, `reversed` |
| `remove(at: i)`, `remove(at: range)`, `remove(from: a, until: b)`, `remove(from: a, through: b)`, `removeWhere(f)`, `removeFirst()` → `T?`, `removeLast()` → `T?`, `replace(at: r, by: items)`, `fill(x)`, `clear()` | |

- Ordered collections (`List`, `Deque`) use `append` / `prepend`; unordered ones (`Set`, `Map`) use `add`.
- `List<T>` has `contains(x)` (not in 0.6) and `sort()`; `sort()` needs `<` on the element and is not promised stable (use `sort(by:)`, 0.5.7, for a key; Q1316). (revised 2026-12-04)
- **Queries that take a function (0.5.7, Q1393; `select` in 0.5.8).** `List<T>` has `where(pred)` → a new `List<T>` from `context.allocator` (`uses alloc`), `select<U>((T) -> U) -> List<U>` → a new `List<U>` from `context.allocator` (`uses alloc`, inheriting the closure's effects, `suspend` included), `first(pred)` and `first()` → `T?`, `any(pred)` → `bool`, `count(pred)` → `i64` (`length` stays the size), and `sort(by: less)`, in place (`ref this`) and stable, where `less` is a `(T, T) -> bool` that is true when its first argument goes before its second. `pred` is a `T -> bool`; a lambda, `it` (`xs.count(it > 2)`) or a named function, with §3.16's subset rules (captures by copy, BYN3313 for a `var`). `where` and `first` copy elements out, so on a list whose element holds a `List`, `Map`, `StrBuf` or `Owned` they are BYN3224, as `copy()` is; `select` reads elements by `in` and moves each result into the new list. `sort()` without a function on an element without `<` is BYN2021. `where` and `select` return a list, not the lazy sequence below; `all`, `last`, `indexWhere` and `removeWhere` are not in 0.5.
- Costs are stated per method: `prepend`, `insert` and `removeFirst` are O(n) on `List` and O(1) on `Deque`.
- **Size:** `length` (O(1), `i64`) on every collection; `count(p)` only counts the elements matching a predicate (strings: §3.2).
- **Queries** (never allocate): `length`, `count(p)`, `isEmpty`, `hasItems`, `first` / `last` (`T?`), `xs[i]` (panics out of range), `tryGet(at: i)` (`T?`), `contains(x)` (needs `==` on the element, §6.7; on `List` too), `indexOf` (`i32?`), `indexWhere`, `any`, `all`.
- **Views** (never allocate): slices `xs[1..4]`, `xs[1..^1]`, `take`, `skip`, `takeLast`, `skipLast`, `stride`, `chunks`, `windows`, `splitAt`. C#'s `Substring(start, length)` migrates to `s[start..(start + length)]`.
- **Lazy iterators** are structs with inlined lambdas (the `where` and `select` of a `List` are not among them: they return a new list, above): `sumBy`, `minBy`, `maxBy`, `any`, `all`, `groupBy`; nothing allocates until `copy()` or `List(seq)`.
- **New data** (allocate from `context.allocator`): `distinct()`, `join(sep)`, `join(sep, by: f)`, `flatten()` (Form I, not participles), spread `[..a, ..b]`.
- Out-of-range slices panic in safe builds; `trySlice(a..b)` returns `Span<T>?`.
- Read-only queries and views take `ReadOnlySpan<T>` parameters (a `Span<T>`, `List<T>`, array or, for bytes, `string` converts implicitly).
- **Queries beside `where`:** `except` subtracts a pattern from a sequence and narrows its element type (`events.where(it.isValid) except .heartbeat`, §6.8).
- `fromBounds(start, until: end)` names the exclusive end.
- **Views and copies (no `toX` or `asX` members):** `xs.span` is a read-only view (a property, allowed on a `let`); `xs.mutableSpan()` is mutating access (`ref this`, `var` only; calling it on a `let` is the usual `ref this` error); `xs.copy()` returns an owned `List<T>` and `uses alloc`, on spans and lists alike; a sequence becomes a list with `List(seq)`; a cursor's own member `rows.all()` consumes it. While a `mutableSpan()` view is live, no other access to `xs` is allowed (§9.4 rule 5, BYN3327). Strings have the views `s.bytes`, `s.runes` and `s.utf16` (§3.2).
- **Lookups:** `get(at:)` is declared once as the operator method behind `[]`, so call sites write `xs[i]`; `tryGet(at:)` is derived and returns `T?`. Lists and maps share the shape: `prices.tryGet(at: sku) ?? 0g` replaces `getOr`.
- Collections copy explicitly: `xs.copy()` for `List`, and `x.copy(to: arena)` for `List`, `Map` and `StrBuf`, returns an independent value of the same type (not allowed when an element, key or value holds a `List`, `Map`, `StrBuf` or `Owned`).
- Compile-time work: bounds checks removed when provably in range; constant slices of fixed arrays have type `T[N]`; `xs[^1]` lowers to `xs[xs.length - 1]`; slice chains fuse.

**Literals:**

```csharp
let List<i32> xs = [1, 2, 3]
let Set<Permission> p = [.read, .write]
let Span<i32> s = [1, 2, 3]                         // stack, no allocation
let all = [..xs, ..more, 4]                          // spread
let Map<string, i32> stock = ["A-1": 12, "B-2": 0]  // map literal
let Map<Sku, Money> prices = []
let fixed = [1, 2, 3]                                // no target type: i32[3] on the stack
let headers = ["Accept": "*/*"]                      // no target type: Map<string, string>
```

- (not in 0.6: everything that takes a lambda (`sumBy`, `removeWhere`, `join(sep, by: f)`) beyond `List`'s `where`, `select`, `first`, `any`, `count` and `sort(by:)` (0.5.7/0.5.8), `Deque`, `Set` (and its literals), `prepend`, `insert`, `sorted`)

> Round 2 §11: one size name and verb/participle pairs that follow §5.2; `first`/`last` return `T?` instead of a parallel `tryFirst`/`tryLast`. Codes: BYN3100, BYN2801, BYN2426, BYN2427.

> Round 3 deliverable 4, §12, §15, §27: the size name stays `length`, as in round 2, so `count(p)` reads as a predicate count only. `removeRange` and `replaceRange` give way to particle forms (stdlib overloads, J65, kept because `until` and `through` read well at call sites; guard 1 governs the language's spellings, not library APIs, revision 0002); `getOr` becomes `tryGet(at:) ?? x`; `toList()` and `asSpan()` would spell conversions that already have a form. Codes: BYN2801, BYN5014.
- Maps: reading `map[k]` panics if missing; `map.tryGet(at: k) ?? fallback` reads without inserting; `ref map.slot(k)` gets or inserts a default (requires `V : default`). Keys are §3.5's: scalars, `string`, plain enums, `Symbol`, and tuples and structs of those; every member works the same on each, and a map literal's string keys become symbols where the key type is `Symbol`.
- `Grid<T>`-style types accept multi-dimensional ranges: `grid[1..^1, 1..^1]`.

### 16.1 Events (not in 0.6)

`Event<T>` is in-process notification: the raising code doesn't know who listens.

```csharp
public struct unique Event<T> {
    public i64 subscriberCount
    public Subscription subscribe(ref this, by (T -> void) handler) uses alloc
    public void raise(T value)
}

public struct unique Subscription {
    public void dispose(move this)         // drop: unsubscribes
    public void cancel(move this)          // early form, same path
}

type OrderPlaced = Event<Order.placed> uses net, alloc, suspend

struct OrderService {
    public OrderPlaced placed
    public Order.placed place(ref this, move Order.draft order, by IOrders orders)
        uses net, alloc, suspend fails OrderError {
        let o = try orders.insert(move order)
        placed.raise(o)
        return o
    }
}

let mail = service.placed.subscribe(by: o => mailer.sendConfirmation(for: o))
```

1. Handlers run in subscription order, synchronously, on the raising fiber.
2. Handlers cannot fail; they handle or log their own errors.
3. Subscribing during a `raise` takes effect from the next `raise`.
4. `raise` never allocates; `subscribe` allocates one slot.
5. A `Subscription` borrows its event and cannot outlive it. Dropping it unsubscribes through `dispose(move this)`; `cancel(move this)` is the explicit early form on the same code path, with no second meaning. This closes C#'s `+=`-without-`-=` leak at compile time.
6. The handler effect bound is part of the event's type (§14). `subscribe` stores the handler, so its parameter takes this bound rather than the polymorphic parameter rule, and `raise` has the bound's effects. No bound means pure handlers.
7. Events are named for what happened (`placed`, `changed`, `low`); there is no `on` prefix (BYN5015, plan).
8. `subscriberCount` is read-only (a getter). The subscribed lambda must own its captures (move captures); a borrowing handler is BYN3314.
9. A `Subscription` stores the allocator it was made with, so unsubscribing frees with that allocator even if it is dropped under another. `Event` is in `std.event` (`uses alloc`).

Cross-process pub/sub is not an `Event`: it is a stream iterated on its own fiber, `for try msg in bus.messages(from: "orders.placed") { … }`.

> Round 3 §26: an event is a field of a library type, not a language feature, and its handler bound is checked like any stored function type. Codes: BYN5015 (plan), BYN6005.

### 16.2 `std.math` and numeric members

- Scalars are values: they have nouns and `-ed` copies only (`x.abs`, `x.sqrt`, `x.floor`, `x.ceiling`, `x.rounded()`, `x.truncated()`, `x.clamped(from: lo, through: hi)`, `x.pow(n)`). To change a scalar, reassign it.
- `rounded()` means nearest, ties away from zero; `rounded(ties: .even)` and `rounded(digits: 2)` are the options. `floor`, `ceiling` and `truncated` name a direction.
- Aggregates have verb and copy pairs: `v.normalize()` / `v.normalized()`, `v.scale(by: 2.0)` / `v.scaled(by: 2.0)`, `xs.sort()` / `xs.sorted()`.
- Collection queries: `sum`, `product`, `average`, `min`, `max` trap on an empty collection; `tryAverage`, `tryMin`, `tryMax` return `T?`; `min(by: key)`, `max(by: key)`; `percentile(at: 95%)`.
- Free functions: `min(rest …)`, `max(rest …)`; `min(..xs)` is a paraphrase of `xs.min`. Also `print(rest ReadOnlySpan<IDisplay> items, to Stream stream = .stdout) uses console` and `Path.join(rest ReadOnlySpan<PathSegment> parts)`.
- **Paths (spec 014, implemented slice):** `bool Path.isRooted(string path)`, `string Path.fileName(string path) uses alloc` and `string Path.relative(string from, to string path) uses alloc` need no import and give what .NET's `Path.IsPathRooted`, `Path.GetFileName` and `Path.GetRelativePath` give on the same OS. On Windows `\` and `/` both separate and drive letters (`C:\x`, `C:x`) and UNC paths (`\\server\share\x`) are understood; elsewhere only `/` separates. `relative` makes both paths full against the working directory first, compares case-insensitively on Windows and macOS (case-sensitively elsewhere, as .NET does), returns a `..`-prefixed path for a target outside `from` and the target itself when the roots differ, and panics on an empty path. Both string results are fresh copies from `context.allocator`; none of the three takes an `io`, `fs` or `process` effect.
- **Imports:** members of the numeric and collection types live in `core` and need no import; `min` and `max` are in the `core` prelude. Vectors, matrices, statistics and geo live in `std.math` and need an import.

> Round 3 §27: scalars read as nouns and aggregates as verb pairs, so the same rules (§5.2) cover math. Codes: BYN5905.

> Revision 0002 item 28: `print` takes `to Stream stream = .stdout`, so stderr is written with `print(p, to: .stderr)` through the same formatting; `Stderr.write` stays the raw writer. Codes: none.

### 16.3 `std.db` (spec-only)

The database layer collapses the C# extension-method explosion (684 `IDbConnection` extensions from sync/async × parameters × options × eight result shapes × mapping × arity × stored procedures):

| C# axis | Bayan mechanism |
|---|---|
| Sync and async | One function; `suspend` is an effect, fibers park on I/O |
| Parameters or none | `rest ReadOnlySpan<ISqlValue> args`; an empty span means none |
| Options or none | Named defaults after `rest`; the transaction is the receiver |
| Result shapes | One `unique Rows<T>` cursor with `first`, `single`, `all` members |
| Strict or partial mapping | `mapping: .partial` |
| Multi-entity arity | Tuple row types: `query<(Order, Customer)>` |
| Stored procedures | `call<T>(proc)` returning the same `Rows<T>` |
| `CancellationToken` | The enclosing fiber's deadline or scope |

```csharp
effect db = net, fs

public interface IQuerySource {                    // implemented by Connection and Transaction
    Command prepare(ref this, Sql sql, Duration timeout = 30s) uses db, suspend fails DbError
    i64 bulkCopy<T>(ref this, ReadOnlySpan<T> rows, bool ignoreConstraints)
        where T : IEntity uses db, suspend fails DbError

    Rows<T> query<T>(ref this, Sql sql, rest ReadOnlySpan<ISqlValue> args,
                     Duration timeout = 30s, Mapping mapping = .strict)
        where T : IRow uses db, suspend fails DbError { … }
    i64 execute(ref this, Sql sql, rest ReadOnlySpan<ISqlValue> args, Duration timeout = 30s)
        uses db, suspend fails DbError { … }
    T get<T>(ref this, T.Id id) where T : IEntity uses db, suspend fails DbError { … }
    T? tryGet<T>(ref this, T.Id id) where T : IEntity uses db, suspend fails DbError { … }
    T.Id insert<T>(ref this, T row) where T : IEntity uses db, suspend fails DbError { … }
    i64 update<T>(ref this, T row) where T : IEntity uses db, suspend fails DbError { … }
    i64 delete<T>(ref this, T.Id id) where T : IEntity uses db, suspend fails DbError { … }
}

public struct unique Rows<T> where T : IRow {
    public bool moveNext(ref this) uses db, suspend fails DbError
    public T current
    public T first(move this) uses db, suspend fails DbError            // .noRows when empty
    public T? tryFirst(move this) uses db, suspend fails DbError
    public T single(move this) uses db, suspend fails DbError           // .noRows, .moreThanOne
    public T? trySingle(move this) uses db, suspend fails DbError
    public List<T> all(move this, i64 capacity = 0) uses db, suspend, alloc fails DbError
    public void readInto(move this, ref List<T> dst) uses db, suspend, alloc fails DbError
}

let users = try db.query<User>(sql"SELECT * FROM users WHERE age > $1", 18).all()
let user = try tx.query<User>(sql"SELECT * FROM users WHERE id = $1", id).tryFirst()
for try u in db.query<User>(sql"SELECT * FROM users") { … }          // streams
```

- A driver implements two members (`prepare`, `bulkCopy`); everything else is a default method.
- `@derive(Row)` generates `T.checkShape` (one-time shape guard on the first row), `T.fromRow` (reads by ordinal), and for entities `T.Id`, `T.selectById`, `T.insertReturningId`, `T.updateById`, `T.deleteById` and `row.values`.
- The split point of a tuple row type is known at compile time because `sql"…"` literals are validated against the schema snapshot; there is no `splitOn`.
- `mapping: .partial` gives up build-time column checking; `.strict` keeps it.
- A blocking C call made by a driver must be `@blocking`.

> Round 3 §27: one function, one cursor and one effect alias replace the extension-method matrix; `rest` and `Sql` literals carry the parameters. Codes: BYN8105, BYN8303.

> Revision 0002 item 4: `prepare`'s `timeout` is a named optional like the other members', and `IRow`'s statics take `as Mapping mapping`, so every shape follows the particle rule; `bool` parameters are named parameters. Codes: none.

### 16.4 Text

**Model.**
- `string` is immutable UTF-8. It either borrows its bytes (a literal, a request body, a slice) or owns them; `s.copy()` and `s.copy(to: arena)` make owned copies.
- `s.length` is the byte length, O(1). There is no integer indexer; `rune` is the 32-bit Unicode scalar.
- A string has no mutating members; text is built with `StrBuf`, interpolation or `joined`. String `+` stays deferred.
- An `-ed` result that is a sub-range of the original (`trimmed()`, `parts`, slices) is a borrowed view and never allocates. Only results with new text allocate.
- `$"…"` allocates, except passed directly to a formatting sink: `print`, `log`, `panic`, `StrBuf.append`.

**Queries and views**

| Member | Returns | Alloc | Notes |
|---|---|---|---|
| `length` | `i64` | no | Bytes |
| `isEmpty`, `isAscii` | `bool` | no | |
| `runeCount` | `i64` | no | O(n) |
| `bytes`, `runes`, `utf16` | views | no | `bytes` is a `ReadOnlySpan<u8>` |
| `lines` | view of `string` | no | `\n` and `\r\n` |
| `parts(by: sep)`, `parts(by: sep, limit: n)` | view of `string` | no | Splitting |
| `s[a..b]` | `string` (borrowed) | no | Byte range; traps when not on a rune boundary |
| `position(x)`, `position(x, from: i)`, `lastPosition(x)` | `i64?` | no | Byte position of the first or last occurrence |
| `count(x)` | `i64` | no | Non-overlapping occurrences |
| `words`, `graphemes` | views | no | `std.text` (Unicode segmentation) |

**Assertions:** `contains(x)`, `startsWith(x)`, `endsWith(x)`, `equals(t, as: .caseless)`. Plain equality is `==`. `matches(re)` and `replaced(re, by: y)` arrive with `std.regex` (§15.4).

**Copies**

| Member | Alloc | Notes |
|---|---|---|
| `trimmed()`, `trimmed(from: .start / .end)`, `trimmed(by: [' ', '\t'])` | no | View |
| `lowercased()`, `uppercased()`, `caseFolded()` | yes | Invariant |
| `camelCased()`, `pascalCased()`, `snakeCased()`, `kebabCased()`, `slugged()` | yes | Identifier and URL forms; derivations use them |
| `replaced(x, by: y)` | yes | |
| `truncated(to: n)`, `truncated(to: n, by: "…")` | yes | Cuts on a grapheme boundary |
| `padded(to: n, by: ' ')` | yes | `width:` in a spec is usually better |
| `wrapped(at: 80)` | yes | |
| `repeated(n)` | yes | |
| `escaped(for: .json / .csv / .shell)` | yes | Display escaping; sinks stay typed (`Html`, `Sql`, `Arg`) |
| `normalized(as: .nfc / .nfd)` | yes | `std.text` |
| `xs.joined(by: sep)` | yes | On a collection of strings |

Prefix and suffix views (`prefix(through:)`, `dropped(first:)`) are not named yet: the Sūq friction log decides, and byte slices cover them meanwhile.

**Building: `StrBuf`**

```csharp
var buf = StrBuf(capacity: 256)
buf.append($"order {order.id}: ")       // formats straight into the buffer
buf.append(total)                        // any IDisplay value
buf.insert("!", at: 0)
buf.clear()
let text = buf.finish()                  // a loan on the buffer, no copy (revision 0018)
```

**Conversions:** `string(x)` (`IDisplay`), `string(n, as: .hex / .binary / .octal / .decimal)`, `T.parse(text)` / `T.tryParse(text)` with the same `as:`, `f32.tryParse(text)` / `f64.tryParse(text)` (§6.2; revision 0015), and the codecs. Every binary-to-text conversion is a codec, like `Hex` and `Base64`; `string(x)` is only the `Display` conversion, for every type, including byte spans (`[104, 105]`):

```csharp
let s = try Utf8.decode(bytes)                   // fails Utf8Error with the position of the bad byte
let s = Utf8.tryDecode(bytes)                    // string?
let s = Utf8.decode(bytes, invalid: .replace)    // lossy: U+FFFD, never fails
let s = try Latin1.decode(bytes)                 // kit
let s = try Utf16.decode(units)                  // std.text
let hex = Hex.encode(digest)
let raw = try Base64.decode(text)
```

`string.fromUtf8`, `try string(bytes)`, `string.tryFrom(bytes)` and `string(bytes, as: .latin1)` are renamed under BYN2801 to the codec forms.

**Literals:** `"…"`, `$"…"`, `b"…"` (bytes; not in 0.6), `sql"…"` with `$n`. `html"…"` and interpolating `sql"…{x}…"` stay deferred. A raw multi-line literal is `"""…"""` (§2.3).

**Culture.**
- **No ambient culture.** No operation reads a global or per-thread locale; a call's result never depends on the machine.
- **`std` is ordinal or invariant:** `==`, `<`, `compare`, `contains`, `startsWith`, `endsWith`, `position` and `count` compare bytes (UTF-8 byte order is code-point order). `lowercased()` and `uppercased()` use Unicode's invariant mappings (`"I".lowercased()` is always `"i"`). `equals(t, as: .caseless)` uses Unicode case folding without the Turkic special cases.
- **Culture is explicit, through `kit.intl`,** with the `for` particle:
  ```csharp
  let tr = Culture("tr-TR")
  "FILE".lowercased(for: tr)                  // "fıle"
  names.sorted(by: Collator(for: tr))          // dictionary order
  let shown = string(price, for: Culture("ms-MY"))
  ```
  A language's own title case is only in `kit.intl` (`titlecased(for:)`); `std.text` has Unicode's default one, the same for every language (Q1429).

**`std.text`** (0.5.9, Unicode 16.0.0; struct renamed from `Text` to `Unicode` in 0.6.0) is `import std.text`. Its members are static, on `Unicode`, until the compiler makes them members of `string` (Q1430):

| Member | Returns | Notes |
|---|---|---|
| `Unicode.uppercased(s)`, `Unicode.lowercased(s)`, `Unicode.titlecased(s)` | `string` | Full mappings that depend on no language: `ß` → `SS`, final `Σ` → `ς` (Q1432). The members of `string` stay simple, one character to one |
| `Unicode.caseFolded(s)` | `string` | Full case folding, without the Turkic mappings |
| `Unicode.equalsCaseless(s, to: t)` | `bool` | Equal foldings; never allocates; no normalization (Q1431) |
| `Unicode.simpleUppercase(r)`, `simpleLowercase`, `simpleTitlecase`, `simpleCaseFold` | `rune` | Simple mapping of one `rune` |
| `Unicode.normalized(s, as: .nfc / .nfd)` | `string` | UAX #15 |
| `Unicode.isNormalized(s, as: .nfc / .nfd)` | `bool` | Quick check, then an exact one where it is in doubt |
| `Unicode.graphemes(s)` | view of `string` | Extended grapheme clusters, UAX #29; never allocates |

`uppercased`, `lowercased`, `caseFolded` and `normalized` return `s` itself, borrowed, when nothing changes; ASCII text is always in both normal forms. Time is linear in the text.

**Formatting.** `IDisplay` has one required member, in the `xInto` pattern:

```csharp
public interface IDisplay {
    void formatInto(ref StrBuf buffer, as FormatSpec spec)
}
```

`string(x)`, interpolation and `StrBuf.append(x)` all call it; `@derive(Display)` generates it for plain structs. Specs are named arguments inside the interpolation hole (canonical):

| Spec | Applies to | Example |
|---|---|---|
| `as: .hex / .binary / .octal / .decimal` | Integers | `{n, as: .hex}` → `ff` |
| `digits: n` | Floats (`n` fractional digits of the exact value, ties to even, fixed notation; §6.6), `Money` | `{x, digits: 2}` → `3.14` |
| `width: n`, `fill: c`, `align: .start / .end / .center` | All | `{id, width: 6, fill: '0'}` → `000042` |
| `grouping: true` | Numbers | `1,234,567` (invariant) |
| `case: .upper` | Hex, booleans | `FF` |
| `as: .iso / .date / .time` | Dates and times | `2026-10-24T09:30:00Z` |
| `as: .debug` | All | Developer view: quoted strings, field names, `[104, 105]` |
| `for: culture` | Numbers, dates, `Money` | `kit.intl` only |

Compact input forms, expanded by `bayan format` (BYN1843): `{n:hex}`, `{n:binary}`, `{n:octal}`, `{x:.2}`, `{d:iso}`, `{x:debug}` (§21.5).

**Scope.**
- 0.3: the model; `length`, `isEmpty`, `isAscii`, `runeCount`, `bytes`, `runes`, `utf16`, `lines`, `parts`, slices, `position`, `lastPosition`, `count`; the assertions (`equals(as: .caseless)` compares ASCII letters only; `Unicode.equalsCaseless` of `std.text` all of them); `trimmed`, `lowercased`/`uppercased` (Unicode simple case mapping; U+0130 and U+0131 map to themselves, as .NET's invariant casing; revision 0015), `replaced` (literal), `joined`, `repeated`; `StrBuf`; `string(x)`, `string(n, as:)`, `parse`/`tryParse`; `Utf8` and `Hex`; `IDisplay.formatInto` and the specs `as`, `width`, `fill`, `align`, `digits`, `debug`; BYN1843.
- 0.5.9: `std.text` as listed above.
- (not in 0.6) the rest of `std.text`: `words`, `truncated`, `wrapped`, the identifier-case members, `slugged`, `escaped`, `Utf16.decode`, regex `replaced`, `grouping`, date specs.
- `kit`: `kit.intl` (`Culture`, `Collator`, `for:` on case, formatting and sorting, `titlecased`), `Latin1` and other encodings.

> Revision 0003 §3–§6: one place for the string model, the API, culture and formatting (round 2's pending `format()` item); no operation depends on the machine's locale, and specs are named arguments like every other option. Codes: BYN1843, BYN2801.

### 16.5 `std.time`

> **Status:** partial (the time units, `Duration` and `Uptime` are built, spec 028; the calendar types stay spec 021)

The `std.time` module provides value types, units, arithmetic, clocks, zones, formatting and parsing for points on the timeline and civil calendar dates. Every type is a `Copy` value; accessors and operations are pure and never allocate.

#### Types

| Type | Meaning | Layout | Range |
|---|---|---|---|
| `Instant` | Point on the UTC timeline | i64 s + i32 ns (16) | Years −9999 to 9999 |
| `Duration` | `type Duration = Nanoseconds`, signed | i64 (8) | ±292 years |
| `Date` | Civil date, proleptic Gregorian, has year 0 | i16 year, u8 month, u8 day (4) | −9999 to 9999 |
| `Time` | Time of day | i64 ns since midnight (8) | 00:00 to 23:59:59.999999999 |
| `DateTime` | `Date` + `Time` | 16 | Same as `Date` |
| `Offset` | Fixed UTC offset, east positive | i32 s (4) | ±25:59:59 |
| `TimeZone` | Interned handle into immutable rule data | u32 (4) | |
| `ZonedDateTime` | `Instant` + zone + cached offset | 24 | |
| `Period` | Calendar amount, normalized | `Months` + `Days` (8) | Normalized calendar amounts |
| `Uptime` | Monotonic reading that includes suspend | i64 ns (8) | |
| `Weekday` | `enum`, `.monday` … `.sunday`; `isoNumber` is 1–7 | | |

Month accessors return a plain `i32` 1–12 everywhere (`Date` stores the month as `u8`); only `Weekday` is an enum. The proleptic calendar has year 0. `Time.midnight` (00:00:00), `Time.noon` (12:00:00), and `TimeZone.utc` are provided as static constants.

#### Time units

Time units live in `core` and require no import:

```csharp
unit Nanoseconds(ns): i64
unit Microseconds(us) = 1000 ns
unit Milliseconds(ms) = 1000 us
unit Seconds(s) = 1000 ms
unit Minutes(min) = 60 s
unit Hours(h) = 60 min
```

`core` also provides `type Duration = Nanoseconds`, with no import: a signed 64-bit copyable value whose conversions and operations are pure and never allocate. Because `Duration` is `Nanoseconds`, every coarser `core` time unit converts implicitly to `Duration`, and `Duration` converts to coarser units through the rounding methods (§3.4).

The millisecond unit is `Milliseconds`.

- **Conversion:** conversion toward finer units is implicit; an implicit coarser conversion is BYN2347. Conversion toward coarser units is explicit and names the rounding: `rounded<U>()`, `floor<U>()` or `ceiling<U>()`, with the type argument always written; a target that is not a coarser unit of the receiver's family is BYN2345. Where a unit type is expected, bare numeric literals are rejected, including `0` (write `0s`; BYN2346).
- **Input forms:** `µs` (both U+00B5 and U+03BC) is an input form for `us`.
- **Declaration clashes:** a unit that declares a `core` time-unit symbol (`unit Spins(s): i64`) is BYN2332 at the declaration, as is a unit that takes a built-in suffix symbol (`f`, `dec`, §2.3) or one that a second import already brings in.
- **Suffix rules:** no time unit uses `d`. An unknown symbol on a literal is BYN2331; a float literal takes no unit suffix (BYN2343). Minutes use `min`: `5m` without a meters import is BYN2344, with help indicating minutes are `min`; `1d` is BYN2803.

#### Calendar units

Calendar units arrive only with `import std.time`:

```csharp
unit Days(d): i32
unit Weeks(w) = 7 d
unit Months(mo): i32
unit Years(y) = 12 mo
```

- Days and months never convert into each other or into time units.
- `Period(months:days:)` combines them. Equality is normalized, so `1y == 12mo` and `1w == 7d`.

#### Time of day

- **Construction:** `Time(hour:minute:)`, with optional `second:` and `nanosecond:`. There is no `24:00`.
- **Conversions:** `Duration(t)` converts time of day to a duration since midnight; `Time(d)` constructs time from duration (traps outside [`0s`, `24h`)); `Time.tryFrom(d)` returns `Time?`.
- **Arithmetic:** `t ± time unit` wraps around midnight; `t.tryAdded(d)` returns `null` instead of wrapping. `b - a` gives a signed `Duration`.

#### Arithmetic

| Left | Right | Result | Rule |
|---|---|---|---|
| `Instant` | ± time unit | `Instant` | Exact |
| `Instant` | − `Instant` | `Duration` | May be negative; traps past ±292 y |
| `Instant` | ± calendar unit | error | Compile error (`CalendarUnitOnInstant`) |
| `Date` | ± calendar unit or `Period` | `Date` | Clamps at month end |
| `Date` | − `Date` | `Days` | Exact day difference |
| `Date` | ± time unit | error | Compile error (`TimeUnitOnDate`) |
| `Time` | ± time unit | `Time` | Wraps around midnight |
| `Time` | − `Time` | `Duration` | Signed duration |
| `DateTime` | ± calendar unit or `Period` | `DateTime` | Clamps at month end |
| `DateTime` | ± time unit | `DateTime` | Carries into days |
| `DateTime` | − `DateTime` | `Duration` | Civil, no DST |
| `ZonedDateTime` | ± time unit | `ZonedDateTime` | Exact timeline step |
| `ZonedDateTime` | ± calendar unit | `ZonedDateTime` | Civil step, then `.compatible` resolution |
| `ZonedDateTime` | ± `Period` | `ZonedDateTime` | Civil step, then `.compatible` resolution (Q1240) |
| `ZonedDateTime` | − `ZonedDateTime` | `Duration` | Timeline difference |
| `Uptime` | ± time unit | `Uptime` | Exact; a coarser unit converts implicitly (finer only, §3.4) |
| `Uptime` | − `Uptime` | `Duration` | Signed; may be negative |

- **Clamping:** month steps clamp to month end: Jan 31 + `1mo` is Feb 28 (Feb 29 in a leap year), and Feb 29 + `1y` is Feb 28. Clamping is not reversible, and two steps can differ from one (Jan 31 + `1mo` is Feb 28, Feb 28 + `1mo` is Mar 28; whereas Jan 31 + `2mo` is Mar 31).
- **Strict forms:** `tryAdded` / `trySubtracted` return `T?`, giving `null` instead of clamping or wrapping. They are the strict forms of a total operation, not the attempt form of a failing `added` (GRAMMAR item 4).
- **DST failure:** `ZonedDateTime` arithmetic never fails; it resolves a skipped or ambiguous local time with `.compatible`. For a typed `LocalTimeError` instead, step the civil value and rebuild it: `ZonedDateTime(z.dateTime + 1d, at: z.zone)` fails `LocalTimeError`.

#### Method forms

| Form | Use |
|---|---|
| `a + 1d`, `a - 1d` | Canonical |
| `a.added(1mo)`, `a.subtracted(1w)` | `-ed` copies, for chains |
| `a.tryAdded(1mo)`, `a.trySubtracted(1mo)` | Strict forms, returns `T?` |
| `x += 1w`, `x.add(1w)` | Mutate a `var` |

Calling a mutating verb on a `let` raises [BYN3100](diagnostics/BYN3100.md); for time values its help is planned to read "write `a + 1w`" (Q1243; BYN3100's doc and the binder are unchanged in Phase 1a).

#### Differences, ranges, queries

- **Differences:** `Days(from: a, until: b)`, `Months(from: a, until: b)`, `Period(from: a, until: b)`, `Seconds(from: a, until: b)`. Differences count from the start and truncate toward zero.
- **Recurrence:** `start.series(by: 1mo, until: end)` yields `start + n * step`. Steps are never chained from prior results, preventing month-end drift. `series` takes `until:` only; there is no `through:` form (Q1160).
- **Ranges:** half-open ranges use `from: … until:`; inclusive ranges use `through:`. Which functions take these labels, beyond the differences and `series` above, is open (Q1242).
- **Queries:** `weekday`, `dayOfYear`, `daysInMonth`, `isLeapYear`, `startOfMonth`, `endOfMonth`, `startOfIsoWeek`.
- **Next and previous:** `today.next(.friday)` (strictly after, never today), `today.next(.friday, inclusive: true)` (today if it is Friday), `today.previous(.monday)`. Neither word ends in `-ed`, so BYN5905 does not apply and no exemption is needed.
- **Start of day:** `d.startOfDay(at: zone)` returns `ZonedDateTime` and fails `LocalTimeError.skipped` if midnight was skipped by a DST transition. If midnight is ambiguous, it returns the earlier one, the first instant of that day (Q1241).

#### Clocks

- **Effects:** readings use the `clock` effect: `Instant.now()`, `Uptime.now()`, `ZonedDateTime.now(at: zone)`, `Date.today(at: zone)`. A caller without `uses clock` is BYN6003. `Uptime.now()` never allocates, and a later reading in one process run is never less than an earlier one.
- **No ambient zone:** `Date.now()` is a compile error (`DateHasNoNow`).
- **Durations and serialization:** time elapsed since an `Uptime` reading is `Uptime.now() - start`, a `Duration`. `Uptime` does not mix with `Instant`, and deriving a serializer for `Uptime` is a compile error (`UptimeSerialized`).
- **`Uptime` values:** `Uptime` is a built-in type of `std.time`, not a struct, so its operators are built in. It supports `==`, `!=`, `<`, `<=`, `>` and `>=`; `Uptime - Uptime` gives a signed `Duration`, and `Uptime ± Duration`, or a coarser time unit by implicit finer conversion (`start + 5s`), gives an `Uptime`; `t += d` and `t -= d` on an `Uptime` place take the same right sides and evaluate `t` once. It converts implicitly to and from neither integers nor `Duration`: `Duration + Uptime`, `Uptime + Uptime` (`t += start` included) and `Uptime` with a non-time unit are BYN2404, and a bare literal beside it (`start + 1`) is BYN2346, with no fix-it where the error names `Uptime` itself (`start == 0`, `0 + start`), since `Uptime` has no literal or constructor. It has no `IDisplay`: `string(t)` and `$"{t}"` are BYN2306; debug output prints `Uptime(81234567 ns)`. Every `Uptime` operation is pure, needs neither `clock` nor `alloc`, and traps on overflow in every build mode (§0, §17).
- **Platform clocks:** `Uptime` monotonic readings include suspend on every platform (Linux `CLOCK_BOOTTIME`, macOS `mach_continuous_time`, Windows `QueryInterruptTimePrecise`). No `AwakeTime` clock exists. A compilation target lacking such a clock is BYN9103; there is no fallback to another clock.
- **Fakes:** `provide clock: FakeClock(at: t) { }` and `ManualClock` with `advance(by:)`.
- **Smearing:** `Instant.now()` may be smeared or stepped across leap seconds.
- **Sleep:** `Fiber.sleep(for: duration)` (§13.5) uses `Uptime` and replaces a free `sleep(for:)`. `sleep(until: Instant)` is a wall-clock deadline that re-checks after clock steps; it stays in `std.time`, outside phase 1, and when it ships it suspends, so it becomes `Fiber.sleep(until:)` with `suspend`. (rev 0027)

#### Zones

```csharp
union error LocalTimeError {
    skipped(ZonedDateTime before, ZonedDateTime after)
    ambiguous(ZonedDateTime earlier, ZonedDateTime later)
}

let meeting = ZonedDateTime(local, at: kl) catch switch {
    .skipped s => s.after
    .ambiguous a => a.earlier
}
```

- **Construction:** `ZonedDateTime(local, at: zone)` fails `LocalTimeError`. Supplying `resolution: .earlier | .later | .compatible` makes construction infallible.
- **Comparison:** `==` and hashing are structural (instant plus canonical zone ID). There is no `<`; ordering is done through `.instant`.
- **Offsets:** there is no DST flag. Values expose `offset` and `standardOffset`; their difference may be negative.
- **Standard library scope:** `std.time` contains `TimeZone.utc` and fixed offsets (`Offset`) only. Full IANA database rules live in `kit.tz`.
- **Parsing:** `TimeZone.parse(id)` fails and `TimeZone.tryParse(id)` returns `TimeZone?`. Both reject `Etc/GMT±n`, POSIX TZ strings and abbreviations with help pointing to `+08:00` or an IANA ID (`LegacyZoneName`).
- **Zone IDs:** preserved as written, compared canonically, resolved only through the database index (never as file paths), and serialized as text.

#### Format and parse

- **Standards:** `IDisplay` and `.iso` follow RFC 3339 and RFC 9557. `.rfc3339` is strict and fails for years outside 0000–9999; `.iso` uses expanded `±YYYYYY` representation for those years.
- **Durations and periods:** a `Duration` displays in unit form (`1500000000 ns`, §3.4); ISO units (`PT1H30M`, `-PT5S`) come from an explicit formatter; `Period` formats as `P1Y2M3D`.
- **Custom output:** formatted via interpolation specs, `$"{d.year}-{d.month, as: .digits(2)}"`, written into the caller's buffer.
- **Custom input:**
  - Layouts are compile-time constants: `const DateLayout(.day(digits: 2), "/", .month(digits: 2), "/", .year)`. Invalid layouts fail at compile time (`InvalidDateLayout`).
  - `Date.tryParse(text, as: layout)` parses custom layouts.
  - A two-digit year layout requires `pivot:`.
- **Parsing rules:**
  - `T.parse` fails `TimeParseError`; `T.tryParse` returns `T?`.
  - Parsing is strict, rejecting more than 9 fraction digits and input exceeding maximum length.
  - Taint is preserved (`Untrusted<string>` input yields `Untrusted<Date>` output).
- **Offset requirements:** `Instant` parsing requires an offset; `Instant.parse("2026-01-01")` fails.
- **Leap seconds:** `:60` fails by default; passing `leapSecond: .clamped` accepts it.
- **Offset mismatch:** a stored offset that disagrees with zone rules fails `.offsetMismatch` unless resolved by `offsetConflict: .keepZone | .keepOffset`.
- **Weeks:** ISO weeks only in `std.time`; localized culture weeks live in `kit.intl` with `for:`. Localized output cannot be parsed back.

#### Interop

- **Named epochs:** `Instant(unixSeconds: s)` and `Instant(unixMilliseconds: ms)` require explicit labels; bare epoch numbers are rejected.
- **Floats:** no float constructors exist except `Duration(seconds: f64, rounding:)`.
- **Codecs and serialization:** codecs and `@derive(Row)` declare precision. Silent truncation produces a compile error (`ImplicitTruncation`); truncation must be written explicitly as `rounded<U>()`.
- **Database mapping:**

| Bayān | Postgres |
|---|---|
| `Instant` | `timestamptz` |
| `DateTime` | `timestamp` |
| `ZonedDateTime` | `timestamptz` + zone ID column, or RFC 9557 text |
| `Date` | `date` |
| `Time` | `time` (never `timetz`) |
| `Duration` | `bigint` ns |
| `Period` | `interval` (months and days); a non-zero time part is rejected on read (Q1161) |

- **C ABI:** `std.c` maps `time_t` with an integer width check.

#### Testing

- **`@timeSensitive`:** tests marked with `@timeSensitive` rerun under `provide clock` across a fixed corpus:
  - ISO week-year flips (Dec 28 – Jan 4);
  - Feb 28 and 29 in leap and non-leap years;
  - Dec 31 of a leap year;
  - DST gap and overlap in several zones;
  - Samoa's skipped 2011-12-30;
  - Brazil's missing midnight;
  - a backwards clock step.
- **Lints:** reading the real clock in a test without `@timeSensitive` or an explicit `provide clock` triggers lint `UntestedClockUse`.

#### Non-ISO calendars

Hijri and other non-ISO calendars are out of scope for `std.time` and live in `kit.calendar`.

#### Placement

| Module | Contents |
|---|---|
| `std.time` | Core date and time types, calendar units (time units are in `core`), civil arithmetic, clocks, formatting and parsing, fixed offsets, `TimeZone.utc` |
| `kit.tz` | IANA timezone database, system or bundled; runtime reload into immutable tables; Windows ID mapping; system-zone lookup (`uses env, fs`); `TimeZone.database.version` |
| `kit.intl` | Localized names, culture-sensitive formatting, locale weeks |
| `kit.calendar` | Non-ISO calendars, converting through `Date` (proposed) |

#### Planned diagnostics

Diagnostic numbers are allocated at merge:

| Name | Rule | Fires on |
|---|---|---|
| `CalendarUnitOnInstant` | types/units | `instant + 1d` |
| `TimeUnitOnDate` | types/units | `date + 3h` |
| `TimeIsNotDuration` | types | `Time` used where a `Duration` is expected, or the reverse |
| `MinutesNotMeters` | spelling | `5m` with no meters unit imported |
| `RetiredDoubleSuffix` | spelling | C# `1d` meant as a double |
| `DuplicateUnitSymbol` | imports | Two imported units with one symbol |
| `DateHasNoNow` | spelling | `Date.now()` |
| `ReassembledDate` | patterns | `Date(year: d.year + 1, …)` |
| `WallClockMeasurement` | patterns | Timing with `Instant.now()` |
| `UptimeSerialized` | derivation | Serializing `Uptime` |
| `ImplicitTruncation` | derivation | Precision lost in a codec or row |
| `LegacyZoneName` | patterns | `Etc/GMT±n` or POSIX TZ in a literal |
| `InvalidDateLayout` | types | A bad `const DateLayout` |
| `UntestedClockUse` | tests | A test reading the real clock without `@timeSensitive` |

---

## 17. Numerics

| Build | `a + b` on overflow |
|---|---|
| debug, safe, fast, small | Traps |

Overflow is a bug and traps in every build mode, for integers and `dec` alike (§3.1). `+% -% *%` wrap; `+| -| *|` saturate; compound forms `+%=` etc. (integers only). The compiler removes checks it can prove unnecessary (loop counters, values of distinct types with `requires` ranges; not in 0.5).

Floats are IEEE 754; C is emitted with `-ffp-contract=off`; `@fastMath` opts in per function at run time and is ignored during comptime evaluation, so a `@fastMath` function's comptime and runtime results may differ (§12.4). Derived equality on structs containing floats uses IEEE `totalOrder` (so a struct containing NaN equals itself, and `0.0` and `-0.0` differ there, unlike `==`); floats and types containing them are not `Map` keys (§3.5, BYN2433, BYN2434). (rev 0024)

> Round 2 §3: replaces "wraps in fast"; an arithmetic bug must not change meaning with the build mode.

---

## 18. FFI (partial in 0.6: `extern c`, `@link`, `@cLayout`, pointers, `cstr`, `@exportC`, `p.value` and callbacks as §18.1 lists; no comptime header import)

```csharp
@link("sqlite3")
extern c {
    c_int sqlite3_open(cstr filename, out Sqlite3* db)
    @blocking c_int sqlite3_step(Sqlite3Stmt* stmt)
}

@cLayout
struct Timespec {
    c_long tvSec
    c_long tvNsec
}

@exportC("tally_settle")
public c_int settleC(…) { … }
```

- C types: `c_char`, `c_schar`, `c_uchar`, `c_short`, `c_ushort`, `c_int`, `c_uint`, `c_long`, `c_ulong`, `c_longlong`, `c_ulonglong`, `c_size`, `c_float`, `c_double`, `c_void` (only behind a pointer) and `cstr`; `c_size`, `c_float` and `c_double` stay by the owner's decision of 2026-12-10 (spec 023 OQ10).
- `@link("m")` on an `extern c` block links a library (`-lm`); a macOS framework is `@link(framework: "AppKit")` there, refused for a target that is not macOS (owner, 2026-12-10, spec 023 FFI Q5). A second, named argument `os: .linux`, `.macos`, `.windows` or `.wasi` (`@link("m", os: .linux)`, `@link(framework: "AppKit", os: .macos)`) links the library only when building for that OS and ignores it otherwise; a framework limited to `.macos` is then not refused elsewhere. `os:` follows the one string literal, and any other argument shape is BYN1103. `comptime if` (§12.4) is the later general mechanism (owner, 2026-12-11). Inside a `comptime if` branch, `os:` interacts with the branch's targets as §12.4 says (spec 031).
- A pointer type `T*` holds a non-null address; `T*?` is C's nullable pointer and may appear wherever `T*` may in an `extern c` signature or `@cLayout` field. C NULL crosses as `null`. A callback's parameter and return types may be `T*?` or `cstr?` too (§18.1). A NULL crossing into a plain `T*` (return, `out T*`, or `@cLayout` field read) traps in every build mode. Two pointers of the same type compare with `==`/`!=` by address. The same rule covers `cstr` and `cstr?` (owner, 2026-12-10, Q1341).
- Pointer types are postfix: `T*` (`Sqlite3* db`, `u8* buf`). A pointer C must not write through is `readonly T*` (C `const char*` is `readonly u8*`). The prefix forms `*T`, `*mut T` and `*const T` are input forms (BYN1833).
- Pointer types are allowed only in `extern` declarations, in the signature of an `@exportC` function, as a field of a `@cLayout` struct typed exactly `T*` or `T*?`, never nested in another type (any pointee an `extern c` signature takes, BYN8404 otherwise; owner, 2026-12-11, Q1365), and as a private `T*` field of a `struct unique` with `dispose(move this)`, touched only in `unsafe` (BYN1113, revision 0019); `unsafe because` blocks extend the rule when they first parse (not in 0.6).
- Inside `unsafe because`, `p.value` of a `T*`, where `T` is a `@cLayout` struct, a C scalar other than `c_void`, or a Bayān number with an exact C equivalent (`u8`, `i8`, `u16`, `i16`, `u32`, `i32`, `u64`, `i64`, `f32`, `f64`), is the pointee as a place: `p.value` reads it, `p.value = v` and `p.value.field = v` write it, and C sees the write. Through a `readonly T*` it is read-only (BYN3104). A `T*?` is narrowed first (§7.2); on an un-narrowed one `.value` is the optional-member error. Outside `unsafe` it is BYN8005. A `c_void*` or a `bool*` has no `.value` (BYN2021; a byte other than 0 or 1 read as `bool` is undefined; Q1397). There is no pointer arithmetic, indexing or address-of; `[x].span.pointer` copies `x` (owner, 2026-12-13, decision 2b (a)).
- A `@cLayout` field of a function type, or a fixed array of them, is a C function pointer (Q1379), set from a named function or a lambda that captures nothing, under the rules of an `extern` callback parameter (§18.1). Inside an optional it has no C layout (BYN8425).
- `@exportC("sym")` on a function outside `extern c` makes `sym` its C symbol. Its parameters and result take the types an `extern` signature may take (C types, `cstr`, `T*`, `T*?`, `cstr?`, `c_void*` and `@cLayout` structs; `out` is refused, BYN8404), and a C caller reaches the Bayān function through a wrapper with C types: a C NULL into a plain `T*` or `cstr` parameter traps in every build mode, a `T*?` or `cstr?` one arrives as `null`, and a `null` result returns NULL. The particle rule (BYN5004, BYN5006) does not apply to it, since its C caller fixes its signature. The symbol must be a C identifier (BYN8423). An exported function is neither generic nor `fails`, since its C caller has one signature and no error to receive (BYN8404). A function-typed parameter is refused (BYN8404): C passes a bare function pointer, which a Bayān function value is not. The function is not `suspend`, declared or inferred, since its C caller has no fiber to park (BYN8443). `@exportC` on a method is refused (BYN8444). The symbol is not one an earlier `@exportC` takes, does not start with `byn_` and is not `main` (BYN8445).
- `~` applies to an unsigned C integer (`c_uchar`, `c_ushort`, `c_uint`, `c_ulong`, `c_ulonglong`, `c_size`) as it does to `u64`, with the result of the same C type. The other operators still refuse a C type (BYN8405). A C integer literal must fit the narrowest width of its type on every target, 32 bits for `c_long` and `c_ulong`, so all bits of a `c_ulong` are `~c_ulong(0)` (BYN2313; question Q1369). `~` on a C integer is not a compile-time constant: its value depends on the target's width, so the C compiler computes it, and a parameter default cannot be `~c_ulong(0)` (BYN2316).
- C and Objective-C glue is compiled with `bayan cc` (§21.2) and linked with `--link-object <file>` on `bayan build`, `run`, `test`, `bundle`, and `dist` (spec 034, Q1419): an object file or static library (`.o`, `.obj`, `.a`, `.lib`) built for the same target. The option is repeatable; the files are linked in order, before the `@link` libraries, so a library the glue needs is named by `@link` as usual. `bayan cc -c glue.m -o glue.o`, then `bayan build --link-object glue.o` (or `bayan run --link-object glue.o`, `bayan test --link-object glue.o`, `bayan dist --link-object glue.o`). `package.byn` does not take objects yet.
- `comptime CImport("header.h")` translates headers.
- Calling `extern` functions requires `unsafe`; libraries wrap them once in safe APIs.
- `span.pointer` of an empty span is a non-null address aligned for the element, never read since the length is 0, so `write(fd, s.pointer, c_size(s.length))` and `memcpy` with length 0 take it, as every supported libc accepts a non-null pointer there (owner, 2026-12-11, Q1366).
- `build.addCSource(…)` compiles C dependencies from source via `zig cc`.
- `kind: .sharedLib` / `.staticLib` generates a C header automatically.
- Callbacks from C onto fibers switch to the thread stack. A panic in a callback aborts.
- `cstr` → `string` validates UTF-8; non-validating conversion only in `unsafe`. Exported signatures use C-compatible types; handing pointers to C requires `unsafe`.
- Nul-terminated UTF-16 strings (Windows APIs) follow the same form as `cstr`: the conversion to `string` validates, and the non-validating one needs `unsafe`. `s.utf16` (§3.2) is the view for UTF-16 code units.

### 18.1 Callbacks from C

Owner decisions of 2026-12-10 (rounds 1–3; record: `docs/design/2026-12-10-stored-callbacks-options.md`). 0.5.2 implements rules 1, 4 and 18 (stateless callbacks: a named function or a capture-free lambda passed to an `extern c` function-typed parameter). 0.5.7 adds the registry with `ScopedKey`, `UnregisterKey` and `PermanentKey`: rules 2, 3, 6–10, 12–15, 17 and 20 for those shapes (owner, 2026-12-13, decision 2a (a); the names the rules leave open are Q1389). `NotifyKey`, `OnceKey`, `PostKey<P>` and `CallbackNotify` (rules 5, 11, 16), the region borrow of rule 19 and `replace` (rule 21) are not built yet; 0.5.8 builds `Io.Hosted` (rules 23, 24) on POSIX.

1. A function type may be the type of a parameter of an `extern c` function. Its parameters and return are C types or
   key types, and may be `T*?` or `cstr?` (C NULL arrives as `null`, a `null` result returns NULL; Q1341); it has no `fails`, and its `uses` has no `suspend`. The argument is a named function or a lambda that
   captures nothing (§9.4 rule 7).
2. A key type (`ScopedKey<I>`, `UnregisterKey<I>`, `NotifyKey<I>`, `OnceKey<I>`, `PermanentKey<I>`, `PostKey<P>`) is
   pointer-sized, is C `void*` and is never null. `I` is the handler's interface. Only the registry makes a key. A key
   has no operators and converts only through `bitcast` in `unsafe`. A key type may appear only in an `extern`
   signature, in a trampoline's parameters, and in `std.ffi`. `K?` may be an `extern` result or `out` parameter, where
   C hands back NULL as `null` (an empty Objective-C ivar; owner, 2026-12-13, decision 2a-1 (i)); a key passed to C or
   to a callback is never null.
3. An `extern` function with a function-typed parameter that mentions a key type has exactly one parameter of that same
   key type: the user data. It has exactly one `CallbackNotify` parameter when the key is a `NotifyKey`, and none
   otherwise (a `PostKey<P>` included).
4. A function-typed parameter that mentions no key type is stateless: nothing is registered and nothing is owned.
5. `CallbackNotify` is C `void (*)(void*)`. Its only value is `Callbacks.notify`. It is not optional.
6. The program has one registry, owned by the runtime. Slots never move and are not allocated from
   `context.allocator`. A slot holds a generation, a state, the registering worker thread, a call depth, the handler
   and the handler's allocator. Its state is one of: `free`; `live`; `closing` (its `Registration` is being dropped,
   and C may still call); `tombstone` (a `OnceKey` whose handler is dropped, waiting for C's one call); `draining`
   (released at depth above 0, handler alive until the outermost return); `retired`.
7. `Callbacks.reserve(move handler)` moves an `Owned<dyn I>` into a `free` slot, makes it `live`, and returns a
   `unique` `Reserved` carrying the key. Dropping a `Reserved` releases its slot.
8. Arming consumes a `Reserved`:
   - For `UnregisterKey`, `NotifyKey` and `PostKey<P>` it takes a plain value `U` and a stored function `U -> void`
     (the C unregister) and returns a `unique` `Registration<U>`.
   - For `OnceKey` the unregister function is optional (a cancel).
   - `permanent()` consumes a `Reserved` of a `PermanentKey` and returns nothing.
   - A `ScopedKey` is never armed.
9. Dropping a `Registration` whose key is stale does nothing. Otherwise the slot becomes `closing`, the unregister
   function is called with `U`, and then by shape:
   - `UnregisterKey`, `PostKey<P>`: the slot is released, and queued posts are discarded.
   - `NotifyKey`: nothing more; `Callbacks.notify` releases it, which may already have happened inside the unregister
     call.
   - `OnceKey` with a cancel function: the slot is released.
   - `OnceKey` without one: the handler is dropped and the slot becomes a `tombstone` until C calls once.

   A `closing` slot still dispatches calls to its handler, because C may call back during the unregister (GLib runs
   the destroy-notify inside `g_source_remove`).
10. Release is the only operation that drops a handler. Once per generation it adds one to the generation, so the old
    key is stale from then on. Then, at depth 0, it drops the handler through its vtable `drop`, frees it with the
    recorded allocator and makes the slot `free`. At depth above 0 it makes the slot `draining` instead (rule 14).
    Releasing a stale key does nothing, in every build mode.
11. `Callbacks.notify` releases its key. A `OnceKey` slot is released when its call returns.
12. Key layout: on a 64-bit target a 32-bit index and a 32-bit generation; on a 32-bit target 16 and 16. The
    generation starts at 1. A slot whose generation reaches the maximum becomes `retired` and is never reused. A
    `reserve` with no slot left panics `callback registry full`.
13. A trampoline reaches its handler only through `Callbacks.call(key, else: v, h => …)`. In every build mode it
    checks, in order:
    - `tombstone`: returns `v`, and frees the slot (a closed registry leaves it).
    - Generation mismatch: panics `callback on a released registration`.
    - Calling thread is not the slot's thread: panics `callback on a foreign thread`.
    - Registry closed: returns `v`. Misuse above panics even during shutdown.
    - Depth above 0 and the method takes `ref this`: panics `callback re-entered`.

    It then adds one to the depth, calls `h` with the handler, and subtracts one. A method with a read-only `this` may
    re-enter.
14. A release at depth above 0 defers the handler drop until the depth returns to 0, at which point the slot becomes
    `free`. The unregister call of rule 9 is not deferred.
15. `Reserved` and `Registration<U>` are not `ISendable`, and are dropped on the registering worker. Release runs only
    on that worker.
16. A `PostKey<P>` handler implements `IPost<P>` (`void receive(ref this, P value)`). Its trampoline is supplied by the
    runtime. `P` is a `@cLayout` struct with no pointer field. On any thread, the trampoline reads the slot's
    generation atomically, copies `P` into the owning worker's inbox, wakes the scheduler (`byn_sched_wake`), and
    returns to C the constant given at `reserve`.
    - The inbox capacity is given at `reserve`. A post to a full inbox is dropped and counted in
      `registration.dropped`.
    - The handler runs on the owning worker, in arrival order.
    - A queued post whose key is stale is discarded. The inbox belongs to the slot and is never freed while the
      registry is open, so a post that races a release is queued and discarded, or refused, and never touches freed
      memory.
17. A handler never runs on a thread other than its slot's thread.
18. An `extern` call that passes a function has the `uses` of that parameter's function type, and the passed
    function's effects must be within it (BYN6005). A panic in a callback aborts (§18).
19. `Reserved` and `Registration<U>` borrow the region of the handler's allocator (§9.4 rules 3, 6 and 8): they cannot
    outlive an arena, and `arena.reset()` is an error while one is live. `permanent()` requires a handler whose
    allocator lives as long as the program. `Owned<T>` records the allocator that made it, and release frees with it
    whatever `context.allocator` is at the time (as §16.1 rule 9).
20. At exit, and on abort, the registry closes before anything else is torn down. No unregister function and no
    handler `dispose` runs at exit. In debug builds and tests, each live slot that is not permanent is reported as a
    leak with its `reserve` location (a test with one fails, §9.2); tombstones are reported separately.
21. `registration.replace(move handler)` drops the slot's handler and puts the new one in the same slot, under the
    same key and generation. It calls no C function. At depth above 0 the old handler's drop is deferred as in rule 14.
    The handler type must be the registration's `I`. For a C setter that replaces the previous callback
    (`glfwSetKeyCallback`, `sqlite3_trace_v2`), `replace` is the way to change handlers. Assigning a new
    `Registration` to a variable that holds one registers the new callback first and then drops the old one, whose
    unregister clears the new callback. This is a hazard the compiler does not catch.
22. `sender.trySend(move value)` returns `T?`. It returns `null` when the value is queued, and gives the value back
    when the channel is full. It fails `ChannelError.closed` when the receiver is gone. It never parks, is not a
    suspend point, and may be called outside a fiber on the worker that owns the channel's receiver, which is where a
    callback runs (§18: callbacks switch to the thread stack). It wakes a parked receiver.
23. `provide io: Io.Hosted(by: host) { … }` runs fibers only inside `Io.turn()`. `host` implements `IHost`
    (`void wake(this)`).
    - `host.wake()` may be called from any thread, and makes the host loop call `Io.turn()` on the owning thread.
    - `Io.turn()` never blocks. It runs runnable fibers up to a budget, and calls `host.wake()` if any remain.
    - The runtime's operating-system wait (descriptors and timers) runs on a runtime helper thread, which calls
      `host.wake()` when a descriptor is ready, a timer is due, or `byn_sched_wake` is posted. Nobody polls.
24. Under `Io.Hosted`, and whenever a registration is live, the every-fiber-parked panic of §13.1 does not fire.
    Rules 23 and 24 are built on POSIX in 0.5.8 and on Windows in 0.6.0 (Q1403): `IHost` is the built-in
    `interface IHost { void wake() }`, the host is an `Owned<dyn IHost>` moved into the runtime and dropped at the
    block's exit, `Io.turn()` runs at most 64 fibers, and `Io.turn()` outside an `Io.Hosted` block panics; the choices
    rule 23 leaves open are Q1402.

Limits stated in the spec: a C API with no user-data argument takes only stateless functions (rule 4); a foreign-thread
API that reports teardown only by destroy-notify cannot be bound (rule 3); a handler cannot be read from safe code
except through what it sends (rule 22).

> Round 2 §10: manifest fields use `:`.

> Round 3 §2, §5, §6: extern declarations are type-first like C signatures and every other declaration (revised 2026-10-22), and attributes use `@` like everywhere else. Codes: BYN1821, BYN1823.

> Question 120 (decided 2026-10-24): postfix `T*` reads like the C signature it mirrors in a type-first declaration; `readonly` already means "no writes through this" elsewhere, so it spells C's `const`. Codes: BYN1833 (revision 0001).

> Revision 0002 item 20: a pointer outside `extern` would let unchecked memory into safe code, so the C boundary is the only place one is written. Codes: BYN1113.

> Round 3 §27: wide strings replace `toUtf16()` with one FFI form beside `cstr`, so UTF-16 interop needs no conversion member. Codes: BYN2801.

---

## 19. Packages, editions and builds

### 19.1 Modules
A directory is a module (`src/orders/` → `app.orders`). `import app.orders` / `import app.users as u`. No circular imports. An import names a module, never a single declaration.

A dependency's modules are imported under its package prefix (§19.2): `import lawh.kit.ui` reads `src/kit/ui/` of
the package `local/lawh`.

**Bare imported types.** A plain `import <mod>` makes every `public` type declared in `<mod>` itself usable by its bare name in the importing file; functions and constants keep the prefix, and `<mod>.T` is always legal.

```bayan
import std.regex
import std.encoding

let date = Regex.parse("(\\d{4})-(\\d{2})-(\\d{2})") catch return
let s = Base64.encode("Salam".bytes)
let r = regex.Regex.parse(p) catch return      // the qualified form, always allowed
```

- **Lookup order** for a bare type name; the first step that finds it wins:

  ```
  1. type parameters in scope      (T in List<T>)
  2. the file's own module         (every file in its directory)
  3. core                          (List, Duration, Utf8, Hex, …)
  4. types of plain imports        (import std.regex → Regex)
  ```

  So an import, or a dependency update, never changes what a name from steps 1–3 means.
- **Your module wins over `core`.** A declaration in your own module with a `core` name (`Symbol`, `StrBuf`, `Duration`, `Seconds`, …) is the meaning of that name inside the module, and every such declaration draws the warning BYN2912 at the declaration. Literals (a `"…"` text where a `Symbol` is expected, a unit suffix such as `5s`) and compiler lowering bind to the `core` types directly, so they are unaffected; `core.<Name>` (`core.Symbol`, `core.Duration`, `core.Symbol.intern(...)`) is legal in source to name the `core` type explicitly even when shadowed (Q1313). An imported type never shadows `core`. (revised 2026-12-30)
- **Same-module shadow of an import.** A type declared in your own module with the name of a bare imported type hides it, in every file of the module; the declaration draws a warning (BYN2913) naming the import. `regex.Regex` still reaches the imported type. (revision 0028)
- **Collision.** A bare name that two plain imports both export is an error (BYN2012) only where it is used; the message lists each qualified spelling (`regex.Regex`, `text.Regex`) and the fix is to write one. An unused clash is not an error. Neither the compiler nor `bayan format` chooses between them.
- **`as` opts out.** `import std.http as h` makes nothing bare: its types are written `h.Request`.
- **Own types only.** A type the imported module itself imports from elsewhere does not come in; a type that is not `public` does not either.
- A bare use counts as a use of its import.
- The lint `imports.qualified` (BYN1941, off by default, §19.2 `lints`) reports a bare imported type with a fix to the qualified spelling, for projects that want every name's module visible without an editor; `bayan fix` applies it only in a package that turns the lint on.

### 19.2 Manifest
`package.byn` is **data only** (no calls, no `comptime`), type-checked against `Package`:

```csharp
Package {
    name: "example/tally",
    version: "0.1.0",
    edition: 2027,
    kind: .app,
    codes: "TLY",
    capabilities: [.fs],
    deps: [Dep { name: "local/lawh", path: "../lawh", rev: "v0.4.0" }],
    test: Tests { lines: 100, branches: 100, errorPaths: 100, mutation: 75, nightly: [.fuzz] },
    style: Style {
        indent: 4,
        width: 120,
        align: .runs,                // or .none
        trailingCommas: .multiline,  // or .never
        booleans: .symbols,          // or .words: `and or not`
        primitives: .sized,          // or .csharp: `int`, `long`, `byte`, …
        lints: [
            "guards.postfix": .warning,
            "functions.length": .none,
        ],
    },
    grammar: Grammar {
        verbs: ["upsert", "reindex"],
        nouns: ["sku", "kyc"],
        adjectives: ["idempotent"],
        forms: ["upsert": "upserted"],
    },
    memoryLimit: "16G",
}
```

`memoryLimit` (plan 036) is the process ceiling of §9.9 baked into the program: a size in the `BAYAN_MAX_MEMORY` syntax (`"512M"`, `"16G"`, `"0"` for none). It is a string; another value, or a malformed or overflowing size, is BYN0106. A library (`kind: .lib`) never sets it (BYN0107). `BAYAN_MAX_MEMORY` and `Memory.setLimit` override it.

`bundle: Bundle { id: "org.example.tally" }` (Q1433) is the identifier of the macOS app `bayan bundle` makes (§21.4): ASCII letters, digits and `-` in parts joined by `.`. Another value is BYN0105.

`capabilities` is an upper bound on the effects of every function in the package (§14). `Tests` holds the CI gates (§20): `lines` and `branches` (minimum percentages), `errorPaths`, `mutation`, `nightly`, and `summary` (bool, default `true`; `false` turns off the default coverage summary). `diffCoverage` is accepted and not enforced yet. A run below a minimum fails and names what is missing. `style` holds the project's formatting choices (defaults in `docs/bayan-style.md`); `bayan format` reads it. Layout is never compiler-enforced; idiom lints are diagnostics, `.suggestion` by default, with severity set per lint in `lints`. Grammar rules (§5) cannot be configured here. The `style` knobs are a closed set: `indent` (spaces per level, default 4), `width` (the column lists and chains wrap at, default 120), `align` (`.runs` aligns name columns, `=>` and trailing comments within a run; `.none` aligns nothing; default `.runs`), `trailingCommas` (`.multiline` puts a comma after the last item of a wrapped argument list or literal; `.never` drops it; default `.multiline`; a wrapped parameter list never takes one, the grammar has none), `booleans`, `primitives` and `lints`. An old knob (`braces`, `maxLine`, a bool `trailingCommas`) is a manifest error that names its replacement; `{` always ends its line and has no knob. `lints` maps a lint name to `.none`, `.suggestion`, `.warning` or `.error`: `guards.postfix` (BYN1911), `lambdas.it` (BYN1931), `conditions.named` (BYN1921), `nesting.depth` (BYN1912), `functions.length` (BYN1913, off by default, fixed bound of 60 lines), `sections.banner` (BYN1901), `conditions.patterns` (BYN1922), `literals.empty` (BYN1932) `optionals.bind` (BYN1923), `imports.qualified` (BYN1941, off by default, §19.1) `particles.through` (BYN5931, off by default until the existing call sites are renamed, §10) and `params.resultStruct` (BYN2931, off by default, §10); the rest default to `.suggestion`. `grammar` is the project dictionary (§5.2): domain words the checker does not know, as `verbs`, `nouns`, `adjectives` and `collectives` (nouns for a group that read as singular, such as `ledger`), with irregular derived spellings in `forms` (read by the word's class: the `-ed` spelling for a verb, the plural for a noun); a word may be in more than one list only as verb plus noun, any other overlap is a manifest error (BYN0105); it is merged with the built-in word list and adds words, never exemptions. The `bayan new` templates use the same `:` syntax. `bayan format` lays code out by these knobs, rewrites input forms and applies the BYN1902 fix; `bayan fix` applies the style-lint fixes.

**Path dependencies** (partial in 0.6: only `path` sources). `deps` lists the packages this one imports from, each a
`Dep { name: …, path: …, rev: … }`, at most one `Dep` per `name`.

- `name` is the dependency's package name (`local/lawh`). The directory `path` names must hold a `package.byn`
  whose `name` is the same and whose `kind` is `.lib`; an `.app` cannot be a dependency.
- `path` is relative, with `/` separators, and resolved against the directory that holds this `package.byn`, never a
  working directory (Bayan has none).
- `rev` (optional) is a tag or a full commit sha (40 or 64 hex digits). The build checks that the dependency's
  checkout is at it (below). Without `rev`, the build uses the directory as it is.
- The field name `as` is reserved for a later prefix alias; a `Dep` with `as` is an error.

**Import prefix.** A dependency's modules are imported under its *prefix*: the part of its `name` after `/`, in
camelCase, which is also the dependency's own entry module name (`local/lawh` → `lawh`, `acme/date-time` → `dateTime`).
`import lawh.kit.ui` reads `src/kit/ui/` of the dependency; the segments after the prefix are the dependency's own
spelling, so inside Lawh the same module is `import kit.ui`. An import of the prefix alone (`import lawh`) names no
module and is an error; the dependency's entry module is `lawh.lawh`. A package's own `src/` keeps its short root
names. Every module under a dependency's `src/` can be imported; `public` is the only barrier.

A prefix must not be `std`, `core` or `kit` (the library tiers), must differ from every other dependency's prefix in
the same `deps`, and must not be a top-level directory of the package's own `src/` (for a script, also of the
directory beside it). Each of these is an error at the `Dep`, so no first segment has two meanings and an update
never changes what an import means (§19.1). Two packages with one short name (`acme/ui`, `local/ui`) cannot both be
dependencies.

**Resolution.** The first segment of an import resolves in this order: `std`; a dependency prefix of the importing
file's package; a module directory of that package. A dependency's files resolve their imports under its own `src/`
and its own `deps`, never the importer's; they are checked against their own `edition` (§19.4) and their own
`capabilities`, bounded by the importer's (§14). A dependency whose `edition` this toolchain does not support is an
error at the `Dep`, as it is for the package itself. Its `tests/`, `*.test.byn` files and `test` blocks are never
compiled.

**Transitive dependencies.** Dependencies are not re-exported: a package imports only the prefixes in its own `deps`.
When two packages in one build depend on one `name`, both must reach the same directory (compared after symlinks
are resolved), and it is compiled once; two directories for one `name` is an error naming both. Their `rev`s must
resolve to the same commit; two that do not are an error naming both manifests, reported before either checkout is
compared with its `rev`. A cycle of packages (`local/a` → `local/b` → `local/a`, or a package that lists itself) is an
error naming the chain. An import cycle that runs through a dependency stays BYN2043.

**Overriding a path.** Three sources can replace the `path` of every `Dep` with a given `name` in the build,
transitive ones included. From strongest to weakest:

1. `--dep <name>=<path>`, repeatable, on `build`, `run`, `check`, `test` and `dist`. The path must be absolute. A
   `--dep` naming a package the build does not reach is an error.
2. The environment variable `BAYAN_DEPS`: entries `<name>=<path>` separated by `;`. Each entry is split at its first
   `=`; the path must be absolute and must not contain `;`. An entry that matches nothing is ignored, so one variable
   can serve several projects.
3. The local file `package.local.byn` beside the `package.byn` of the package being built (only that one, never a
   dependency's). It is data checked against `LocalPackage`, with one field, a map from package name to path:
   `LocalPackage { deps: ["local/lawh": "../../lawh"] }`. A path is absolute, or relative with `/` separators to the
   directory holding `package.local.byn`. An entry that matches nothing is ignored. The file must be ignored by git:
   inside a git work tree, a `package.local.byn` that git does not ignore is an error, so it is never committed.

Then `package.byn`. `build`, `run`, `check`, `test` and the language server read all three (the language server reads
`BAYAN_DEPS` from its own environment, which an editor started from a desktop launcher may not pass on; the local
file covers that case). An override changes only where the package is read: its `name`, `kind` and the `rev` of every
`Dep` that names it are checked as before. `dist` takes `--dep` and `BAYAN_DEPS`, and refuses to build when
`package.local.byn` overrides any dependency of the build.

**Checking `rev`.** For each `Dep` with a `rev`, the driver runs git in the dependency's directory:
`git rev-parse --verify --quiet <rev>^{commit}` for a full sha, `git rev-parse --verify --quiet refs/tags/<rev>^{commit}`
otherwise (so a branch name never matches), then `git rev-parse HEAD`, then
`git status --porcelain --ignored -- package.byn src`, and `git ls-files -v -- package.byn src`. The check passes only
when both commits are equal, the status prints nothing, and every listed entry is tagged `H`: a change to `package.byn`
or under `src/`, an untracked file there, or a file git ignores under `src/` fails it, because each would be compiled or
read without being part of `rev`. An entry tagged `h` (`update-index --assume-unchanged`) or `S` (`--skip-worktree`)
fails it too, since git would report an edit there as no change. Changes elsewhere in the dependency's checkout (demos,
`tests/`, scratch files) do not.

Links: git tracks a symbolic link, not its target, so a link at `package.byn` or anywhere under `src/` fails the check
even when `git status` is clean, and so does a link that resolves inside the repository.

Isolation: every git call runs with `--no-replace-objects` (a `refs/replace/*` ref never swaps an object git reads), with
the `GIT_DIR`, `GIT_WORK_TREE`, `GIT_INDEX_FILE`, `GIT_OBJECT_DIRECTORY`, `GIT_COMMON_DIR` and `GIT_NAMESPACE` variables
removed from its environment, and with `core.fsmonitor=false`. `git status` runs no filter: each `filter.<name>` key the
dependency's config names has its `clean`, `smudge` and `process` set to an empty command and `required` to `false`
(reading the config runs nothing). Without git on `PATH`, or outside a git work tree, a `Dep` with `rev` fails. The check
runs on every build, before the build cache is consulted.

The commit a `rev` resolves to is part of the build key, and `build`, `test` and `dist` print it, one line per pinned
dependency on stderr (`run` prints it only when the build cache misses, so a cached program's output is unchanged).
A tag can be moved or re-created locally, so only a full sha is an exact pin; the printed and keyed commit shows what
a tag resolved to.

A failed `rev` check stops `build`, `run`, `test` and `dist`. For `check` and the language server it is an error at
the `Dep`, and the compile continues with the dependency's directory as it is, so the rest of the package's
diagnostics still appear.

**Working on both packages.** `--dep-unpinned <name>` (repeatable, on `build`, `run`, `check` and `test`) and the
environment variable `BAYAN_DEPS_UNPINNED` (names separated by `;`) skip the `rev` check for those dependencies,
after their path is overridden or not. Each build prints one warning per skipped dependency on stderr. A name that
matches no `Dep` with a `rev` is an error for the flag and ignored for the variable. `dist` refuses to build while
either names a dependency of the build. The `rev` in `package.byn` stays as written, so a live edit never needs the
pin removed.

**Scripts.** A file compiled outside a project (`bayan run demo/x.byn`) uses the nearest `package.byn` at or above its
directory, if any. The walk stops after the first directory that holds a `.git` entry (the repository root, a
worktree's root included) or at the filesystem root; every other search for the project file above a directory (`bayan format`, `bayan fix`, the `imports.qualified` setting of a single-file `check`) stops the same way, so a `package.byn` above a repository is never found from inside it. Its imports resolve `std`, then that package's dependency
prefixes, then the script's own directory, then that package's `src/`. A top-level directory beside the script with
the name of a `src/` module is an error unless both are the same directory (a symlink to it). Errors in that
`package.byn` are reported and stop the compile, as for a project. The script is not bounded by that package's
`capabilities`, as before; the package's own functions are still checked against its list.

**Lockfile.** None in this release; `rev` is the pin. The lockfile's name and format come with registry dependencies
(§19.3).

> Round 2 §10, §18: `package.byn` is a Bayan struct literal, so it uses `:` like every literal; style is per-project data. Codes: BYN0801.

> Round 3 §8, §13, §28: both boolean spellings and both primitive spellings are canonical; `style.booleans` and `style.primitives` pick one per project and `bayan format` rewrites the other; capabilities bound effects instead of standing beside them. Codes: BYN6004.

> Round 3 §12, O15: domain words are declared once per project rather than suppressed member by member. Codes: BYN5921.

> Revision 0020 items 3, 5: the 2026-11-04 style standard (`docs/bayan-style-proposal.md` §4.2, §5, review rows C8, C9) replaces `braces`, the 100-column line knob and `trailingCommas: true`; revision 0002 item 26 adds `adjectives`. Codes: none.

The registry publishes JSON metadata, and `bayan pkg export --json` exists, so outside tools never parse Bayan.

### 19.3 Dependencies and supply chain
- Minimal version selection (Go). Lockfile with content hashes. Path dependencies (§19.2) take no part in version
  selection and write no lockfile; `rev` pins them.
- An update that adds a public type can make a bare type name ambiguous (§19.1). The update command rewrites each such use to the module it resolved to before the update, so unchanged code keeps building and the rewrite shows in the diff.
- Verified namespaces (domain or handle). Private registries scoped by namespace.
- **Isnād:** each version carries a signed provenance chain (author → source commit → reproducible build → registry), graded by strength.
- **No install scripts.** `build.byn` is sandboxed: declared tools and paths only, no network.
- `bayan audit`: advisories, plus every `unsafe` block, `extern` declaration and C source per dependency, and every `because` bypass (§4.4) with its reason.

### 19.4 Editions and stability
`edition: 2027`. Editions change syntax and lints, never the ABI; packages on different editions link together. `core` follows the Fundamento rule: once released it only grows. Unproven APIs live in `std.experimental`. Adding or narrowing an `expects` or `requires` on a released public function or type is a breaking change: `core` never does it, and other packages do it only in a new major version. Loosening one is not breaking. (rev 0022)

> Round 2 §10: manifest fields use `:`.

### 19.5 Build modes and reproducibility
`debug`, `safe`, `fast`, `small` (partial in 0.6: `small` is not built). Builds are reproducible: no timestamps, stripped paths, deterministic comptime and generators; CI verifies by building twice.

---

## 20. Testing

```csharp
test "parse rejects missing @" { assert Email.parse("x.y") is .invalid }

@cases("a@b.co", "x.y@z.io")
test "parse accepts valid" (string s) { assert Email.tryParse(s) is not null }

@cases((0, false), (1, true), (100, true), (101, false))
test "quantity bounds" (i32 input, bool valid) { … }

@cases(discountCases)                      // from a const list (xUnit MemberData)
test "discount" (Money total, i32 percent, Money expected) { … }

@pairwise
test "parses across currencies" (Currency c, bool negative, bool fractional) { … }

bench "parse ledger" { measure Ledger.read(sample) }
property "balances sum to zero" (Span<Expense> xs) { … }

@nightly
fuzz "reader never crashes" (string text) { let _ = Ledger.read(text) catch return }

model test "cart behaves like a list" {
    real = …
    model = …
    ops = [Cart.addOp, …]
    check …
}
```

- **`assert expr`** is a statement (no parentheses). A failure prints **power-assert** output: the value of every sub-expression.
  ```
  ✗ cart total after two adds                    cart.byn:31
    assert cart.subtotal == { cents: 750 }
           │    │        │
           │    │        false
           │    { cents: 500 }
           Cart { lines: [CartLine { sku: "A-1", qty: 2, … }], coupon: null }
  ```
- **A diff under a failed `==`:** when `assert a == b` fails, both sides have one type that is a string or a struct
  (lists and maps once they have `==`), and either side, printed on one line, spans more lines or is wider than 80
  columns, a diff follows the tree. Strings diff by line, structs one `field: value` per line, so one changed field is
  one `-`/`+` pair; unchanged lines are indented, three are kept around each change and the rest shown as `…`. The header
  names each side by its source text, or bare `left` / `right` when that is over 60 columns or spans lines. `\r`, tabs,
  `\`, other control characters and trailing spaces are escaped; two single-line sides get a caret under the first
  differing display column, or `first difference at column N` when right-to-left text is present. At most 40 diff lines
  are printed, then `… N more lines`. A side over 128 KiB is diffed on its first and last 64 KiB, with a note that the
  middle was omitted, or that the difference lies there when the ends agree. Other assertions are unchanged.
  ```
    assert render(order) == expected
    …
    diff (- left: render(order), + right: expected):
      Aisha
      2 × dates  4.00
    - 1 × laban 1.25
    + 1 × laban 1.50
    - Total 5.25
    + Total 5.50
  ```
- **`assert f() fails E.case`** checks that the call fails with that case; `assert f() fails E` accepts any case of `E`. When the call succeeds or fails with another case, the output is the power-assert tree of the call and what it returned or failed with. The call must be able to fail (BYN4304), and the pattern must match its error set (BYN4103).
- **`assertPanics(() -> void body)` and `assertPanics(() -> void body, with: string expected)`** (also spelled `Test.assertPanics`): runs `body`, catching any panic raised inside it (after running inner `defer panicking` handlers). Panics if `body` returns without panicking, or if `with:` is given and the panic message does not contain `expected`.
- **No fluent assertion API** in the standard library; plain expressions plus power output cover it.
- **`@cases(...)`** takes single values, tuples, or a const list. Each case is a separate test, reported with its values: `✗ quantity bounds (input: 101, valid: false)`. The value count must match the test's parameters, and every value must be a constant. (partial in 0.6: a const list holds single values and is declared in the test's own file, Q1329)
- **`@pairwise`** on a test whose parameters are all `bool`s or enums runs an all-pairs covering set of their values, the same set every run; each combination is a case, reported like a `@cases` case. Another parameter type is BYN0313; `@pairwise` with `@cases` is BYN0305 (Q1330).
- **`@nightly`** on a test block leaves it out of `bayan test`, which reports it skipped; `bayan test --nightly` runs it (Q1330). An `--only` selection that holds nothing but `@nightly` blocks, without `--nightly`, is an error (exit 2), not an empty run that passes.
- **Parallel test blocks:** `bayan test` runs up to `--jobs N` test blocks at once, each in its own worker process (default: the CPU count, at most 8; `--jobs 1` runs one at a time). A worker takes the next unrun block when it finishes one. The report lists results in source order, so it equals a serial run's report with the same outcomes, timings aside. On a terminal the progress line on stderr names every running block, cut to the terminal width. Interrupting the run ends every worker and every test child it started. Windows and `--mutate` run serially; an explicit `--jobs` above 1 there prints a warning.
- **`@serial because "…"`** on a test block makes it run alone: `bayan test` runs it after the parallel blocks, one at a time in source order. The `because` reason is optional, as on other attributes. `@serial`, `@pairwise` or `@nightly` anywhere but on a test block, or with arguments, is BYN0324.
- **`Test.tempDir()`** returns a scratch directory for the running block, `tmp/test-<runid>-<n>/` under the working directory, created empty by the block on its first call; outside a test block of a `bayan test` run it panics. No two blocks, in one run or in concurrent runs, get the same directory. A passing or pending block's directory is removed when the block ends; a failed or timed-out block's stays until the next `bayan test` in the package starts, which removes it once the run that made it has ended (that run no longer holds its lock on `tmp/test-<runid>.lock`). Where the lock does not hold (Windows, WSL drvfs), no other run's directory is removed. The run id reaches the block in `BAYAN_TEST_RUN_ID`, which `bayan test` sets over any caller's value and `Env.get` never returns.
- **`Test.skip(reason)`** ends the running `test` block at once, as skipped: no later statement of the block runs, and the block's `defer` bodies and drops run as on `return`. `bayan test` reports the block as skipped with `reason` (a line `skipped: <reason>` on its stderr; exit status 5 of the block's process), counts it in the summary line (`1 skipped`) and in the JSON summary's `skipped`, and neither fails nor passes it; the run's exit status is 0 when nothing failed. `reason` is a `string`. `Test.skip` has type `never` and is a statement of its own, directly in the body of a `test` block (also `property` and `fuzz`); in an expression, a `defer`, a closure or another function it is BYN0325. A skip from an unreached branch (`comptime if`, `@nightly`) is not this: those are not run at all. (Q1394)
- **Doctests:** fenced code in `///` comments is compiled and run by `bayan test`. `assert` lines are checked; a `// prints: …` comment is compared with the output. Each doctest is reported as `doc <declaration> #<n>` at the fence's `file:line`; a fence tagged other than bare or `bayan` (` ```text `) is skipped (Q1368).
- **Benchmarks:** `bench "name" { measure expr }` reports time per op, allocations per op and variance, with seeded randomness. `bench` and `measure` are contextual words (not in 0.6).
- **`property "name" (T a, …) { … }`** generates its cases from the parameter types' `requires` rules (§7.9), the same cases every run, and shrinks a failing case to the smallest one that fails; failures are shrunk into `testdata/`. The block reports the first failing case and the smallest, then fails with the smallest case's own output. A parameter type with no generator is BYN0314; `@cases` or `@pairwise` on a property is BYN0306. (partial in 0.6: parameters are integers, `bool` and `type distinct` integers whose `requires` rules are ranges of `it`; the smallest failing case is printed, not saved into `testdata/`, Q1373)
- **Laws** are opt-in, never imposed, and never feed the optimizer: the release binary is byte-identical with laws on or off. When on, laws generate property tests, and a violated law fails `bayan test` with a minimal counterexample.
- Tests live in the same file or in a sibling `x.test.byn` (same module, private access). Integration tests in `tests/` see only the public API. Release builds strip tests.
- Tests run with a **simulated context** by default (fixed clock, seeded randomness, `Io.Simulated`). `Io.Simulated` runs a test's fibers on a deterministic single-threaded scheduler with a virtual clock and refuses `Io.start` (§13.1); a test that needs a real child writes `provide io: Io.Evented(workers: 1) { … }` (not in 0.6). (rev 0027) The test runner provides `console` per test as a capture buffer: output is shown when the test fails, or always with `bayan test --verbose` (§14).
- **Derived law tests** run automatically (round trips, `tryX` consistency, equality/hash, ordering, idempotent `ensureX`, `Xed()` non-mutation, codec round trips, `Builder`, `Op`) plus **boundary tests from `requires`** and **differential tests of specializations against the general version**.
- A function without `uses alloc` is proven allocation-free at compile time (§14); `assertNoAlloc` checks at runtime.
- `bayan new test X` scaffolds one case per success and error variant; `todo(…)` reports **pending**, never passing.
- Coverage: lines, branches and **error paths**. An error path is a `fails` variant of a function that a test makes the function return, whether the function raises it with `fail` or passes it on through `try`; the detailed report names where it came from. `bayan test` prints a one-line coverage summary in Debug builds (package opt-out `summary: false`); `bayan test --coverage` prints the full report, a per-line listing and `bayan-quality.json`. A test killed on timeout leaves its coverage unknown, never uncovered. `--sanitize` runs show coverage only with `--coverage`. `bayan build` reports public functions no test reaches.
- Mutation testing compiles every mutant into one build (mutant schemata) and picks one per run: `bayan test --mutate`. Each mutant is killed, survived, timed out (counted as killed), not reached, or marked. The report names each surviving mutant's file, line, column, original and mutated text, suggests the missing case, and gives build time, mean and maximum time per mutant, and per-mutant time as a share of the build. `bayan test --mutate --json` prints one structured JSON report (`summary`, `surviving`, `warnings`) to stdout and (inside a package) writes `out/test/results.json` alongside `out/test/bayan-quality.json`, preserving non-zero exit codes on threshold misses. `bayan mutate --binary <exe> --sites <map> -- <cmd>` runs an outside command per mutant against a prebuilt mutant binary. A mutation that would not type-check is never emitted; the report counts these as not emitted. Only the project's own code is mutated: std modules and dependency packages (§19.2) have no sites. Before type-checking the mutants `bayan test --mutate` prints `mutate: N sites in M files` on stderr, then `mutate: type-checking mutant k/N` about every 5% of the sites (at least every 50). The operators:

  | Operator | Changes |
  |---|---|
  | `boundary` | `<` ↔ `<=`, `>` ↔ `>=` |
  | `relational` | `==` ↔ `!=`, `<` ↔ `>=`, `>` ↔ `<=` |
  | `logical` | `&&` ↔ `\|\|` |
  | `condition` | the condition of `if`, `unless`, `while`, do-while, a switch guard, `stmt if c` → its negation |
  | `bool` | `true` ↔ `false` |
  | `arithmetic` | `+` ↔ `-`, `*` ↔ `/`, `%` → `*` |
  | `literal` | an integer literal `n` → `n + 1`, `n - 1` |
  | `negation` | unary `-x` → `x` |
  | `statement` | a call with no result, an assignment or a compound assignment is removed |
  | `emptyReturn` | `return x` → the type's empty value, where the type has one |
  | `variant` | `fail E.a` → another variant of `E` with the same payload |

  Each change is one mutant; an operator that does not apply to the operand types is not emitted.
- `@unobservable because "…"` on a statement marks that statement's mutants as ones no test can observe; an operator argument narrows it to one operator. Marked mutants still run: a marked mutant a test kills, or a mark with no mutant in its statement, is a warning in the report. The reason is required (BYN8003).

  ```csharp
  i32 clamp(i32 x, from i32 lo, through i32 hi)
      expects lo <= hi {
      @unobservable(boundary) because "x == hi returns hi either way"
      return hi if x >= hi
      return lo if x <= lo
      return x
  }
  ```
- **`fuzz "name" (string s) { … }`** runs generated inputs, the same every run; each input is saved before it runs, in a child of the test program, so a crash is reported with its input, and a failing input is minimized. Another parameter list is BYN0315; `@cases` or `@pairwise` on it is BYN0306. Fuzz findings are minimized into `testdata/fuzz/<test>/` and require a name and a reason to be committed (partial in 0.6: the first failing and the smallest input are kept in the block's `Test.tempDir()` directory and printed, not saved into `testdata/fuzz/<test>/`, and no saved corpus is run, Q1374). (not in 0.6: `model test` declarations)
- `bayan test --explore` enumerates interleavings for small concurrent tests; `--sanitize` builds with ASan/UBSan.
- `snapshot(x)` with `bayan test --update`. `Io.Recording` / `Io.Replay` capture and replay traffic (untrusted fields redacted).
- CI gates live in `package.byn` (§19.2); diff coverage is preferred over global coverage.

> Round 2 §16, carried over (laws): `assert` is a statement with power output instead of an assertion API; `[Cases]` (now `@cases`, round 3 §4) scales to tables; `requires` drives boundary and property tests. Codes: BYN0303, BYN0304, BYN0323.

> Sūq review A6: asserting a failure took five lines (`catch` then `panic`); `fails` is the word the signature already uses. Codes: BYN4103, BYN4304.

> Round 3 §6, §14: test attributes use `@` (`@cases`, `@pairwise`, `@nightly`); allocation freedom comes from the absence of `uses alloc`. Codes: BYN1823, BYN6801.

---

## 21. Diagnostics and tooling

### 21.1 Diagnostics
Every diagnostic states **what**, **where**, **why** and a **fix** (machine-applicable when possible), with a code (`BYN####` for the compiler, a registered prefix for packages) and `bayan explain CODE` (offline). Diagnostics are snapshot-tested and come from message tables (localizable later).

**Reading a code** (revision 0038). A code is `BYN` and four digits, and you read it from left to right, like an HTTP status code. Each digit narrows down what
went wrong:

| Digit | In `BYN2041` | Tells you |
|---|---|---|
| first | **2** | the kind of mistake: what a thing is |
| second | 2**0** | the topic: looking up a name |
| third | 20**4** | the group: modules |
| fourth | 204**1** | the error: there is no such module |

**The first digit is the kind of mistake.**

| Codes | Kind of mistake | For example |
|---|---|---|
| `BYN0xxx` | Your project: the manifest, dependencies, the entry point, tests, targets | `BYN0401`, a dependency's directory is not there |
| `BYN1xxx` | The text does not parse | `BYN1300`, an expression was expected |
| `BYN2xxx` | What a thing is: a name or a type does not fit | `BYN2300`, the types do not match |
| `BYN3xxx` | What happens to a value: it is set, changed, moved or borrowed | `BYN3100`, assigning to something that cannot change |
| `BYN4xxx` | Which way control goes, and failure | `BYN4100`, a `switch` misses a case |
| `BYN5xxx` | A name breaks Bayān's grammar | `BYN5101`, a word is not one of the particles |
| `BYN6xxx` | What a function may do, and work that runs at once | `BYN6004`, an effect is not declared |
| `BYN7xxx` | A state or a contract is broken | `BYN7104`, a `requires` is not met |
| `BYN8xxx` | The boundary: outside data, secrets, safety bypasses, C | `BYN8413`, a `bitcast` between different sizes |
| `BYN9xxx` | Not your code: the compiler, the target, or a limit of this version | `BYN9200`, not supported yet |

**The second digit is the topic.** Two topics mean the same under every kind of mistake except 9:

- **8, an old or foreign spelling:** you wrote something from another language or an older Bayān, and there is one Bayān way to
  write it. `BYN1801` is a semicolon at the end of a line.
- **9, a lint:** the program is valid, and the compiler suggests something better. `BYN19xx` is about style, `BYN59xx` about names.

**The third digit is the group:** one construct or one rule. Codes that share their first three digits are about the same thing.

**The fourth digit is the error.** Three values mean the same in every group that has them, outside lints and spellings:

- **0**, the general error of the group: `BYN2300`, the types do not match.
- **1**, there is no such thing: `BYN2001` no such name, `BYN2011` no such type, `BYN2021` no such member, `BYN2041` no such module.
- **2**, there are two of them, or they conflict: `BYN2002`, a name declared twice.

The digits from 3 to 9 only tell the errors of a group apart.

**When an error could sit in two places, the construct wins.** A borrow held across a `yield` is listed with generators, not
with borrows.

A number is never reused or given another meaning. All codes were renumbered once, in 0.5.9; to look up a number from
before that, `bayan explain` gives the new one. The groups are listed in `docs/DIAGNOSTICS.md`.

### 21.2 CLI

| Command | Purpose |
|---|---|
| `bayan new X`, `bayan init` | Create an app (`--lib` library, `--script` script) in a new or existing directory (§21.4) |
| `bayan check` | Report a program's diagnostics (`--allow-holes` exits 0 when BYN2365 typed holes are the only errors; `--count-lint <name>` prints how often a style lint fires, whatever its severity) |
| `bayan run` | Build and run a program or script |
| `bayan build` | Build (`--mode debug\|safe\|fast`, `small` (not in 0.6), `--target`, `--cpu baseline\|native`). `--cpu` (also on `run`, `test` and `dist`) picks the CPU the C compiler builds for: `baseline` (the default) runs on any CPU of the target's architecture, `native` is tuned for the build machine (with `zig cc`; other C compilers get no `-mcpu` flag) and is an error with a `--target` other than the host. It is part of the build cache key. `--link-object <file>` (repeatable, since 0.5.9) links an object file or static library, by content part of the build cache key (§18) |
| `bayan test` | Tests (`--json`, `--changed [--base <ref>]` (`--since <ref>` is the same as `--base <ref>`), `--jobs N` (default: the CPU count, at most 8, for test blocks; 4 for a directory of golden cases; serial on Windows and with `--mutate`, §20), `--tier`, `--mutate` (`--json`: structured JSON mutation report + `out/test/results.json`; `--no-cache`: do not reuse cached mutant results), `--explore`, `--sanitize`, `--update`, `--triage`; `--tier`, `--explore`, `--sanitize`, `--update` and `--triage` not in 0.5) |
| `bayan dist` | Release builds into `dist/<version>/` (`--target t\|all`, `--mode`, `--cpu`, `--force`, `--allow-dirty`; §21.4) |
| `bayan bundle --dev [<dir>]` | A macOS app for testing, signed ad hoc, from the package in `<dir>` (`--id <identifier>`, and `--mode`, `--cpu`, `--link-object`, `--dep`, `--dep-unpinned` as for `build`; §21.4). Without `--dev` it is a usage error: release bundles are not built yet |
| `bayan clean` | Remove `out/` (`--dist` also `dist/`, `--cache` the build cache) |
| `bayan cache stats` | Location, entries and size of the shared build cache (§21.4) |
| `bayan cc [--target t] [--mode m] [--cpu c] [--] <args>…` | Run the C compiler `bayan build` uses (`BAYAN_CC`, else `zig cc`, else `cc`, `clang` or `gcc` on `PATH`) for C or Objective-C glue, with the build's target flags (`-target <triple>` for another target, `-mcpu=baseline` for the host with `zig cc`) and the build's C dialect flags (`-std=c11 -fwrapv -ffp-contract=off`; no `-w`, no optimization flag) or, with `--mode`, all the build's C flags for that mode (Q1408); every other argument goes to the compiler in order, all of them after `--`. Passes the compiler's output and exit code through; `--cpu baseline\|native` is `bayan build`'s. `zig cc` keeps its cache where the build's does (`zig` under the Bayan cache, unless `ZIG_GLOBAL_CACHE_DIR` is set). An unknown target, mode or CPU exits 2; when no C compiler can build for the target, `bayan cc` and `bayan build` both report BYN9106 and exit 4. Since 0.5.8 (spec 034 phase A; `--cpu`, the shared cache and BYN9106 since 0.5.9); a bundled toolchain is later |
| `bayan doctor` | Check the compiler, host target, C compiler, `zig`, git and cache; every failure prints a fix; exits 4 on any failure |
| `bayan --version` | Compiler version; the commit it was built from is not in 0.5 |
| `bayan format [--check] <path>` | Lay out the `.byn` files of a file or directory by `style` in `package.byn` (§19.2) and rewrite input forms (§21.5). `--check` writes nothing, prints each file that would change and exits 1 if any would. `--prose`, `--from-prose`, `--check-prose` are prose translation (§22) (not in 0.6) |
| `bayan fix [<path>…]` | Apply the machine fix of every style lint (BYN1901, BYN1911–BYN1932), whatever its severity in `lints` (§19.2), and of `imports.qualified` (BYN1941) when the package turns it on, to the `.byn` files or directories named (default `.`); repeats until nothing changes (at most 10 passes), rewrites only changed files and prints each one's fix count. It does not format. A missing path exits 2 |
| `bayan deps [--dep <name>=<path>] [<path>]` | Print each dependency of the package `<path>` is in (default: the current directory), transitive ones included, once, as a `name path rev` line (`-` without a rev), for setup scripts. A dependency whose directory is not there yet is listed and not followed |
| `bayan lint`, `bayan doc`, `bayan repl`, `bayan lsp` | (not in 0.6) |
| `bayan pkg` | Packages (`add`, `audit`, `export --json`) (not in 0.6) |
| `bayan expand X` | Show every derived member and the derived effects of each function (not in 0.6) |
| `bayan features --used` | Report the language features a build used (feeds the reference-app coverage matrix) |
| `bayan audit` | List every `because` bypass, `unsafe` block, `extern` declaration and C source, with reasons (§19.3) |
| `bayan explain CODE` | Long explanation of a diagnostic |
| `bayan migrate` | Rename casing, upgrade editions, apply same-shape `@deprecated(by:)` (not in 0.6) |
| `bayan new test X` | Test scaffolds (not in 0.6) |

Every command takes `--color auto|always|never` (before any `--`). `auto` colors output that goes to a terminal, unless `NO_COLOR` is set (not in 0.6: `auto` currently means no colour unless `BAYAN_TERMINAL` is set; there is no terminal detection yet). `bayan test --changed` runs only the tests of modules with a file that differs from `HEAD` (or `--base <ref>`, which implies `--changed`), untracked files included; a changed `package.byn` runs everything. It uses git read-only.

`bayan fmt` is not a command; its message names `bayan format` (HANDOFF §29).

`check`, `build`, `run` and `test` take `--diagnostics json`: each diagnostic goes to stderr as one JSON object per line, with `code`, `severity`, `file`, `span` (byte offsets `start`/`end` plus one-based `line`/`column`/`endLine`/`endColumn` counted in Unicode scalars), `message`, `label`, `help` and `fixes` (each a `span` and a `replacement`). `file` and `span` are null for diagnostics without a location. When present, `mismatch` adds a structured comparison (`kind` in `type|state|effects|error-set|label`, with `expected`/`actual` and, for `effects` and `error-set`, `extra`/`missing` arrays) and `related` adds up to 16 secondary locations (`file`, `span`, `message`, optional `role` in `origin|use|ends|moved|call|declaration|limit`, and optional `step`). On BYN2365 typed holes only, `hole` adds `expected` (`type`, `state`, `role`), `uses` (`allowed`, `declared`), `fails` (`allowed`, `declared`), `scope` (up to 64 visible locals/parameters, nearest first, with `name`, `type`, `state`, `binding`), and `fits` (reserved, empty). `mismatch`, `related` and `hole` are additive and omitted when empty.

Exit codes, documented in `bayan --help`:

| Code | Meaning |
|---|---|
| `0` | Success |
| `1` | Compile errors |
| `2` | Usage errors (unknown command or option, missing input path) |
| `3` | Test failures, or a coverage or mutation score below its manifest minimum (`bayan test --coverage`, `--mutate`) |
| `4` | Toolchain problems (no C compiler, unwritable cache, C compiler failure) |

`bayan run` uses the CLI's codes until the program starts (1 for compile errors, 4 for toolchain problems), then passes the program's own exit code through unchanged, as `cargo run` and `go run` do. It therefore cannot tell a build failure from a program that exits 1; anything that needs the distinction runs `bayan build` first or reads `--diagnostics json`.

The language server runs inside the compiler process (not in 0.6: `bayan-lsp` is a separate executable). Display-only views (inferred types, inferred error sets and effects, expanded derived members) are **language-server inlay hints**, never a stored form. `dbg(expr)` prints the expression text and value and is an error in release builds.

> Round 2 §15, §18: there are no terse/explicit formatter modes; `--explicit` and `--terse` are removed and their views are inlay hints.

> Revision 0002 item 17: `bayan expand` is deferred until after v0.1, so the text that relies on it says it will show derived members and effects; language-server inlay hints cover them meanwhile. Codes: none.

### 21.3 Performance targets
Incremental rebuild under 100 ms on a reference project; cold-build budget tracked in CI.

**Runtime.** Bayan targets Rust and Zig speed, and the safe default stays on the fast path. Checks (bounds, overflow, `expects`) stay in every build mode (§0) and are emitted in a form the C compiler optimizes: a compare and a branch to a shared `noreturn`, cold trap function per check kind, and overflow through `__builtin_add_overflow` and its family (v0.0.1). Generics are monomorphized (§11). Typestate, effects, capabilities, units, `rest` spans, `Event.raise` and derivations cost nothing at run time. After v0.0.1: range analysis that proves an index in bounds and hoists the check out of a loop, zipped iteration (`for (p, w) in zip(pixels, weights)`) as the idiom that needs no index checks, and Sūq benchmark budgets against Rust and Zig as well as the C# baseline.

> Round 3 §30: keeping checks in release builds is affordable only if they are cheap to emit and easy for the C compiler to remove; v0.0.1 implements only the emission form.

### 21.4 Projects, outputs and VCS

**Projects.** `bayan new <name>` creates an app: `package.byn`, `README.md`, `.gitignore` (`/out/`, `/dist/`, `/gen/`, `/package.local.byn`; `package.lock.byn` stays committed; not in 0.5: no lockfile is written), `.gitattributes` (LF; `*.byn linguist-language=C#`), `.editorconfig`, `src/app/main.byn`, `tests/app.test.byn`, `testdata/` and `docs/`. `--lib` puts the code in `src/<name>/<name>.byn` and tests in `tests/<name>.test.byn`; `--script` writes a single `<name>.byn` starting with `#!/usr/bin/env bayan` and no `#:io` line (§23), with no manifest and no git. `bayan init` does the same in an existing directory, adding only missing files and listing the ones it skipped; it refuses a directory that has a `package.byn`. `--ci github` adds `.github/workflows/bayan.yml`. A fresh project builds and passes its tests with no edits.

**Names.** A project directory is named in kebab-case (`my-app`) or camelCase (`myApp`). The package name is `local/<kebab-case>` until published; a library's module is the camelCase form, so it can be imported.

**Layout.** In a project, `src/` holds the modules (`src/orders/` is `import orders`), the entry module is `src/app/` for an app and `src/<name>/` for a library, and in test builds every `tests/*.test.byn` joins the entry module. Commands given no path use the current directory when it has a `package.byn`. A library has no program, so `bayan build` and `bayan run` on one are usage errors. A file starting with `#!` is a script and compiles alone, and `bayan <file>.byn` runs it.

**Outputs.** In a project, `bayan build`, `run` and `test` write to `out/<mode>/<target>/` (the binary, the test binary `<name>-test`, and the emitted C in `c/` for inspection), and `bayan test` writes `out/test/results.json`, the same JSON that `bayan test --json` prints. `out/` is disposable. `--target` takes `linux-x64`, `linux-arm64`, `macos-x64`, `macos-arm64`, `windows-x64`, `windows-arm64`, `wasm32` (not in 0.6: the runtime does not build for it, so `--target all` fails) or `host`; any target other than the host needs zig. `bayan dist` builds the targets in `dist.targets` (or `--target`, `all` for every one) into `dist/<version>/<target>/`, with `SHA256SUMS` (`sha256sum` format) and `BUILDINFO.json` (package, version, compiler, mode, targets, cpu, source commit and dirtiness, a hash of the inputs; no timestamps). A version directory is immutable: `bayan dist` refuses to rebuild one without `--force` and says to bump the version. It refuses a dirty git tree without `--allow-dirty`. With path dependencies, `dist` requires a `rev` on every `Dep` of the build, transitive ones included, and `BUILDINFO.json` records each dependency's `name`, `rev` and resolved commit beside the source commit. It refuses an unpinned dependency, an override from `package.local.byn`, and a `rev` check skipped by `--dep-unpinned` or `BAYAN_DEPS_UNPINNED`. `--allow-dirty` does not relax these. `dist/latest/` is a copy (not a symlink) of the highest semantic version present, plus a `VERSION` file. Libraries get distributions once FFI export exists; scripts have none. `bayan clean` removes `out/`, and `dist/` or the cache only when asked.

**Development app (Q1433).** `bayan bundle --dev` builds the package and writes `out/<mode>/<target>/<name>.app`, so a program can use what macOS gives only to bundles (notifications, the Dock, permissions). It needs macOS and a package with a program; on another host, on a library or without an identifier it is a usage error.

- `Contents/MacOS/<name>` is the executable. `Contents/Info.plist` holds `CFBundleIdentifier` (`--id`, else `bundle.id` of `package.byn`), `CFBundleExecutable` and `CFBundleName` (the package's name after `/`), `CFBundlePackageType` `APPL`, `CFBundleShortVersionString` (the package version), `CFBundleVersion` (its three numbers), `NSHighResolutionCapable`, and `BayanDevBundle`, which marks the app as made by this command.
- A `locales` directory beside `package.byn` is copied to `Contents/Resources/locales`, and `Contents/MacOS/locales` is a link to it, so the program finds it beside its executable. `codesign` refuses a text file under `Contents/MacOS` itself.
- The app is signed with `codesign -s - --force`. It is built under a hidden name in the same directory and renamed into place when it is complete, so a failure leaves the earlier app as it was. Only an app with the `BayanDevBundle` mark is replaced; anything else at that path, a link included, is refused.

**Cache.** Compiled programs live in one cache per machine, shared by every project, worktree and process: `$BAYAN_CACHE`, else `%LOCALAPPDATA%\bayan\cache` (Windows), `~/Library/Caches/bayan` (macOS), `$XDG_CACHE_HOME/bayan` or `~/.cache/bayan` (elsewhere). Keys hash the compiler version, mode, target, C compiler, flags and the emitted C, and the emitted C names files relative to the project root, so a second worktree or a moved project compiles nothing. An entry is built in a private directory and renamed into place with no lock; one whose executable no longer matches its recorded SHA-256 is rebuilt. `bayan run script.byn` remembers the program for the script's path, exact bytes, mode, `--package` root and compiler version and starts it directly next time; a script that imports a module of its own (not `std`) is compiled on every run, its C compile still coming from the cache. `out/` stays per worktree. `bayan cache stats` reports the location, entry count and size; `bayan clean --cache` empties it.

**Version control.** Bayan reads git and never writes history: `bayan new` and `bayan init` run `git init` only when git is installed, `--vcs none` isn't given, and the directory isn't already inside a work tree; they never commit, branch or configure.

### 21.5 Input forms
Input forms are alternate spellings that the editor and `bayan format` accept and rewrite, one way, into canonical syntax. The compiler rejects them in source with a machine-applicable fix. This is the only list.

| Input form | Canonical | Code |
|---|---|---|
| `User!EmailError f()`, `User!(A, B) f()` | `User f() fails EmailError`, `fails A, B` | BYN4802 |
| `for (let x in xs)`, `foreach (var x in xs)` | `for x in xs` | BYN1812 |
| `if (x) {`, `while (x) {`, `switch (x) {` | no parentheses (whole-condition parentheses kept when a brace is present) | BYN1811 |
| `if x return;`, `while x step();` | `if x { return; }` (a body is always a block) | BYN1205 |
| `x == null`, `x != null` | `x is null`, `x is not null` | BYN2804 |
| `{ cents = 250 }` | `{ cents: 250 }` | BYN1841 |
| `"Hello " + name` (strings) | `$"Hello {name}"` | BYN2805 |
| `errdefer stmt` | `defer failing stmt` | BYN4805 |
| `catch (e) switch { … }` | `catch switch { E e => … }` (fix only before `switch`; otherwise help text) | BYN4804 |
| `error set S = A \| B` | `union error S = A, B` | BYN4803 |
| `unless a && b { … }` | `if !(a && b) { … }` | BYN1215 |
| `unless x is null { … }` | `if x is not null { … }` | BYN1216 |
| `unless unlikely x { … }` | `if unlikely !x { … }`, or drop the word | BYN1217 |
| `delegate bool OrderFilter(Order o)` | `type OrderFilter = Order -> bool` (help text) | BYN1824 |
| `name = "…"` in `package.byn` | `name: "…"` | BYN0801 |
| `add`, `asString` | `append`, `finish` | BYN2801 |
| `toString()`, `ToString()` | `format()`, or `string(x)` / `$"{x}"` for a conversion | BYN2802 |
| Trailing `;`, `a; b` on one line | Newlines | BYN1801 |
| `else` at the start of a line | `} else` on one line | BYN1802 |
| `Grams w = 0g` (local binding in a function body) | `let Grams w = 0g` | BYN1821 |
| `f() -> i32` (return), `f(x: i32)` (param), `name: string` (field), `timeout(after: Duration)` (payload) | `i32 f()`, `f(i32 x)`, `string name`, `timeout(Duration after)` | BYN1821 |
| `unique struct`, `distinct type`, `error union`, `error enum`, `attribute struct`, `open enum` | `struct unique`, `type distinct`, `union error`, `struct attribute`, `enum open` | BYN1822 |
| `[Derive(Json)]` | `@derive(Json)` | BYN1823 |
| `/* … */` | `//` lines | BYN1804 |
| `char` | `rune` | BYN1831 |
| `requires value…` | `requires it…` | BYN7811 |
| `case _ except .x` | `case not .x` | BYN1413 |
| `union S { a, b }` on one line | one case per line | BYN1105 |
| `A => B` as a type | `A -> B` | BYN1832 |
| `noalloc`, `nosuspend`, `suspends` | Removed: no `uses` clause already means pure; `uses suspend` marks suspension | BYN6801 |
| `return .x` in a function that fails, when the return type has no case `.x` | `fail .x` | BYN4801 |
| `(u8)x`, `(T)x` | `u8(x)`, `T(x)` | BYN1842 |
| Booleans in the non-project spelling | The project's `style.booleans` spelling (§19.2) | none (`bayan format` only; style is never compiler-enforced) |
| Primitives in the non-project spelling (`int` under `.sized`, `i32` under `.csharp`) | The project's `style.primitives` spelling (§3.1, §19.2) | none (`bayan format` only) |
| `requires …` on a function | `expects …` | BYN7812 |
| `context (alloc: a) { … }` | `provide alloc: a { … }` | BYN6802 |
| `provide allocator: a { … }` | `provide alloc: a { … }` | BYN6805 |
| `trust(x, reason: "…")` | `x.trustUnchecked() because "…"` | BYN8801 |
| `Order order is .paid`, `type X = Order is .paid` | `Order.paid order`, `type X = Order.paid` | BYN7801 |
| `state x` member lines | One `states { … }` block | BYN7802 |
| `this` receiver written without a state | Receiver omitted | BYN7803 |
| `params T[] items`, `params ReadOnlySpan<T> items`, `T... items` | `rest ReadOnlySpan<T> items` | BYN1826 |
| Interface property `Type name { get }` | `Type name` | BYN1825 |
| `fails` before `uses`, or any clause out of order | `where`, `expects`, `uses`, `becomes`, `fails` | BYN1104 |
| `{n:hex}`, `{n:binary}`, `{n:octal}`, `{x:.2}`, `{d:iso}`, `{x:debug}` | `{n, as: .hex}`, `{n, as: .binary}`, `{n, as: .octal}`, `{x, digits: 2}`, `{d, as: .iso}`, `{x, as: .debug}` | BYN1843 |
| `for x: T in e` | `for T x in e` | BYN1821 |

The `add` through `toString()` rows are beyond the round-2 design doc's table; the plan added them because each retired form gets the same treatment. The rows from trailing `;` on are round 3 §20, with the codes this spec allocates. Round 3 removes `if !x { … }` → `unless x { … }`: both are paraphrases, and BYN1032 retires. The `return .x` and `(T)x` rows are Sūq review A2 and A4. BYN1049, once drafted for `unless not`, duplicated BYN1214 `UnlessNegated`; the earlier code survives and BYN1049 is retired, never reused.

- `bayan format` is idempotent, and rewriting an input form then formatting again produces identical bytes.
- Prose mode (§22) is unchanged.

> Round 2 §15: input forms replace the terse/explicit formatter modes, so stored source has one spelling and C# habits still work at the keyboard. Codes: BYN1811, BYN1205, BYN1812, BYN4805, BYN1841, BYN1215, BYN1216, BYN4804, BYN1824, BYN4803, BYN4802, BYN1217, BYN2804, BYN2802, BYN2805, BYN2801, BYN0801.

> Round 3 §20: every syntax change leaves its old spelling as an input form, so C# habits still type through. Codes: BYN1801, BYN1802, BYN1821, BYN1822, BYN1823, BYN1804, BYN1831, BYN7811, BYN1413, BYN1105, BYN1832, BYN4801, BYN1842, BYN1826, BYN7802, BYN1825, BYN7803, BYN8801, BYN7812, BYN1104, BYN6801, BYN6802, BYN7801.

> Revision 0003 §6: the compact format specs are input forms, so `{n:hex}` still types through and is stored as named arguments. Codes: BYN1843.

---

## 22. Prose translation (post-1.0)

Listed as post-1.0 on the roadmap (owner, 2026-12-04); nothing here is built or scheduled for 1.0.

- `bayan format --prose` renders code as controlled-natural-language Markdown; `--from-prose` reads it back. Templates are data files per language (`templates/en.*`; Arabic later).
- **Liberal in what it accepts, strict in what it prints:** many phrasings map to one AST; the AST prints one canonical form.
- A sentence matching two templates with different meanings is an error, never a guess.
- Statements become prose; expressions stay as inline code. Types render as tables.
- Prose files are **generated artifacts**; CI runs `--check-prose` and fails on drift.
- Implemented as a separate tool (`bayan-prose`) over the compiler's AST API.

---

## 23. Scripting

```csharp
#!/usr/bin/env bayan
#:package acme/http
#:allow none except net("api.github.com"), read("./dist")
#:io blocking
```

- Compile-and-cache (hash of source, directives and compiler version), with interpreter tiering: the first run interprets while compiling in the background.
- Default allocator: never-freed arena. Default `Io`: `Io.Evented(workers: 1)`, as for every entry point (§13.1); `#:io blocking` chooses `Io.Blocking`. Safety checks on.
- `#:io` appears at most once, in the entry file (BYN6303). `#:io threaded`, which 0.3's `bayan new --script` wrote, is an input form for `#:io evented` (BYN6804); any other word is BYN6301. (rev 0027)
- Permissions are deny-by-default (ḥaṣr).
- Kiln-compatible `#:` directive syntax; zero-allocation C# scripts run unchanged.

---

## 24. Compilation pipeline

```
source → lex → parse → AST → sema (types, regions, effects, comptime) → DIR
DIR → interpreter (comptime, scripts, REPL, tests)
DIR → C with mutant schemata (mutation: one build per run)
DIR → C → TinyCC per target where a CI probe passes, system cc elsewhere (debug, scripts) | clang / zig cc (release, cross-compile)
DIR → LLVM (later) | WASM via clang wasm32 (+ generated .d.ts)
```

DIR: typed SSA, generics resolved, allocation and cleanup explicit, content-hashed per function for incremental builds. Packages are distributed as source. The C emitter defines all behavior C leaves undefined (`-fwrapv`/explicit checks, `-ffp-contract=off`, `#line` for debuggers). The emitter writes `#line N "file.byn"` before each statement's code; generated helpers carry none; a C compiler diagnostic in a user build is an internal compiler error with the C text attached (revision 0001).

Roadmap: v0.3 WASM + `.d.ts`; v0.4 `bayan gen ts`; post-v1 portable JS backend (JS + `.d.ts`, no `unsafe`, `i32`).

---

## 25. C# compatibility

**Rule:** zero-allocation C# (structs, `Span`, `ref struct`, function pointers, constrained generics) compiles as Bayan, with naming warnings where casing differs.

| C# | Bayan |
|---|---|
| UTF-16 `string`, 16-bit `char`, `s[i]` | UTF-8 `string`, 32-bit `rune`, no indexer (fix-its) |
| Classes, inheritance, `object`, `dynamic`, reflection | Removed (structs, interfaces, comptime) |
| Exceptions | `fails` / `Result` / panics |
| `new T()` | `T()` (`new` accepted, removed by formatter) |
| `in` parameters | Redundant |
| `using` (import / dispose / alias) | `import`, `import … as` |
| `goto`, `goto case` | Removed |
| `IConvertible`, `Convert.ChangeType` | `IFrom` / `ITryFrom`, `convert<T>` |
| `Substring(i, n)` | `s[i..(i + n)]` (migrated) |
| Culture-sensitive default comparison | Ordinal |
| Silent unchecked casts, `(T)x` | Checked conversions `u8(x)`; `u8.tryFrom(x)` returns `u8?` |
| `int`, `long`, `byte`, `uint` | Accepted per project: `style.primitives: .csharp` keeps them, `.sized` rewrites them to `i32`, `i64`, `u8`, `u32` (§3.1) |
| `list.AsSpan()`, `.ToList()` | `xs.span`, `xs.mutableSpan()`, `xs.copy()`, `List(seq)` (§16) |
| `params T[]` | `rest ReadOnlySpan<T>` (§10) |
| `event EventHandler<T>` | `Event<T>` field (§16.1) |
| Static constructors | `lazy` |
| `event`, multicast delegates | Removed |
| `Func<…>`, `Action<…>`, `delegate` | Function types `A -> B`, `type Name = A -> B` (§3.16) |
| `[Flags] enum` | `Set<T>` of a payload-free union (§3.13) |
| `Count` / `Count()` / `Length` | `length`; `count(p)` for a predicate count |
| `ToString()` | `format()` / `formatInto(ref StrBuf)` (§6.6); a conversion is `string(x)` |
| `foreach`, `if (…)`, `x == null`, `;`, `T x` (local), `[Attr]`, `/* */`, `char` | Input forms, rewritten (§21.5) |
| `m` / `d` literal suffixes, `(decimal)x` | `dec` suffix (`2.50dec`), doubles unsuffixed; `dec(0.1)` is BYN2304 (fix-it `0.1dec`), runtime `f64` converts via `dec.fromF64(x, digits: n)` (§3.1, §6.2) |

> Round 2 §1, §8, §11, §13, §15: compatibility rows follow the new forms.

> Round 3 §3, §5, §6, §10, §20, §24, §26, §28, O5: rows follow round-3 syntax. Codes: BYN1801, BYN1821, BYN1823, BYN1804, BYN1831, BYN1832, BYN1826.

---

## Appendix A — Settled; do not re-propose

- No `!` shorthand for `fails` in source; `User!E` is an editor input form only (§21.5).
- No symbol for effects; `noalloc` / `nosuspend` are gone (§14).
- No Ruby-style `?` suffix on boolean members; `?` means only `T?`, `?.`, `??`, ternary, and the `???` typed hole (§3.6a; owner default D3, 2026-12-20).
- No angle-bracket unit syntax (`5<s>`, `int<Bytes>`).
- No inheritance; there is no GC tier (revision 0019, round-4 batch 1).
- No language-level JSON; JSON is a first-class standard-library feature.
- `Op` suffix; `fails`; `.byn`; Bayan. `async`/`await` was settled here; user decision 2026-11-04 supersedes it with `scope`/`spawn` (revision 0019), specified in §13 (revision 0027). `async` and `await` stay reserved, and in source are an input form (BYN6803).
- One copy-with-changes form: `x with { f: v }`. No derived `withF(v)`.
- A fiber never moves between worker threads; no work stealing (§13.1). `ISendable` and `IShareable` are derived from fields, never written; `@sendable because "…"` is the one override (§13.9). No `Mutex.with`: a lock is a guard, released at its block's end or by `unlock(move this)`, and no `Mutex` guard lives across a suspend point (§13.10). (rev 0029)
- No `ensures`: postconditions are `@cases` tests, `property` tests and laws (§20). Re-propose only with a Sūq or selfhost case that none of them can express. (rev 0022)

- **Round 3 (2026-10-22):**
  - One spelling per construct: synonyms are banned, paraphrase and ellipsis are allowed (§0).
  - Head-first order: `struct unique`, `type distinct`, `union error`, `struct attribute`, `enum open`; types before names in local and loop bindings, fields, parameters, returns and payloads (L22, 2026-12-04; revised 2026-10-22 had names first for local bindings); `->` only in function types (§0, §3.10, §3.16, §7.1).
  - No `;`; waqf newline rules; an unused non-void value is an error (§2.5).
  - `@` attributes; `because` purpose clauses on every bypass (§4.4).
  - `union error` replaces `error set` (§3.14).
  - Postfix `if` / `unless`; both boolean spellings, chosen per project by `style.booleans` (§7.2, §7.3).
  - `//` comments only (§2.2). `rune`, not `char` (§3.1).
  - `except` takes patterns only (§6.8). Named patterns (§6.5).
  - Units convert implicitly only to finer units; bare literals are rejected (§3.4). Opt-in typed indices (§3.5).
  - Validation is `requires` on types, checked at construction (§7.9).
  - Effects: `uses` with a closed list; `provide` installs handlers (§14).
  - Typestate: the `states` block, `becomes`, `become` (§3.17).
  - Argument particles `from to until through at by for as with into` (`with` and `into` added in 0.5.8); a particle appears at most once per signature (§10). Revised 2026-12-04: a required parameter after the object takes a particle when one fits, otherwise its own name as the label, fixed at the declaration (was: a particle always, BYN5006).
  - `Panic.handler` with `uses console` (§7.6). A field of a struct with `requires`, states or `@sealed` is writable only from its own `ref this` methods or through `with` (§3.10, revision 0007). Views and copies are `span`, `mutableSpan()`, `copy()` and `T(x)`, never `toX` or `asX` members (§16).
  - Bytes decode through codecs, `try Utf8.decode(bytes)` and `Utf8.tryDecode(bytes)`, never `fromUtf8`, and `string(x)` always formats (§16.4); integers format with `string(n, as: Radix)`; hex and base64 are codecs (§3.2, §6.2). BYN50xx rules cover all code, BYN59xx the public API; domain words go in `grammar` (§5.2, §19.2). Generics are monomorphized (§11). A struct holding a mutable reference is `unique` and no reference crosses into a fiber that may outlive it (§9.4).
  - Secrets need `expose … because` in derivations; `Row` is flat (§5.3). Two trust layers (§15.1).
  - `try` is a prefix operator over its postfix chain (§8; revised 2026-12-04, was: covers the whole expression to its right, for one scope rule with no exceptions). `defer` modifiers are captured at registration (§7.6).
  - Size is `length`; `count(p)` is only a predicate count (§16).
- **Round 3 open questions, resolved 2026-10-22:** O1 unions are newline-only. O2 counts (`length`, `runeCount`) are plain `i64`; units apply only to slice offsets. O3 a `requires` that refers only to `it` belongs to the field above; one that refers to other fields is struct-level. O4 `at`, not `on`. O5 `->` is the function-type arrow (declarations return type-first); `=>` only for "evaluates to". O6 the particle `for` is allowed (label position only). O7 mixed-currency `+` traps; `tryAdd` and `add(…) fails` exist. O8 `state` is contextual at the start of a member declaration. O9 bare literals for distinct types are rejected. O10 decoding gives a trusted `T` only when every field is a `requires` type or a non-text scalar.
- **Rejected in round 3:**
  - `@` as lambda shorthand (keep `it`).
  - `mut` (keep `ref this`).
  - Automatic `T.Count` / `T.Index`; `Count of T`, `per` for units.
  - Bare `0` for unit types.
  - `T.Validated` / `validated(T)`.
  - `stmt unless not cond`.
  - `with` as the handler keyword (it is struct update).
  - A bare string as a purpose clause (keep `because`).
  - `panic` as an effect.

> Round 2 §15, §19: `!` survives only as an input form (C22); the `with` decision of 2026-10-21.

> Revision 0003 §1 (amends revision 0002 item 24): bytes decode through codecs (`try Utf8.decode(bytes)`, `Utf8.tryDecode(bytes)`), and `string(x)` always formats. Codes: BYN2801.

- **Local and loop bindings are type first** (decided 2026-12-04, L22): `let Grams w = 0g`, `var List<i64> xs = []`, `const string name = …`, `for Item item in items`, the same order as fields and parameters (§3, §7.1). The name-first typed forms are input forms (BYN1821); `bayan format` rewrites them. Revision `docs/revisions/0035-l22-type-first-locals.md`.

- **No `X is { } k`** (decided 2026-12-13, #123; revision 0036): an optional binds with `if let`, `while let` or `?? exit`; the empty-pattern bind is BYN1844.

- **`if let` and `while let` stay; `not null let x` binds in arms and nested patterns only** (decided 2026-12-24, Q1387; replaces the 2026-12-15 plan to retire `if let`): `case { } x:` is BYN1844, and `X is not null let x` is not a second spelling of `if let x = X`.

- **A writable view is exclusive** (decided 2026-12-24, Q1320): while a `mutableSpan()` or writable `dyn ref` view is live, any other use of what it views is an error (§9.4 rule 5). `greet(names[0], by: rename(ref names[1]))` stays refused: element indices are not told apart.

> Round 3, Rejected and "Resolved 2026-10-22": recorded here so they are not re-proposed.

## Appendix B — Deferred

Isnād registry design · Arabic prose templates · regex API, date/time · SIMD types, inline assembly · variadic generics · `bayan verify` (contract proofs) · JS backend, `bayan gen ts` · hot reload · guaranteed tail calls (`become` now means typestate, §3.17; the spelling is open) · interpolating prefixed literals (`sql"…{x}…"`, `html"…"`) · fiber isolation on panic · string `+` and fluent asserts · effect variables in function types and interfaces · `format(into: ref buf)` as a particle form of `xInto` · collection-value-tied indices (`orders.Index`) · growing the particle set (`until`, `between`, `per`, `within`), only by spec revision when Sūq shows a need.

> Round 2 §13, Deferred: format specifiers are now specified (§6.6); the three HANDOFF deferrals are listed, not designed.

> Round 3, Deferred: the effect system is now specified (§14), so it leaves this list; the round-3 deferrals are added.

> `if let` left this list: approved 2026-11-15.
