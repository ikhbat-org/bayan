# Particles in 0.5.8: `with`, `into`, and `through` kept for an inclusive end

Status: implemented in 0.5.8 (stage/058, merged into `dev` as ace4419c41); the lint is off by default (Q1407)
Snapshot: 2026-12-19; not maintained. Current rules: `docs/bayan-spec.md` §10, `docs/bayan-grammar.md` §8,
`docs/diagnostics/BYN5108.md`.
Sources: owner digest `docs/handoffs/2026-12-17-owner-digest-neon.md` §1 (Neon's review), decision
`docs/decisions/2026-12-18-032-release-057-scope-and-owner-picks.md` item 6, Q1407 in `docs/bayan-questions.md`,
commits 9b62dcc0ab, 95da214fea, b22846c1cb, ebe1ead4c9.

This note records what changed in Bayān's argument particles in 0.5.8, why, and what the language looked like before
and after.

## 1. What particles are

A Bayān call reads like a sentence. A function has at most one unlabeled parameter, the object. Every other required
parameter is labeled by a **particle**, a word from a small closed set modeled on the Arabic prepositions
(مِن، إلى، بِ …). The particle is part of the function's name (`copy(from:to:)`), and the call site writes it:

```bayan
public void copy(from Path src, to Path dst) uses fs fails FsError
public void transfer(Money amount, from Account payer, to Account payee) fails LedgerError
public void remove(ref this, from Index start, until Index end)

copy(from: a, to: b)
try ledger.transfer(amount, from: alice, to: bob)
xs.remove(from: 2, until: 5)        // exclusive end
```

The point is safety as well as reading: swapping two `i64` or two `Account` arguments becomes a label error, not a
silent bug. Five diagnostics enforce the rule: BYN5004 (more than one unlabeled parameter), BYN5005 (a call leaves out
the particle), BYN5006 (a required parameter has no particle), BYN5008 (a word that is not a particle) and BYN5013 (a
particle used twice in one signature).

## 2. The language before 0.5.8: eight particles

| Particle | Role | Arabic |
|---|---|---|
| (none) | the object acted on | |
| `from` | source, start | مِن |
| `to` | destination, recipient | إلى / لِ |
| `until` | exclusive end | حتى |
| `through` | inclusive end | إلى … ضمنًا |
| `at` | position, time | في / عند |
| `by` | means, replacement | بِ |
| `for` | beneficiary, purpose | لِ |
| `as` | role | كَ |

`with` and `into` were not particles. `with` was a keyword (the copy-with expression `x with { … }`) and both words sat
in the compiler's list of "function words" a derived name may join with (`formatInto`, `xInto(ref dst)`). Using either
as a particle was refused:

```bayan
string render(string page, with Options options) => …    // before: BYN5008 `with` is not a particle
void fill(string text, into ref StrBuf buffer) { … }     // before: BYN5008 `into` is not a particle
```

and the help text offered only the eight: "label it with `from`, `to`, `until`, `through`, `at`, `by`, `for` or `as`".

### What went wrong with eight

Arabic's everyday set has about ten prepositions: بِ لِ مِن إلى عن على في كَ حتى مع. Bayān lacked **مع (with)** and
**في (in/into)**, among others. Code still needed those two roles, so it borrowed the nearest particle, mostly `through`,
`by` and `for`. Neon's review of 2026-12-17 counted the uses in `lib/` and `src/` and found three patterns:

1. **`through` stopped meaning "inclusive end".** It became the slot for scratch state and out-parameters. About 4,900
   `through:` labels are in `src/` today, and 630 declarations put `through` on a `ref` or `out` parameter:

   ```bayan
   // lib/std/regex/regex.byn: the VM is scratch state, not the end of a range
   List<i64>? search(string text, from i64 from, bool whole, through ref Vm vm) uses alloc { … }
   search(text, from: 0, whole: true, through: ref vm)

   // src/parser/decls.byn: two out-results on `to` and `through`, a third on `for`
   parseParamsWith(ref p, to: ref refThis, through: ref moveThis, for: ref receiverStates)
   ```

   Compare a real inclusive end:

   ```bayan
   continues(bytes, at: pos + 1, from: 0x80, through: 0xBF)
   ```

   Once `through:` means "the last value, included" in one call and "a failure out-parameter" in the next, the label no
   longer catches swapped arguments. A reader cannot tell what it holds.

2. **A `ref c` context takes the one unlabeled slot**, so the real object ends up on `for:`. Of the 12,752 `for:` labels in `src/`, about 3,500 are one-line calls
   shaped `f(ref c/p/l, … for: …)`; the rest are the real role (the 12-17 digest's "12,379" counted every `for:`):

   ```bayan
   lowerExpr(ref c, through: ref l, for: operand)     // src/emitter/lowerchannel.byn
   read(ref c, for: a)                                // src/sabk/check/sound.byn
   ```

3. **`by` and `for` became catch-alls:** `sb.appendRepeated(' ', by: indent * level)` (a count),
   `t12Compile(…, for: "ls.byn", by: false)` (a `bool` that says nothing).

Lawh (the next repo up) reported the same: 213 `through:` labels in its `src/`, most not range ends, and asked where
they should go.

## 3. Options considered

| Option | Effect |
|---|---|
| Keep the eight | No churn; the misuse continues and `through:` stays ambiguous |
| **Add `with` (مع) and `into` (في), and lint `through`** | Covers the two missing roles; the set stays small, closed and predictable for people and models |
| Free labels (Swift) | Best English, but models invent `using:`/`via:` synonyms, and the Arabic identity is lost |
| Parameter names only (C#/Kotlin named arguments) | Never forced; `copy(src: a, dst: b)` loses the sentence |

Neon recommended, in order: (1) label by the parameter's own name when no particle fits (already in the spec since
the 2026-12-04 approvals, L4), (2) add `with` and `into`, (3) turn `ref c` free functions into methods so the receiver
does not use up the object slot (`c.read(a)`), (4) keep `through` for inclusive ends. My own review agreed. Items 1 and
4 cost nothing in the language; item 2 is a spec revision, and `into` was already half there in the `xInto` derived
names.

**Decision:** owner, 2026-12-18 (decision 032 item 6): the spec revision (`with`, `into`) and the `through:` lint go
into 0.5.8. No mass rewrite of `src/`; call sites are fixed as files are touched.

## 4. The language after 0.5.8: ten particles

| Particle | Role | Arabic |
|---|---|---|
| (none) | the object acted on | |
| `from` | source, start | مِن |
| `to` | destination, recipient | إلى / لِ |
| `until` | exclusive end | حتى |
| `through` | **inclusive end only** | إلى … ضمنًا |
| `at` | position, time | في / عند |
| `by` | means, replacement | بِ |
| `for` | beneficiary, purpose | لِ |
| `as` | role | كَ |
| **`with`** | companion, configuration or replacement value | مع |
| **`into`** | destination container, filled in place | في |

The set is still closed for user code and grows only through spec revisions (`until` and `through` came in design
round 3, `with` and `into` in 0.5.8). Any other word is still BYN5008:

```bayan
i64 clamp(i64 value, within i64 limit) => value
```
```
error BYN5008: `within` is not a particle

  3 │ i64 clamp(i64 value, within i64 limit) => value
    │                      ^^^^^^ not a particle
    │
  help: choose one of `from`, `to`, `until`, `through`, `at`, `by`, `for`, `as`, `with`, `into`
```

### 4.1 `with` and `into`

`with` carries a companion or configuration value; `into` names the container a call fills in place, as the `xInto`
derived names do (§5.2). The program below builds in 0.5.8 (from `tests/cases/diag/particles-with-into.byn`):

```bayan
struct Options {
    i64 width
}

string render(string page, with Options options) => $"{page}:{options.width}"

void fill(string text, into ref StrBuf buffer) {
    buffer.append(text)
}

var buffer = StrBuf()
fill("a", into: ref buffer)
let options = Options { width: 3 }
print(render("p", with: options))
print(render("p", options))          // the particle is required, as for any other
```

The last line is the usual missing-particle error:

```
error BYN5005: `options` is passed without its particle `with:`

  20 │ print(render("p", options))
     │                   ^^^^^^^ needs `with:`
     │
  help: add `with:` before the argument
     │ 20 │ print(render("p", with: options))
     │    │                   ++++++
```

`with` stays a keyword elsewhere (`x with { … }`). As a particle it appears only before a parameter's type or in label
position (`with:`), where the parser cannot confuse it with the copy-with expression, as with `for:` and `as:`. `into`
was never a keyword. Both words left the "function words" list in the compiler (`isFunctionWord`,
`src/semantics/naming.byn`) and joined `isParticleWord`; derived names such as `formatInto(ref dst)` keep their own form
(tree 5).

### 4.2 `through` is for an inclusive end only

The parameter `through` labels is a value with an order: an integer, float, `dec`, `rune`, `string`, enum, unit,
distinct type or type parameter, or an optional of one of these. It is never `ref` or `out` scratch state, and never a
type without an order (a struct: Bayān 0.5 has no user-defined comparison).

A new style lint, **BYN5108 `particles.through`**, reports the rest. It runs in `bayan check` only, never in a build,
`run` or `test`, and has no machine fix. The standard library is never checked. It is **off by default** (Q1407)
because `src/` and `lib/` still hold the misuses; a package turns it on in `package.byn`:

```bayan
Package {
    name: "local/style",
    version: "0.1.0",

    style: Style {
        lints: ["particles.through": .warning],
    },
}
```

With it on (from `tests/cases/diag/style-particles-through-on/`):

```bayan
enum Level {
    low
    high
}

struct Counter {
    i64 steps
}

// Inclusive ends: none reported.
bool between(i64 value, from i64 low, through i64 high) => value >= low && value <= high
bool inRange(rune letter, from rune first, through rune last) => letter >= first && letter <= last
bool upTo(Level level, through Level top) => level == top

// Not inclusive ends: each reported.
bool search(string text, from i64 start, through ref Counter counter) {
    counter.steps += 1
    return start < text.length
}

void measure(string text, through out i64 length) {
    length = text.length
}

i64 stepsOf(string text, through Counter counter) => counter.steps
```
```
warning BYN5108: `through` marks an inclusive end; `counter` is passed by `ref`
  --> main.byn:18:42

  18 │ bool search(string text, from i64 start, through ref Counter counter) {
     │                                          ^^^^^^^ not an inclusive end
     │
  help: keep `through` for the last value of a range; label this parameter by its role (`with`,
        `into`, `by`, …)

warning BYN5108: `through` marks an inclusive end; `length` is passed by `out`
  --> main.byn:23:27
  …

warning BYN5108: `through` marks an inclusive end; `counter` is a `Counter`, which has no order
  --> main.byn:27:26
  …
```

## 5. Before and after, side by side

| Before 0.5.8 | After 0.5.8 | Why |
|---|---|---|
| `search(text, from: 0, whole: true, through: ref vm)` | `search(text, from: 0, whole: true, with: ref vm)` | the VM is a companion, not a range end |
| `render(page, for: options)` (no particle fit) | `render(page, with: options)` | configuration value |
| `replace(at: r, by: text)` | `replace(at: r, by: text)` or `replace(at: r, with: text)` | both read; `with` for a replacement value |
| `encodeInto(ref sb, from: v, by: indent, at: 0)` | `encode(v, into: ref sb, indent: indent, level: 0)` | the buffer is the filled container; `indent:` and `level:` are own-name labels, which wait for Q1312 (§7) |
| `fill(text, to: ref diags)` | `fill(text, into: ref diags)` | `into` for a container filled in place; `to` for a recipient |
| `sb.appendRepeated(' ', by: n)` | `sb.appendRepeated(' ', count: n)` | a count is not a means (own-name label, L4; waits for Q1312, §7) |
| `continues(bytes, at: p, from: 0x80, through: 0xBF)` | unchanged | a real inclusive end |

Declarations change the same way:

```bayan
// before
List<i64>? search(string text, from i64 from, bool whole, through ref Vm vm) uses alloc
void collect(Node n, to ref List<Diag> diags)

// after
List<i64>? search(string text, from i64 from, bool whole, with ref Vm vm) uses alloc
void collect(Node n, into ref List<Diag> diags)
```

The answer given to Lawh (coordination board, 2026-12-19, provisional until the owner confirms): `with:` for a
service, context or configuration (`through: ref p` → `with: ref p`), `into:` for a destination container
(`to: ref diags` → `into: ref diags`), `through:` only for an inclusive end.

## 6. What changed in the compiler and docs

- `src/semantics/naming.byn`: `with` and `into` are particles; the new lint `lintThrough`/`lintThroughAt` (BYN5108);
  the BYN5006 help lists ten particles.
- `src/parser/decls.byn`, `src/parser/exprs.byn`: `with` (a keyword token) is accepted before a parameter's type and as
  an argument label; the BYN5008 help lists ten.
- `src/semantics/codes.byn`, `manifest.byn`, `compile.byn`: BYN5108 and the `particles.through` lint key, `.none` by
  default (95da214fea).
- Docs: `docs/bayan-spec.md` §10, `docs/bayan-grammar.md` §8, `docs/diagnostics/BYN5108.md`, the BYN5004/5008/5009
  pages, the library tiers doc and the site pages (ebe1ead4c9).
- Tests: `tests/cases/parse/particles-with-into`, `diag/particles-with-into`, `diag/particle-unknown-still-refused`,
  `diag/style-particles-through-on/` and `diag/style-particles-through-off`.

No existing program breaks: the change only accepts more particles, and the lint is off.

## 7. Open (Q1407 and related)

- **When the lint turns on:** default `.warning` once the `through:` call sites in `src/` and `lib/` are renamed. The
  rename is not scheduled; it happens as files are touched.
- **What counts as ordered:** whether `string` and floats should count as inclusive ends. They count today, to avoid
  false reports.
- **No fix-it:** the right particle depends on intent (companion, filled container, means), and call sites carry the
  label too, so an automatic rewrite would be a guess and could change which overloads resolve. Lawh asked for one in
  0.5.8; it is left manual.
- **Particle homes for Lawh** (`with:` service, `into:` destination): waiting for the owner's confirmation.
- **Own-name labels (L4, Q1312):** the spec allows a parameter's own name as its label when no particle fits
  (`appendRepeated(' ', count: n)`), but the compiler still reports BYN5006 for a required parameter without a particle
  (`tests/cases/diag/particle-required`). Until Q1312 is settled, such a parameter needs one of the ten particles.
- **`ref c` free functions → methods** (Neon's item 3): not done; a refactor of `src/`, not a language change.
- The other missing Arabic prepositions, **على (on)** and **عن (about/of)**, were not added. No use case asked for them.
