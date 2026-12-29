# Reader text for the new codes

Status: approved text, not published
Release: 0.5.9 (goes live in the renumbering change, spec 038 T8)
Sources: `038-spec.md`

The published pages describe the numbers the compiler prints, so this text waits here until those change. The numbers
below are the new ones.

## Full version

For `site/content/ref-diagnostics.page` ("Reading a code"), `docs/bayan-spec.md` §21.1 and the top of `docs/DIAGNOSTICS.md`.

A code is `BYN` and four digits, and you read it from left to right, like an HTTP status code. Each digit narrows down what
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
before that, use the table of old and new codes.

## Short version for the book

For `site/content/book-01-start.page`, after the list that explains the parts of an error:

> **Codes can be read.** The first digit of a code is the kind of mistake: 1 means the text does not parse, 2 that a name or a
> type does not fit, 3 that a value was changed, moved or borrowed in a way it cannot be. A 9 in second place is a
> suggestion, not an error. So `BYN2001` is about what something is, and `BYN1801` about how it is written. You do not need
> to learn them; after a while you will recognize them. The full scheme is in the diagnostics index.

## One line for other pages

> The first digit of a code is the kind of mistake; see "Reading a code" in the diagnostics index.
