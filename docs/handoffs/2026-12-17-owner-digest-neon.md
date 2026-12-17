# Owner digest, 2026-12-17 night: particles, open decisions, build process

Status: open for the owner
Release: unscheduled
Sources: Neon reviews of 2026-12-17 (particles, open decisions, build process, regex, Fs.entries, 057-prep, §18.1), `docs/bayan-grammar.md` §8, `docs/bayan-questions.md`, `docs/plans/2026-12-03-024-ci-speedups.md`

Neon (Gemini) reviewed the three topics below. Each one has Neon's take and mine, followed by the **default I am going
ahead with** while you are away. Every default can be undone. If you disagree, say so and I will switch.

---

## 1. Particles (`from:`, `to:`, `by:` …)

**How many:** 8, a closed set (`src/semantics/naming.byn:120`, grammar §8), modeled on the Arabic prepositions
مِن / إلى / بِ:

| Particle | Role | Arabic | Uses in lib/ + src/ |
|---|---|---|---|
| `from` | source, start | مِن | 5,824 |
| `to` | destination | إلى / لِ | 3,106 |
| `until` | exclusive end | حتى | 813 |
| `through` | inclusive end | (إلى … ضمنًا) | 4,760 |
| `at` | position, time | في / عند | 6,829 |
| `by` | means, replacement | بِ | 6,864 |
| `for` | beneficiary, purpose | لِ | 12,379 |
| `as` | role | كَ | 3,984 |

Arabic's everyday set has about ten: بِ لِ مِن إلى عن على في كَ حتى مع. Bayān lacks **مع (with)**, **في (in/into)**,
**على (on)** and **عن (about/of)**.

### Where they help

```csharp
Fs.copy(path, to: dest)
try ledger.transfer(amount, from: alice, to: bob)
xs.remove(from: 2, until: 5)                     // exclusive end
continues(bytes, at: pos + 1, from: 0x80, through: 0xBF)   // inclusive range
string(unit, as: .hex)
```

These read as sentences, and swapping two `i64` arguments becomes a label error rather than a silent bug. That is the
point of particles, and in these calls it works.

### Where they get in the way (Neon found these in our own code)

1. **A `ref c` context takes the one unlabeled slot**, so the real object ends up on `for:`. This is why `for` has
   12,379 uses:
   ```csharp
   lowerExpr(ref c, through: ref l, for: operand)      // src/emitter/lowerchannel.byn:85
   read(ref c, for: a)                                 // src/sabk/check/sound.byn:132
   ```
2. **`through` is mostly not an inclusive end.** It has become the place to put scratch state and out-parameters:
   ```csharp
   search(text, from: 0, whole: true, through: ref vm)                    // lib/std/regex/regex.byn:88
   parseParamsWith(ref p, to: ref refThis, through: ref moveThis, for: ref receiverStates)   // decls.byn:1208
   ```
3. **`by`/`for` as catch-alls:** `appendRepeated(' ', by: indent * level)` (a count),
   `t12Compile(…, for: "ls.byn", by: false)` (a mystery `bool`).

When `through:` means "inclusive end" in one call and "failure out-param" in the next, the label stops catching
swapped arguments.

### Alternatives

