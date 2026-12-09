# Handoff: std call shape `module.Type.verb` (2026-12-04)
Status: decided 2026-12-04 (owner approved Neon's five rules; plan docs/plans/2026-12-04-027-bare-imported-types.md)
Release: unscheduled
Sources: the owner, Neon (agy gem-think, two rounds), dev 9d228f6fe

Owner question (2026-12-04): why `regex.Regex.parse(...)` and not `regex.parse(...)` or `Regex.parse(...)`? `encoding.Base64.encode`
reads acceptably (a type from a module, then its verb); `regex.Regex.parse` says `regex` twice. Is there a better, more elegant
design? Status: **asked Neon; no change made.** Decision is the owner's.

## Why it is shaped this way today

1. **Imports bring in modules only.** Spec §19.1: a directory is a module; `import app.orders` / `import app.users as u`. There is
   no form that imports a type, so everything in `std.regex` is written `regex.<name>`.
2. **The naming grammar puts constructors and codecs on the type** (`docs/bayan-library-tiers.md`, *Naming grammar*):
   "fallible pairs are `T.parse`/`T.tryParse`"; "codecs are static `encode`/`decode` (`Utf8`, `Hex`, `Base64`)";
   "static and free functions are verbs". In `core` (no import) this reads well: `i64.tryParse`, `Utf8.decode`, `Hex.encode`,
   `Uptime.now`, `Path.join`.
3. **std = 2 + 3**: a type in an imported module gets the module prefix too, and where the module is named after its one type,
   the name repeats. Appendix A (settled decisions) says nothing on imports or statics, so this is open.
4. Free public functions in a module are allowed today: `fs.glob(pattern)` (`lib/std/fs/glob.byn:17`).

## Every std API of this shape (dev 9d228f6fe)

| Call as written by a user | Defined at | Owner type is |
|---|---|---|
| `regex.Regex.parse(pattern)` fails `RegexError` | `lib/std/regex/regex.byn:60` | a real value type (compiled program) |
| `regex.Regex.escaped(text)` | `lib/std/regex/regex.byn:130` | same |
| `encoding.Base64.encode(bytes)` / `.decode(text)` fails `ParseError` | `lib/std/encoding/base64.byn:8,37` | field-less namespace struct |
| `json.Json.parse(text)` → `Untrusted<JsonValue>` / `json.Json.encode(v, indent)` | `lib/std/json/value.byn:23,36` | field-less namespace struct; the value type is `JsonValue` |
| `json.JsonReader.over(text)` | `lib/std/json/reader.byn:58` | a real value type (streaming reader) |
| `path.Glob.matches(pattern, for: path)` | `lib/std/path/glob.byn:14` | field-less namespace struct |
| `fs.glob(pattern)` (contrast: free function) | `lib/std/fs/glob.byn:17` | none |

Core counterparts (no prefix): `Utf8.decode`, `Utf16.decode`, `Latin1.decode`, `Hex.encode/decode`, `i64.parse/tryParse`,
`Path.join`, `Uptime.now`, `Instant.now`, `Date.now`, `StrBuf.over`.

User-visible call sites: `site/examples/start-whats-new.byn:6,15,18-19`, `site/examples/cookbook-regex.byn:4,14`,
`site/content/cookbook-strings.page:29`. Compiler-internal: `src/driver/goldenprograms.byn:990,993,3243`,
`src/driver/quality.byn:1070`, `src/driver/mutate.byn:829`, `src/driver/bounds.byn:933`, `src/driver/cinventory.byn:18`.

## Directions on the table (for Neon to weigh, not decided)

- **A. Keep.** One rule everywhere (`module.Type.verb`); the stutter is the price.
- **B. Module-level verbs** where a module is one concept: `regex.parse`, `json.parse`, `json.encode`; codecs as their own
  modules (`base64.encode`) or module verbs. No language change; conflicts with "codecs are static on the type".
- **C. Type import**: a new import form (e.g. `import std.regex.Regex`) so `Regex.parse` works. Language change (spec §19.1,
  resolver, LSP, docs).
- **D. Namespace structs go away** (`Base64`, `Json`, `Glob` hold no data): B for them, A for real types (`Regex`, `JsonReader`).
- **E. Move small codecs to core** next to `Hex`/`Utf8` (Base64), so they lose the prefix.

## Owner's proposal and Neon's answers (2026-12-04, agy gem-think)

- **Neon round 1** picked C: an explicit type list, `import std.regex { Regex }`; library rule unchanged, no std file moves.
  Verified: `importsStdTime` (`src/semantics/typeresolve.byn:19`) already makes `std.time` types bare, and
  `lib/std/fs/glob.byn:5` works around the prefix with `type Glob = path.Glob`; Appendix A has "one spelling per construct".
- **Owner proposal:** a plain `import <mod>` makes the module's public types usable bare unless a name collides (C#-`using`
  style); renaming `regex` to `re` was raised and set aside (fixes one module only).
- **Neon round 2** switched to the owner's proposal, as a rule: a plain `import <mod>` brings `<mod>`'s direct `public` types
  (not functions or constants) into bare scope alongside `<mod>.T`; `import <mod> as <alias>` stays qualified-only; a bare name
  two imports export is an error only where it is used, with a fix that qualifies it. Safety rules: keep `mod.T` legal; any `as`
  opts out; direct public types only (not transitive); lookup order type parameters → own module → `core` → bare imports, so
  an update can never shadow `List` or `Duration`; bare uses count for unused-import tracking. Risk accepted: provenance without
  an LSP and a dependency update adding a clashing type, contained by the lockfile (spec §19) and use-site-only errors. Would
  change its mind if files routinely need 8+ imports with colliding generic names (`Context`, `Error`, `Node`).
- Full answers: `tmp/neon-api-shape/answer-gem-think.md`, `answer2-gem-think.md` (scratch).

## Next

Neon's answer goes to the owner in plain language with examples, Neon's pick and mine (owner rule 2026-12-02). Any change
afterwards: spec §19.1 and/or the naming grammar first, then std, then the call sites above and the site pages (Pages shows
the current release, so examples change with the next release).