| Option | Effect |
|---|---|
| Keep the 8 as they are | No churn; the misuse above continues |
| **Add `with` (مع) and `into` (في)**, and lint `through:` | Covers the two missing roles; still a small closed set that LLMs can predict |
| Free labels (Swift) | Best English, but models invent `using:`/`via:` synonyms; loses the Arabic identity |
| Parameter names only (C#/Kotlin named args) | Never forced, but `copy(src: a, dst: b)` loses the sentence |

### Recommendations

- **Neon:**
  1. Use the parameter name when no particle fits; the spec already allows this.
  2. Add `with` and `into`.
  3. Turn `ref c` free functions into methods (`c.read(a)`); the receiver doesn't use up the object slot.
  4. Keep `through` for inclusive ends only.
- **Mine:** same order. Items 1 and 4 cost nothing in the language. Item 2 is a spec revision: `into` is already
  half there (`formatInto`, `xInto` names a destination, grammar §11), and `with` fits replacement and configuration
  (`replace(a, with: b)`).

  Before / after:
  ```csharp
  search(text, from: 0, whole: true, through: ref vm)  →  search(text, from: 0, whole: true, with: ref vm)
  encodeInto(ref sb, from: v, by: indent, at: 0)       →  encode(v, into: ref sb, indent: indent, level: 0)
  sb.appendRepeated(' ', by: n)                        →  sb.appendRepeated(' ', count: n)
  ```

**Default:**
- Write a spec revision adding `with` and `into`, and add a warning lint for `through:` on anything that isn't a
  range end.
- No mass rewrite of `src/`; call sites get fixed as files are touched.
- Lowest priority in the queue, so you have time to veto.

---

## 2. Open decisions

| # | Question in one line | Neon | Me | **Default** |
|---|---|---|---|---|
| 1 | BYN3225: also refuse a spawned task borrowing a `File` *field* of a local, not just a temporary? | keep current | I said strict earlier; Neon's point holds (a scope-local struct closes after the join) | **keep current** |
| 2 | `ref` return types for Lawh (`ref Node child(ref this, at i)`)? | defer | defer; Lawh has a workaround | **defer** |
| 3 | Q1379: C function pointers as `@cLayout` fields (COM/UIA vtables)? | keep BYN2890, add a `cfn` type later | same | **keep refusal; C shim** |
| 4 | Q1380: free a `StrBuf` at block end? | wait for a consuming `finish(move this)` | same; option (a) breaks `return b.finish()` | **wait for `move this`** |
| 5 | `dyn ref` relaxation (Lawh: `ui` borrows `app` for good)? | keep conservative | same; the generic workaround works | **keep** |
| 6 | Q1390 `File` open points (Untrusted reads, `close()` errors, `F_FULLFSYNC`, append modes)? | keep defaults | same | **keep** |
| 7 | Q1392 `Fs.entries` (macOS `UF_HIDDEN`, streaming)? | keep defaults | same | **keep** |
| 8 | Q1397 `p.value` on `u8*`/`i32*`? | keep BYN2003 for now, allow later | **allow** (extern already accepts these pointees; small) | **keep for now**, flip when you OK it |
| 9 | Q1393 `sort(by:)` takes `(a, b) => a.age < b.age` (bool), not a three-way `Comparison`? | bool | bool (Swift/C++ style, shortest) | **bool** (as built) |
| 10 | String ownership (Q31) in 0.5.7 or 0.6? | keep split | same | **0.5.7: plan 034 local frees; 0.6: owned `Text`** |
| 11 | Plan 024 timed CI shards? | approve, staged | approve | **approve; queued** |
| 12 | Particles `with`/`into` | approve | approve | see §1 |
| 13 | ID allocator (Q numbers, runtime versions, codes) and a repo pre-merge guard against silent reverts | yes | yes; today's collisions prove it | **build both** |

Real-world examples for the three that change code:

```csharp
// 8. p.value on a Bayān number pointee
unsafe because "C fills the buffer" {
    let b = buf.value          // buf is u8*: BYN2003 today; would be allowed
}

// 9. sort(by:)
people.sort(by: (a, b) => a.age < b.age)

// 10. the leak that 0.6 fixes for good (0.5.7 frees the local/temporary cases)
for line in lines { this.status = $"{this.status}\n{line}" }   // the old status string leaks today
```

---

## 3. Build process (Neon's objective review)

**Where a 40–60 minute landing goes:**

| Stage | Time |
|---|---|
| Merge dev | 2–5 min |
| Host sync | 2–4 min |
| Wide golden | **20–25 min** |
| Bootstrap regen | 4–8 min (twice if dev moved meanwhile) |
| Pre-merge, pre-push, CI | 5–15 min |

**Ranked changes (impact × effort):**

| # | Change | Saves | Effort | My take |
|---|---|---|---|---|
| 1 | Host golden: pass `--jobs` and all selectors in one run, and keep zig's C cache between runs (`scripts/hosts/in-clone.sh` deletes it on every exit) | 10–15 min per landing | an hour | Yes. Neon said golden runs at `--jobs 1`; the default is actually 4, so the gain is smaller than it claims, but real |
| 2 | Auto-prune host disk (stale `tmp/hosts-stale`, idle clones) before the 30 GB check | ends disk-floor aborts (3 tonight) | an hour | Yes |
| 3 | Fragment files: `changelog.d/`, `progress.d/`, `questions.d/`, assembled at release | most landing conflicts; tonight's leftover merge markers came from this | half a day | Yes |
| 4 | Merge queue: batch 3–5 ready branches into one golden and one regen | 3–5× landing throughput | 1 day | Yes, after 1–3 |
| 5 | Regen `bootstrap/` only when landing on dev, not on feature branches | removes bootstrap conflicts and double regens | with 4 | Yes, together with 4 |
| 6 | Content-addressed case cache on hosts (keyed by compiler hash + case) | 50–80% on repeat runs | 1–2 days | Later |
| 7 | Test-impact selection (`src/parser/` → parse/diag only; docs-only → no golden) | big on small changes | 1 day | Later |
| 8 | Split `bootstrap/bayan.c` per module and compile in parallel | 3–4× on C compile | days | Later, after 0.6 |

**Unnecessary or duplicated:**
- CI's `other` job builds stage 1 twice.
- pre-merge and pre-push run the same three checks on the same commits.
- Every host run ships a full git bundle; a persistent mirror plus incremental push would do.
- Empty `Bootstrap-unchanged` commits become unnecessary once #5 lands.

**"Fibers" in the build:** golden already runs cases in parallel worker processes, so the gain there is in caching
and batching, not more threads. The C compile of the single bootstrap file (#8) is the one serial step left.

**Default:**
- Build 1 and 2 now; they touch scripts only and need no regen.
- Then 3, then 4+5 as one change (it alters the landing rules in `docs/bayan-contributing.md`).
- Then plan 024.

---

## 4. What happened to the earlier Neon reviews

The first attempt reviewed all of today's features in one request. It ran out of rounds before finishing, so it never
produced a report. I then reviewed **feature by feature**, and those results were acted on:

| Feature | Neon findings | Outcome |
|---|---|---|
| `p.value` | HIGH: the receiver was not stabilized (evaluated twice). MEDIUM: `isWritable` missed `.pointerValue` | Fixed (builder-6u6j); in the landing queue |
| `File` | HIGH: `File` temporaries in expression statements and `is` tests were never closed (fd leak). MEDIUM: `off_t` and Windows size casts | Fixed (lead-6rse, runtime 24, 0 leaks under LSan); in the landing queue |
| Midad's two bugs, §18.1 thread safety, BYN3225 | clean | none needed |
| std.regex | HIGH: `(?i:a)(?m)b` refused inconsistently; Medefaidrin and other cased blocks missing from `(?i)` ranges. MEDIUM: 8 string allocations per rune when folding; `ß`/`ẞ` asymmetric | fix worker running (builder-ddbj) |
| Fs.entries | HIGH: `lstat` on a joined path (PATH_MAX, rename race; use `fstatat`); Windows `"C:"` lists the root. MEDIUM: long paths, AF_UNIX reparse points | fix waits for the Windows branch to land (same code) |
| 057-prep (lsp, mutate, hosts tools) | HIGH: Fil-C CI gate ignores golden failures; `bayan lsp` memory grows per edit, unbounded header buffer, UTF-8 vs UTF-16 columns; Windows mutate stderr unbounded | fix worker running (builder-xagn) |
| §18.1 callbacks | HIGH: shutdown check runs before the stale-key/foreign-thread check. MEDIUM: fixed 4,096-slot registry | fix worker running (builder-bomu, runtime 25) |

---

## 5. Queue after this (unattended)

1. Landings already queued: compiler test fixes, `Test.skip`, `p.value` fix, `File` fix, Windows `Fs.entries` case,
   List queries.
2. Closures (`dyn F`): the rest of task 6, then tasks 7–9.
3. Build quick wins 1 and 2, then the ID allocator and the silent-revert guard.
4. Neon reviews: regex, Fs.entries, 057-prep, §18.1.
5. Fragment files, then merge queue + dev-only regen, then plan 024.
6. Particles spec revision and lint.
7. The `with`/take abort bug; Midad's temporary-list leaks.
