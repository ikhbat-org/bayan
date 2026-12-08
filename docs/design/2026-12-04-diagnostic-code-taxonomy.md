# Diagnostic codes: a three-level taxonomy (proposal)

Snapshot: 2026-12-04; not maintained. Current text: `docs/DIAGNOSTICS.md`

Status: proposal to the owner (Q1319 follow-up, owner 2026-12-04: codes grouped like HTTP status codes). Nothing is renumbered.

Audit of branch `dev` at `15abd92baf` (2026-12-04). Read-only. Scratch data (inventory, mapping TSV, grep output) was in `tmp/codes/work/` (not committed).

Sources: `docs/DIAGNOSTICS.md` (generated: 381 codes, of which 347 live, 15 plan, 9 reserved, 10 retired), `docs/diagnostics-allocated.txt`, `src/{lexer/diagnostics,parser/codes,semantics/codes}.byn`, revisions 0005 and 0017, `AGENTS.md`, spec §5.2, §19.2, §21 and Appendix A.

Two facts shape everything below:

- **Q1319 is on `dev`** (`docs/bayan-questions.md:274`, merged in `869aecb` with revision 0028 and the 5 new plan codes BYN1088, BYN2834, BYN2835, BYN2836, BYN6014). The mapping includes those 5 and marks them. (Corrected 2026-12-04 night: the audit ran against a stale view.)
- **Two settled rules already speak about numbers.** Spec Appendix A says "BYN50xx rules cover all code, BYN51xx the public API". Spec §5.2 (line 769) says "errors `BYN50xx`, lints `BYN51xx`, which never block builds". Revision 0017 (done) sets the thousands areas, says `x00` is the generic code, and puts "x900–x999 in every area: style and lints, including input forms". The proposal below has to change some of these (see §2).

## 1. Current state

### Per thousands block

Counts include every status (live, plan, reserved, retired). "Stated area" is from `AGENTS.md`.

| Block | Stated area | Hundreds in use (what each holds, count) | Codes of this block's kind found elsewhere |
|---|---|---|---|
| 0xxx | lexer | 00xx: all 16 lexer codes, 0001–0016 (one flat list) | none. The lexer area is 16 codes in a 1000-wide block. |
| 1xxx | parser | 10xx: all 76 codes, 1001–1085, one flat list. It mixes generic syntax errors (1001–1016), input forms (1017, 1019–1029, 1031, 1040–1048, 1053, 1055–1068), retired codes (1030, 1032, 1049), round-4 reservations (1070, 1071), style lints (1072–1080, 1085, severity Note), and concurrency input forms and `#:io` (1081–1084) | Parser-phase codes the checker raises: 1016, 1054, 1056 (in `semantics/codes.byn`). |
| 2xxx | semantics | 20xx (33): names, scopes, program entry, misc. 21xx (17): initialization, mutability, struct literals. 22xx (42): types, literals, optionals, operators, indexing, units. 23xx (12): arguments (230x), lints 2310/2311, `requires` 2320–2322. 24xx (12): returns, jumps, `switch`. 25xx: unused. 26xx (15): failure, `defer`, panic handler. 27xx (45) and 28xx (27) are the only blocks that use the tens digit: 270x–271x unions, 272x enums, 274x generics, 276x map keys and recursion, 277x attributes, `main` and tests, 278x–279x ownership plus trust, 280x–281x interfaces, 282x lambdas, 283x collections and builtins. 29xx: unused. | The semantics range takes 2000–3999, but 3xxx is not semantic only (see below). |
| 3xxx | semantics | 30xx (6): borrows. 31xx (5): `package.byn` manifest. 32xx (20): round-3 leftovers (unused value, units, distinct types, `requires`, overloads, `unique const`, rest, field writes, fibers, mutation operator). 33xx–39xx: unused. | |
| 4xxx | backend | 40xx (3): 4001, 4002 internal errors; 4003 a target clock limit. | Revision 0017 gives 4xxx to control flow and failure, which today live in 24xx and 26xx. |
| 5xxx | grammar and naming | 50xx (13): pattern errors, plus two warnings (5011, 5014). 51xx (7): naming lints, plus one layout lint (5103). | Casing in 2xxx: 2008, 2009, 2800. |
| 6xxx | effects and concurrency | 60xx (13): effects (6001–6007) and concurrency plan codes (6008–6013). | Concurrency in 1xxx (1081–1084), 3xxx (3217, 3220) and 4xxx (4003). |
| 7xxx | typestate and contracts | 70xx (13): typestate only. | Contracts in 2xxx and 3xxx (2320, 2321, 2322, 3206, 3207, 3208, 3218), 1xxx (1050, 1063), 5xxx (5011), 6xxx (6008), 8xxx (8006). Typestate input forms in 1xxx (1059, 1061). |
| 8xxx | trust and security | 80xx (6): 8001, 8006 live; 8002–8005 plan or reserved. | Trust in 2xxx (2786 UntrustedSink, 2787 TrustReason) and 1xxx (1062 TrustInput). |
| 9xxx | (none) | unused | |

### Kinds scattered across blocks

| Kind | Codes and where they are |
|---|---|
| Naming and casing | 2008 TypeCasing, 2009 ValueCasing, 2800 InterfaceName (2xxx); 5001–5014 (5xxx) |
| Lints (Warning or Note) | 1072–1080, 1085 (Note, 10xx); 2028, 2310, 2311, 2405, 2712 (Warning, 2xxx); 5011, 5014 (Warning, inside 50xx, which the spec calls the error block); 5101–5107 (51xx); plan 2233 |
| Input forms (old spelling, error with fix) | 1017, 1019–1029, 1031, 1033, 1040–1048, 1050, 1053, 1055–1068, 1081, 1082 (1xxx); 2230 RenamedMember, 2031 ToStringCall, 2243 RetiredDoubleSuffix (2xxx); 6001 NoallocRemoved, 6006 ContextBlockInput (6xxx); 7006 SingleStateInline (7xxx) |
| Concurrency | 1081–1084; 3217, 3220; 4003; 6009–6013 |
| Contracts (`requires`, `expects`) | 1050, 1063; 2320–2322; 3206–3208, 3218; 5011; 6008; 8006 |
| Failure (`fails`, `try`, `catch`, `defer`) | 2601–2615 (26xx); 1020, 1025, 1029, 1031, 1054, 1056 (1xxx); 3202 DuplicateErrorCase; plan 2233 |
| `switch` exhaustiveness | 2409–2412, 2712 (2xxx); 7004 (7xxx); 1071 (1xxx) |
| Ownership and borrows | 2780–2791 (27xx); 3001–3006, 3209, 3214 (3xxx); 2708 BorrowPayload, 2821 CannotCapture, 2825 (2xxx) |
| Mutability | 2104–2107, 2115–2117 (21xx); 3216, 3219 (32xx); 2813 (28xx) |
| Units and distinct types | 2237–2244 (22xx); 3203–3205 (32xx); 0011 (lexer) |
| Project and program | 3100–3104 manifest (3xxx); 2013–2015, 2771, 2772 entry point (2xxx); 2773–2775 tests (27xx) |
| "Not supported yet" | 2022, 2809, 2810, 2811, 2815, 2822, 2830 (spread over 20xx, 28xx) |

### Other inconsistencies

- **Duplicate meaning:** BYN2023 WrongTypeArgumentCount and BYN2742 GenericArgumentCount have the same message ("`{0}` takes {1} type argument(s), not {2}").
- **Live code named "Retired":** BYN2243 RetiredDoubleSuffix has status live.
- **Generic `x00` (0017 rule 3) is not followed:** the generic codes are 1001 Expected, 2001 UndefinedName, 2202 TypeMismatch. The only `x00` codes in use are 2700, 2800 and 3100, and none of them is generic.
- **The 50xx/51xx split breaks its own rule:** 5011 and 5014 are warnings inside 50xx, and 5103 (layout) is inside the naming lints.
- **`AGENTS.md` ranges are wrong in two places:** "2000–3999 semantics" includes the manifest (3100–3104), and "4000–4999 backend" holds 3 codes, one of them a target limit.
- **Plan-only number:** BYN5012 appears only in design-round-3 docs as an `@allow(BYN5012)` example, in 2 `.byn`/`.md` uses. It is not allocated anywhere.

## 2. Revision 0017's target allocation compared

**What it already fixes:**
- Thousands areas classify by the user's mistake (rule 2). This moves failure, `switch`, returns and jumps into 4xxx, the manifest and CLI into 0xxx, and the backend into 9xxx.
- Rule 3 (`x00` generic) and rule 4 (lints in `x9xx`) give two fixed positions per area.
- It gives sub-area examples for 1xxx and 4xxx only.
- Its round-4 steps already plan one script, one golden regeneration and aliases.

**What it leaves unstructured:**
- Hundreds for 0, 2, 3, 5, 6, 7, 8 and 9: "The full category table for every area is written in round 4". It was never written.
- No rule at all for the tens digit or the ones digit.
- No placement for: the lexer (16 codes; it implies 10xx "tokens and literals"), "not supported yet" codes, test-attribute codes, `#:io` directives, the retired codes, or the 15 plan codes (only the 4 round-4 reservations carry a `// target:`).

**Where it conflicts with the owner's rule:**
- Rule 4 puts input forms (errors that block) and lints (warnings that do not) in the same `x9xx` hundred. Under a three-level rule they are two different sub-areas.
- Rule 4 gives naming lints `59xx`, but spec §5.2 and Appendix A (settled) say `BYN51xx`. Both cannot hold. Changing either needs the owner; Appendix A says "do not re-propose".
- Round-4 step 4 ("keep old codes as aliases for one edition") assumes an old number never means a new, different code. A full renumbering breaks that: in the proposal below, 118 new numbers equal an old number that meant another code (for example, new BYN1001 UnexpectedCharacter vs old BYN1001 Expected). See §4.

## 3. Proposed taxonomy (recommendation)

### Rules

1. **Thousands = area**, as in 0017, unchanged.
2. **Hundreds = sub-area.** `x8xx` is always input forms (an old or foreign spelling; error; `bayan format` or the fix rewrites it). `x9xx` is always lints (style and naming advice; Warning or Note by default; severity can be configured in `lints`).
3. **Tens = group** inside the sub-area. At most 9 specific codes per group.
4. **Ones:** `0` is the generic code of its group (`xy00` for the sub-area), used only where a generic exists; `1–9` are specific codes. Every group in the proposal has at most 9 specific codes.
5. Retired codes get no new number. They stay in the alias table as tombstones.

### The line per area a user would memorize

| Area | Rule | Sub-areas (hundreds) |
|---|---|---|
| 0xxx | Your project: `package.byn`, entry point, tests, CLI | 00 files and CLI (empty), 01 `package.byn`, 02 entry point, 03 tests, 08 input forms |
| 1xxx | The text does not parse | 10 source text and tokens, 11 declarations, 12 statements, 13 expressions, 14 patterns, 15 attributes, 18 input forms, 19 style lints |
| 2xxx | A name or a type does not fit | 20 lookup and scope, 21 modules and visibility, 22 structs and construction, 23 types and conversions, 24 operators, indexing, collections, 25 calls and function values, 26 unions and enums, 27 generics and interfaces, 28 input forms, 29 lints |
| 3xxx | What happens to a value: set, changed, moved, borrowed | 30 initialization, 31 mutability and `ref this`, 32 ownership and `unique`, 33 borrows and captures, 34 unused values, 39 lints |
| 4xxx | Which way control goes, and failure | 40 returns and jumps, 41 `switch`, 42 `fails` and error sets, 43 `try`, 44 `catch`, 45 `defer`, 46 panic handler, 48 input forms, 49 lints |
| 5xxx | A name breaks Bayān's grammar | 50 derived forms and reserved words in names, 51 particles, 52 casing, 59 naming lints (public API) |
| 6xxx | What a function may do, and work that runs at once | 60 effects, 61 `provide`, 62 tasks and scopes, 63 `Io` choice, 68 input forms |
| 7xxx | A state or a contract is broken | 70 states and transitions, 71 `requires`, 72 `expects`, 78 input forms, 79 lints |
| 8xxx | Outside data, secrets and bypasses | 80 `because` and `trust`, 81 untrusted data, 82 secrets, 83 `sql`, 88 input forms |
| 9xxx | The compiler or the target, not your code | 90 internal errors, 91 target limits, 92 not supported yet, 95 runtime traps (reserved; none have codes today) |

Proposed counts (376 codes): 0xxx 13, 1xxx 75, 2xxx 130, 3xxx 35, 4xxx 38, 5xxx 21, 6xxx 18, 7xxx 25, 8xxx 9, 9xxx 12. The largest sub-areas are 23xx (27) and 24xx (21), each split into groups of 9 or fewer.

Groups (tens) used:

| Sub-area | Groups |
|---|---|
| 01 | 010 manifest (0100 is generic) |
| 02 | 020 entry point |
| 03 | 030 test attributes and `assert` |
| 10 | 100 source text, encoding, generic Expected (1000); 101 strings; 102 runes; 103 numbers |
| 11 | 110 members and clauses (1100 ExpectedMember); 111 type syntax (1110 ExpectedType) |
| 12 | 120 statement shape; 121 `unless`; 122 postfix conditions; 123 constructs Bayān lacks |
| 13, 14, 15 | 130 expressions (1300 ExpectedExpression); 140 patterns, 141 `except`; 150 attributes |
| 18 | 180 layout; 181 statements; 182 declarations; 183 types; 184 expressions |
| 19 | 190 layout; 191 blocks; 192 conditions; 193 expressions; 194 imports (each group matches a `lints` knob prefix) |
| 20 | 200 lookup (2000 UndefinedName); 201 `this` and `it`; 202 duplicates and shadowing; 203 cycles |
| 21 | 210 modules; 211 visibility |
| 23 | 230 mismatch (2300 TypeMismatch); 231 constants; 232 optionals; 233 units; 234 distinct types |
| 24 | 240 operators; 241 indexing and ranges; 242 collections; 243 map keys |
| 25 | 250 arguments; 251 function values; 252 overloads |
| 26 | 260 union variants; 261 union values; 262 variants by name; 263 enums |
| 27 | 270 type arguments; 271 conformance; 272 constraints; 273 `dyn` |
| 31 | 310 assignment (3100 ImmutableAssignment); 311 `ref this` |
| 32, 33 | 320 moves and `unique`; 321 `switch move`; 330 borrows; 331 captures |
| 40, 41 | 400 returns; 401 jumps and labels; 410 `switch` (4100 NonExhaustive) |
| 43 | 430 `try` (4300 UnhandledFailure) |
| 50, 59 | 500 derived forms; 501 words a name may not use; 590 verbs and nouns; 591 number agreement; 592 dictionary |
| 70, 78 | 700 state checks; 701 transitions; 780 typestate forms; 781 contract forms |
| 92 | 920 not supported yet (9200 Unsupported) |

### Mapping: every code (sorted by new number)

"same" means the number does not change (12 codes). **J:** marks a judgment call (33 rows). The alternative is named.

| Old | Name | Status | New | Change | Judgment |
|---|---|---|---|---|---|
| BYN3100 | ManifestNotData | live | BYN0100 | moves |  |
| BYN3101 | ManifestUnknownField | live | BYN0101 | moves |  |
| BYN3102 | ManifestInvalidValue | live | BYN0102 | moves |  |
| BYN3103 | ManifestMissingField | live | BYN0103 | moves |  |
| BYN2013 | DuplicateMain | live | BYN0201 | moves |  |
| BYN2014 | NoMain | live | BYN0202 | moves |  |
| BYN2015 | StatementOutsideEntry | live | BYN0203 | moves |  |
| BYN2771 | InvalidMainSignature | live | BYN0204 | moves |  |
| BYN2772 | InvalidExitCode | live | BYN0205 | moves |  |
| BYN2773 | CasesArity | live | BYN0301 | moves |  |
| BYN2774 | CasesNotConstant | live | BYN0302 | moves |  |
| BYN2775 | AssertNotBool | live | BYN0303 | moves | J: `assert` is a test construct here; could be 23xx types |
| BYN3104 | ManifestEquals | live | BYN0801 | moves |  |
| BYN1001 | Expected | live | BYN1000 | moves |  |
| BYN0002 | UnexpectedCharacter | live | BYN1001 | moves |  |
| BYN0015 | InvalidUtf8 | live | BYN1002 | moves | J: a file problem; could be 00xx files |
| BYN0001 | BidiControl | live | BYN1003 | moves |  |
| BYN0005 | IdentifierNotNfc | live | BYN1004 | moves |  |
| BYN0012 | ReservedKeyword | live | BYN1005 | moves |  |
| BYN0004 | UnterminatedComment | live | BYN1006 | moves |  |
| BYN1005 | MissingLineBreak | live | BYN1007 | moves |  |
| BYN0003 | UnterminatedString | live | BYN1011 | moves |  |
| BYN0006 | InvalidEscape | live | BYN1012 | moves |  |
| BYN0013 | InvalidUnicodeEscape | live | BYN1013 | moves |  |
| BYN0014 | UnescapedCloseBrace | live | BYN1014 | moves |  |
| BYN0016 | InterpolationTooDeep | live | BYN1015 | moves |  |
| BYN0007 | EmptyCharLiteral | live | BYN1021 | moves |  |
| BYN0008 | UnterminatedCharLiteral | live | BYN1022 | moves |  |
| BYN0009 | CharLiteralTooLong | live | BYN1023 | moves |  |
| BYN0010 | InvalidNumber | live | BYN1031 | moves |  |
| BYN0011 | SuffixOnHexOrBinary | live | BYN1032 | moves |  |
| BYN1004 | ExpectedMember | live | BYN1100 | moves |  |
| BYN1016 | ModifierNotAllowed | live | BYN1101 | moves |  |
| BYN1065 | ClauseOrder | live | BYN1102 | moves |  |
| BYN1053 | OneLineDeclarations | live | BYN1103 | moves |  |
| BYN1064 | PayloadNeedsName | live | BYN1104 | moves |  |
| BYN1003 | ExpectedType | live | BYN1110 | moves |  |
| BYN1067 | PointerOutsideExtern | live | BYN1111 | moves |  |
| BYN1012 | InvalidExpressionStatement | live | BYN1201 | moves |  |
| BYN1011 | InvalidAssignmentTarget | live | BYN1202 | moves |  |
| BYN1018 | BodyNeedsBraces | live | BYN1203 | moves |  |
| BYN1006 | UnlessWithElse | live | BYN1211 | moves |  |
| BYN1007 | UnlessNegated | live | BYN1212 | moves |  |
| BYN1022 | UnlessCompound | live | BYN1213 | moves |  |
| BYN1023 | UnlessNull | live | BYN1214 | moves |  |
| BYN1033 | UnlessLikelihood | live | BYN1215 | moves |  |
| BYN1008 | PostfixNotSimple | live | BYN1221 | moves |  |
| BYN1009 | PostfixChained | live | BYN1222 | moves |  |
| BYN1010 | Goto | live | BYN1231 | moves | J: foreign construct with no rewrite; could be 18xx input forms |
| BYN1015 | CStyleFor | live | BYN1232 | moves | J: same as Goto |
| BYN1002 | ExpectedExpression | live | BYN1300 | moves |  |
| BYN1013 | TernaryInCollection | live | BYN1301 | moves |  |
| BYN1014 | StackedCaseLabels | live | BYN1401 | moves |  |
| BYN1046 | PatternOutsideConst | live | BYN1402 | moves |  |
| BYN1051 | ExceptInCase | live | BYN1411 | moves |  |
| BYN1052 | ExceptNotPattern | live | BYN1412 | moves |  |
| BYN1069 | StatementAttribute | live | BYN1501 | moves |  |
| BYN2770 | UnknownAttribute | live | BYN1502 | moves | J: found by the checker; could be 20xx lookup |
| BYN1040 | SemicolonInput | live | BYN1801 | moves |  |
| BYN1041 | ElseOnNewLine | live | BYN1802 | moves |  |
| BYN1042 | OnNewLine | live | BYN1803 | moves |  |
| BYN1047 | BlockComment | live | BYN1804 | moves |  |
| BYN1017 | ParenthesizedCondition | live | BYN1811 | moves |  |
| BYN1019 | ForInputForm | live | BYN1812 | moves |  |
| BYN1070 | NegatedIsInput | reserved | BYN1813 | moves |  |
| BYN1043 | TypeNameOrder | live | BYN1821 | moves |  |
| BYN1044 | DeclarationKeywordOrder | live | BYN1822 | moves |  |
| BYN1045 | BracketAttribute | live | BYN1823 | moves |  |
| BYN1028 | DelegateDecl | live | BYN1824 | moves |  |
| BYN1060 | InterfaceGetInput | live | BYN1825 | moves |  |
| BYN1058 | RestInput | live | BYN1826 | moves |  |
| BYN1048 | CharInput | live | BYN1831 | moves |  |
| BYN1055 | FatArrowFunctionType | live | BYN1832 | moves |  |
| BYN1066 | PrefixPointerInput | live | BYN1833 | moves |  |
| BYN1021 | FieldInitEquals | live | BYN1841 | moves |  |
| BYN1057 | CastInput | live | BYN1842 | moves |  |
| BYN1068 | CompactFormatSpec | live | BYN1843 | moves |  |
| BYN1077 | SectionsBanner | live | BYN1901 | moves |  |
| BYN5103 | LineJoinIndent | live | BYN1902 | moves | J: layout lint filed under naming today; `bayan format` applies its fix |
| BYN1072 | GuardsPostfix | live | BYN1911 | moves |  |
| BYN1075 | NestingDepth | live | BYN1912 | moves |  |
| BYN1076 | FunctionsLength | live | BYN1913 | moves |  |
| BYN1074 | ConditionsNamed | live | BYN1921 | moves |  |
| BYN1078 | ConditionsPatterns | live | BYN1922 | moves |  |
| BYN1080 | OptionalsBind | live | BYN1923 | moves |  |
| BYN1073 | LambdasIt | live | BYN1931 | moves |  |
| BYN1079 | LiteralsEmpty | live | BYN1932 | moves |  |
| BYN1085 | ImportsQualified | live | BYN1941 | moves | J: could be 29xx (names lint); kept with the other `lints` knobs |
| BYN2001 | UndefinedName | live | BYN2000 | moves |  |
| BYN2002 | UnknownType | live | BYN2001 | moves |  |
| BYN2003 | UnknownMember | live | BYN2002 | moves |  |
| BYN2021 | UnknownParameter | live | BYN2003 | moves |  |
| BYN2019 | NotAValue | live | BYN2004 | moves |  |
| BYN2816 | InterfaceAsType | live | BYN2005 | moves |  |
| BYN2017 | InstanceMemberWithoutThis | live | BYN2011 | moves |  |
| BYN2018 | ThisOutsideMethod | live | BYN2012 | moves |  |
| BYN2029 | NestedIt | live | BYN2013 | moves |  |
| BYN2006 | DuplicateDeclaration | live | BYN2021 | moves |  |
| BYN2007 | Shadowing | live | BYN2022 | moves |  |
| BYN2011 | CircularAlias | live | BYN2031 | moves |  |
| BYN2012 | CircularConstant | live | BYN2032 | moves |  |
| BYN2034 | CircularFieldDefault | live | BYN2033 | moves |  |
| BYN2761 | RecursiveByValue | live | BYN2034 | moves |  |
| BYN2745 | EndlessInstantiation | live | BYN2035 | moves | J: could be 270x generics |
| BYN2004 | UnknownModule | live | BYN2101 | moves |  |
| BYN2010 | ImportCycle | live | BYN2102 | moves |  |
| BYN2032 | UnknownStdModule | live | BYN2103 | moves |  |
| BYN2033 | StdImportsPackage | live | BYN2104 | moves |  |
| BYN2035 | AmbiguousImportedType | live | BYN2105 | moves |  |
| BYN2005 | NotVisible | live | BYN2111 | moves |  |
| BYN2833 | InternalBuiltin | live | BYN2112 | moves |  |
| BYN2109 | MissingFields | live | BYN2201 | moves |  |
| BYN2110 | DuplicateFieldInit | live | BYN2202 | moves |  |
| BYN2108 | RequiredWithDefault | live | BYN2203 | moves |  |
| BYN2111 | LiteralWithConstructor | live | BYN2204 | moves |  |
| BYN2112 | NoConstructor | live | BYN2205 | moves |  |
| BYN2114 | NotAStruct | live | BYN2206 | moves |  |
| BYN2836 | NamespaceStructConstructed | plan (approvals branch) | BYN2207 | moves |  |
| BYN2202 | TypeMismatch | live | BYN2300 | moves |  |
| BYN2216 | BranchTypeMismatch | live | BYN2301 | moves |  |
| BYN2206 | InvalidCast | live | BYN2302 | moves |  |
| BYN2217 | CannotInferType | live | BYN2303 | moves |  |
| BYN2218 | NoTargetType | live | BYN2304 | moves |  |
| BYN2025 | VoidValue | live | BYN2305 | moves |  |
| BYN2225 | NotFormattable | live | BYN2306 | moves |  |
| BYN2203 | LiteralOutOfRange | live | BYN2311 | moves |  |
| BYN2204 | ConstantOverflow | live | BYN2312 | moves |  |
| BYN2205 | DivisionByZero | live | BYN2313 | moves |  |
| BYN2219 | NotConstant | live | BYN2314 | moves |  |
| BYN2229 | InvalidConstArray | live | BYN2315 | moves |  |
| BYN2024 | NestedOptional | live | BYN2321 | moves |  |
| BYN2027 | NullEquality | live | BYN2322 | moves | J: a spelling rule (`is null`); could be 28xx input form |
| BYN2210 | CoalesceNotOptional | live | BYN2323 | moves |  |
| BYN2211 | MemberOfOptional | live | BYN2324 | moves |  |
| BYN2234 | WhileLetNotOptional | live | BYN2325 | moves |  |
| BYN2237 | UnitStorageNotInteger | live | BYN2331 | moves |  |
| BYN2238 | InvalidUnitScale | live | BYN2332 | moves |  |
| BYN2239 | UnknownUnitSymbol | live | BYN2333 | moves |  |
| BYN2240 | UnitOnFloatLiteral | live | BYN2334 | moves |  |
| BYN2241 | DuplicateUnitSymbol | live | BYN2335 | moves |  |
| BYN2242 | MinutesNotMeters | live | BYN2336 | moves |  |
| BYN2244 | UnitFamilyMismatch | live | BYN2337 | moves |  |
| BYN3203 | BareLiteralForUnit | live | BYN2338 | moves |  |
| BYN3205 | CoarserUnitImplicit | live | BYN2339 | moves |  |
| BYN3204 | BareLiteralForDistinct | live | BYN2341 | moves |  |
| BYN2207 | BadUnaryOperand | live | BYN2401 | moves |  |
| BYN2208 | BadBinaryOperands | live | BYN2402 | moves |  |
| BYN2209 | StringConcatenation | live | BYN2403 | moves | J: a foreign spelling with a suggested rewrite; could be 28xx input form |
| BYN3219 | UnknownMutationOperator | live | BYN2404 | moves | J: could be 31xx mutability |
| BYN2212 | NotIndexable | live | BYN2411 | moves |  |
| BYN2201 | StringIndexer | live | BYN2412 | moves |  |
| BYN2213 | IndexOutOfRange | live | BYN2413 | moves |  |
| BYN2214 | FromEndOutsideIndex | live | BYN2414 | moves |  |
| BYN2215 | OpenRange | live | BYN2415 | moves |  |
| BYN3210 | IndexTypeMismatch | plan | BYN2416 | moves |  |
| BYN2221 | NotIterable | live | BYN2421 | moves |  |
| BYN2222 | ArrayLengthMismatch | live | BYN2422 | moves |  |
| BYN2223 | TupleNameMismatch | live | BYN2423 | moves |  |
| BYN2235 | SpreadNotSequence | live | BYN2424 | moves |  |
| BYN2236 | MapLiteralMixed | live | BYN2425 | moves |  |
| BYN2785 | MapSlotNoDefault | live | BYN2426 | moves | J: a collection API rule; could be 32xx ownership |
| BYN3211 | RowNotFlat | plan | BYN2427 | moves | J: `Row` derive rule; could be 22xx structs |
| BYN3212 | ExceptOnNonSequence | plan | BYN2428 | moves |  |
| BYN2760 | InvalidMapKey | live | BYN2431 | moves |  |
| BYN2831 | KeyPartNotHashable | live | BYN2432 | moves |  |
| BYN2832 | StringNotSymbol | live | BYN2433 | moves | J: a conversion; could be 230x |
| BYN2301 | MissingArgument | live | BYN2501 | moves |  |
| BYN2302 | TooManyArguments | live | BYN2502 | moves |  |
| BYN2303 | DuplicateArgument | live | BYN2503 | moves |  |
| BYN2304 | PositionalAfterNamed | live | BYN2504 | moves |  |
| BYN2305 | ArgumentMustBeNamed | live | BYN2505 | moves |  |
| BYN2306 | ArgumentModifierMismatch | live | BYN2506 | moves |  |
| BYN2220 | NotCallable | live | BYN2511 | moves |  |
| BYN2820 | LambdaArity | live | BYN2512 | moves |  |
| BYN2823 | MemberNotLambda | live | BYN2513 | moves |  |
| BYN2824 | NotAFunctionValue | live | BYN2514 | moves |  |
| BYN3213 | OverlappingOverloads | reserved | BYN2521 | moves |  |
| BYN3215 | AmbiguousOverloadReference | reserved | BYN2522 | moves |  |
| BYN2700 | UnknownUnionVariant | live | BYN2601 | moves |  |
| BYN2701 | DuplicateUnionVariant | live | BYN2602 | moves |  |
| BYN2702 | EmptyUnion | live | BYN2603 | moves |  |
| BYN2705 | VariantNeedsPayload | live | BYN2604 | moves |  |
| BYN2706 | VariantHasNoPayload | live | BYN2605 | moves |  |
| BYN2704 | PayloadNeedsPattern | live | BYN2606 | moves |  |
| BYN2703 | VariantPatternArity | live | BYN2607 | moves |  |
| BYN2709 | UnionValueNotInteger | live | BYN2611 | moves |  |
| BYN2710 | UnionValueOnPayload | live | BYN2612 | moves |  |
| BYN2711 | DuplicateUnionValue | live | BYN2613 | moves |  |
| BYN2228 | UnknownVariant | live | BYN2621 | moves |  |
| BYN2227 | AmbiguousVariant | live | BYN2622 | moves |  |
| BYN2720 | UnknownEnumMember | live | BYN2631 | moves |  |
| BYN2721 | DuplicateEnumMember | live | BYN2632 | moves |  |
| BYN2722 | EmptyEnum | live | BYN2633 | moves |  |
| BYN2723 | EnumArgumentNotConstant | live | BYN2634 | moves |  |
| BYN2724 | InvalidEnumParameter | live | BYN2635 | moves |  |
| BYN2023 | WrongTypeArgumentCount | live | BYN2701 | moves |  |
| BYN2742 | GenericArgumentCount | live | BYN2702 | moves | J: same message as BYN2023; merging the two into 2701 is the owner's call |
| BYN2740 | CannotInferTypeArgument | live | BYN2703 | moves |  |
| BYN2741 | ConflictingTypeArgument | live | BYN2704 | moves |  |
| BYN2743 | TypeParameterOperator | live | BYN2705 | moves |  |
| BYN2744 | TypeParameterMember | live | BYN2706 | moves |  |
| BYN2804 | NotAnInterface | live | BYN2711 | moves |  |
| BYN2801 | MissingInterfaceMember | live | BYN2712 | moves |  |
| BYN2802 | InterfaceMemberMismatch | live | BYN2713 | moves |  |
| BYN2803 | MissingAssociatedType | live | BYN2714 | moves |  |
| BYN2805 | DuplicateConformance | live | BYN2715 | moves |  |
| BYN2814 | RefThisMismatch | live | BYN2716 | moves | J: could be 311x ref this |
| BYN2806 | ConstraintMember | live | BYN2721 | moves |  |
| BYN2807 | ConstraintNotSatisfied | live | BYN2722 | moves |  |
| BYN2812 | WhereUnknownParameter | live | BYN2723 | moves |  |
| BYN2808 | NotDynSafe | live | BYN2731 | moves |  |
| BYN2813 | DynReadonlyMutation | live | BYN2732 | moves | J: could be 31xx mutability |
| BYN2230 | RenamedMember | live | BYN2801 | moves |  |
| BYN2031 | ToStringCall | live | BYN2802 | moves |  |
| BYN2243 | RetiredDoubleSuffix | live | BYN2803 | moves | J: name says retired but status is live; an input form only if it has a rewrite |
| BYN2028 | SameTypeShadowing | live | BYN2901 | moves |  |
| BYN2834 | ShadowsCoreType | plan (approvals branch) | BYN2902 | moves |  |
| BYN2835 | ShadowsImportedType | plan (approvals branch) | BYN2903 | moves |  |
| BYN2101 | MissingInitializer | live | BYN3001 | moves |  |
| BYN2102 | UseBeforeAssign | live | BYN3002 | moves |  |
| BYN2103 | OutNotAssigned | live | BYN3003 | moves |  |
| BYN2104 | ImmutableAssignment | live | BYN3100 | moves |  |
| BYN2105 | ReadonlyField | live | BYN3101 | moves |  |
| BYN2106 | MutateTemporary | live | BYN3102 | moves |  |
| BYN3216 | FieldWriteOutside | live | BYN3103 | moves |  |
| BYN2115 | MutatesWithoutRefThis | live | BYN3111 | moves |  |
| BYN2107 | GetterMutates | live | BYN3112 | moves |  |
| BYN2117 | RefThisNotFirst | live | BYN3113 | moves |  |
| BYN2116 | RefThisOnOperator | reserved | BYN3114 | moves |  |
| BYN2781 | UseAfterMove | live | BYN3201 | moves |  |
| BYN2782 | CannotMove | live | BYN3202 | moves |  |
| BYN2780 | ImplicitCopy | live | BYN3203 | moves |  |
| BYN2784 | CopyUniqueElement | live | BYN3204 | moves |  |
| BYN2788 | TakeUnsupported | live | BYN3205 | moves |  |
| BYN3209 | UniqueConst | live | BYN3206 | moves |  |
| BYN2226 | NotDisposable | live | BYN3207 | moves | J: `using` owns memory; could be 23xx types |
| BYN2789 | SwitchMoveSubject | live | BYN3211 | moves |  |
| BYN2790 | OwningPatternOverlap | live | BYN3212 | moves |  |
| BYN2791 | OwningBindingMutatedInGuard | live | BYN3213 | moves |  |
| BYN3001 | BorrowField | live | BYN3301 | moves |  |
| BYN2708 | BorrowPayload | live | BYN3302 | moves |  |
| BYN3002 | BorrowOutlivesSource | live | BYN3303 | moves |  |
| BYN3003 | BorrowReturned | live | BYN3304 | moves |  |
| BYN3004 | ModifiedWhileBorrowed | live | BYN3305 | moves |  |
| BYN3006 | MovedWhileBorrowed | live | BYN3306 | moves |  |
| BYN2783 | MutateBorrow | live | BYN3307 | moves |  |
| BYN3005 | RefAndValue | live | BYN3308 | moves |  |
| BYN3214 | RestEscapes | live | BYN3309 | moves |  |
| BYN2821 | CannotCapture | live | BYN3311 | moves |  |
| BYN2825 | BorrowedClosureStored | reserved | BYN3312 | moves |  |
| BYN3201 | UnusedValue | live | BYN3401 | moves |  |
| BYN2311 | NeverReassignedVar | live | BYN3901 | moves |  |
| BYN2310 | SpanParameterNeverWritten | live | BYN3902 | moves |  |
| BYN2401 | MissingReturn | live | BYN4001 | moves |  |
| BYN2402 | MissingReturnValue | live | BYN4002 | moves |  |
| BYN2403 | ReturnValueInVoid | live | BYN4003 | moves |  |
| BYN2404 | NeverReturns | live | BYN4004 | moves |  |
| BYN2406 | JumpOutsideLoop | live | BYN4011 | moves |  |
| BYN2407 | ContinueSwitch | live | BYN4012 | moves |  |
| BYN2408 | LabelNotOnLoop | live | BYN4013 | moves |  |
| BYN2020 | UnknownLabel | live | BYN4014 | moves |  |
| BYN2410 | NonExhaustive | live | BYN4100 | moves |  |
| BYN2409 | DuplicateDefault | live | BYN4101 | moves |  |
| BYN2411 | PatternMismatch | live | BYN4102 | moves | J: a type mismatch inside a pattern; could be 230x |
| BYN2412 | ExtensibleNeedsFallback | live | BYN4103 | moves |  |
| BYN1071 | SwitchExpressionNeedsElse | reserved | BYN4104 | moves |  |
| BYN2603 | UndeclaredError | live | BYN4201 | moves |  |
| BYN2607 | PublicInferredFails | live | BYN4202 | moves |  |
| BYN2608 | NotAnErrorSet | live | BYN4203 | moves |  |
| BYN2609 | EmptyErrorSet | live | BYN4204 | moves |  |
| BYN3202 | DuplicateErrorCase | live | BYN4205 | moves |  |
| BYN2602 | UnhandledFailure | live | BYN4300 | moves |  |
| BYN2604 | PropagateFromInfallible | live | BYN4301 | moves |  |
| BYN2605 | NothingToHandle | live | BYN4302 | moves |  |
| BYN1054 | TryCoversMore | live | BYN4303 | moves |  |
| BYN2611 | CatchBlockCompletes | live | BYN4401 | moves |  |
| BYN2601 | TryInDefer | live | BYN4501 | moves |  |
| BYN2610 | JumpOutOfDefer | live | BYN4502 | moves |  |
| BYN2606 | ErrdeferWithoutFails | live | BYN4503 | moves |  |
| BYN2614 | OnPanicPlacement | live | BYN4601 | moves |  |
| BYN2612 | PanicHandlerRestricted | live | BYN4602 | moves |  |
| BYN2613 | PanicHandlerReads | live | BYN4603 | moves |  |
| BYN2615 | PanicHandlerReadsMoved | live | BYN4604 | moves | J: a move problem; could be 32xx |
| BYN1056 | ReturnErrorInput | live | BYN4801 | moves |  |
| BYN1031 | FailsShorthand | live | BYN4802 | moves |  |
| BYN1029 | ErrorSetPipe | live | BYN4803 | moves |  |
| BYN1025 | CatchBinding | live | BYN4804 | moves |  |
| BYN1020 | ErrdeferInput | live | BYN4805 | moves |  |
| BYN2405 | UnreachableCode | live | BYN4901 | moves | J: 0017 example puts reachability in 40xx; it is a warning, so 49xx here |
| BYN2712 | WildcardOnLocalUnion | live | BYN4902 | moves |  |
| BYN2233 | UnlikelyOnErrorReturn | plan | BYN4903 | moves |  |
| BYN5002 | StateMemberMutates | live | BYN5002 | same |  |
| BYN5003 | TryWrongReturn | live | BYN5003 | same |  |
| BYN5007 | LogLevelAsVerb | live | BYN5011 | moves |  |
| BYN5009 | ParticleAsMemberName | live | BYN5012 | moves |  |
| BYN5010 | EventOnPrefix | plan | BYN5013 | moves |  |
| BYN5004 | ParticleRequired | live | BYN5101 | moves |  |
| BYN5005 | ArgumentNeedsParticle | live | BYN5102 | moves |  |
| BYN5006 | ParameterNeedsParticle | live | BYN5103 | moves |  |
| BYN5008 | UnknownParticle | live | BYN5104 | moves |  |
| BYN5013 | RepeatedParticle | live | BYN5105 | moves |  |
| BYN2008 | TypeCasing | live | BYN5201 | moves |  |
| BYN2009 | ValueCasing | live | BYN5202 | moves |  |
| BYN2800 | InterfaceName | live | BYN5203 | moves |  |
| BYN5101 | NounOnMutator | live | BYN5901 | moves |  |
| BYN5102 | BoolWithoutPrefix | live | BYN5902 | moves |  |
| BYN5106 | DoerWithoutVerb | live | BYN5903 | moves |  |
| BYN5107 | InstrumentChangesThis | live | BYN5904 | moves |  |
| BYN5001 | ParticipleChangesThis | live | BYN5905 | moves | J: Q1319 option (a): becomes a public-API lint. Under option (b) every 50xx naming check moves to 59xx |
| BYN5104 | NumberAgreement | live | BYN5911 | moves |  |
| BYN5105 | CountName | live | BYN5912 | moves |  |
| BYN5014 | UnknownWord | live | BYN5921 | moves |  |
| BYN6002 | EffectNotDeclared | live | BYN6001 | moves |  |
| BYN6003 | UnknownEffect | live | BYN6002 | moves |  |
| BYN6004 | CapabilityExceeded | live | BYN6003 | moves |  |
| BYN6005 | EffectBoundExceeded | live | BYN6004 | moves |  |
| BYN6014 | ParameterEffectNotDeclared | plan (approvals branch) | BYN6005 | moves |  |
| BYN6007 | UnknownHandler | live | BYN6101 | moves |  |
| BYN3217 | BorrowCrossesFiber | reserved | BYN6201 | moves | J: a borrow across a fiber; could be 33xx borrows |
| BYN3220 | UsedWhileFiberBorrows | plan | BYN6202 | moves | J: a borrow across a task; could be 33xx borrows |
| BYN6009 | SpawnOutsideScope | plan | BYN6203 | moves |  |
| BYN6010 | SpawnFailureLost | plan | BYN6204 | moves |  |
| BYN6011 | CountBelowOne | plan | BYN6205 | moves |  |
| BYN1083 | UnknownIoDirective | live | BYN6301 | moves | J: a directive; could be 15xx attributes and directives |
| BYN1084 | IoDirectiveMisplaced | live | BYN6302 | moves | J: same as BYN1083 |
| BYN6001 | NoallocRemoved | live | BYN6801 | moves |  |
| BYN6006 | ContextBlockInput | live | BYN6802 | moves |  |
| BYN1081 | AsyncAwaitInput | live | BYN6803 | moves |  |
| BYN1082 | IoThreadedInput | live | BYN6804 | moves |  |
| BYN1088 | ProvideAllocatorForm | plan (approvals branch) | BYN6805 | moves |  |
| BYN7001 | WrongState | live | BYN7001 | same |  |
| BYN7002 | PayloadNotInState | live | BYN7002 | same |  |
| BYN7004 | StateSwitchNotExhaustive | live | BYN7004 | same | J: an exhaustiveness rule; could be 41xx switch |
| BYN7005 | StateLiteralNeedsState | live | BYN7005 | same |  |
| BYN7007 | UnknownState | live | BYN7007 | same |  |
| BYN7008 | StateShadowsStatic | live | BYN7008 | same |  |
| BYN7011 | BecomesOnRefParameter | live | BYN7011 | same |  |
| BYN7012 | AssignmentChangesState | live | BYN7012 | same |  |
| BYN7013 | FinalStateNotReached | reserved | BYN7013 | same |  |
| BYN7003 | BecomeUndeclared | live | BYN7014 | moves |  |
| BYN7009 | MissingBecome | live | BYN7015 | moves |  |
| BYN7010 | BecomesNeedsRef | live | BYN7016 | moves |  |
| BYN2320 | RequiresNotBool | live | BYN7101 | moves |  |
| BYN2321 | RequiresViolated | live | BYN7102 | moves |  |
| BYN3206 | RuleTargetNotField | live | BYN7103 | moves |  |
| BYN3218 | RequiresMixesFields | live | BYN7104 | moves |  |
| BYN3207 | LiteralNeedsTry | live | BYN7105 | moves |  |
| BYN3208 | CheckedFieldAssignment | live | BYN7106 | moves | J: could be 31xx mutability |
| BYN6008 | ExpectsNotPure | plan | BYN7201 | moves | J: purity rule on a contract; could stay 60xx effects |
| BYN7006 | SingleStateInline | live | BYN7801 | moves |  |
| BYN1059 | StateLineInput | live | BYN7802 | moves |  |
| BYN1061 | ReceiverWithoutState | live | BYN7803 | moves |  |
| BYN1050 | RequiresValue | live | BYN7811 | moves |  |
| BYN1063 | RequiresOnFunction | live | BYN7812 | moves |  |
| BYN5011 | ExpectsSingleParameter | live | BYN7901 | moves |  |
| BYN8001 | MissingBecause | live | BYN8001 | same |  |
| BYN2787 | TrustReason | live | BYN8002 | moves |  |
| BYN2786 | UntrustedSink | live | BYN8101 | moves |  |
| BYN8006 | ExpectsReadsUntrusted | live | BYN8102 | moves |  |
| BYN8003 | SinkNeedsType | plan | BYN8103 | moves |  |
| BYN8004 | - | reserved | BYN8104 | moves |  |
| BYN8002 | SecretInDerivation | plan | BYN8201 | moves |  |
| BYN8005 | SqlArgumentCount | plan | BYN8301 | moves |  |
| BYN1062 | TrustInput | live | BYN8801 | moves |  |
| BYN4001 | CCompilerRejected | live | BYN9001 | moves |  |
| BYN4002 | ErrorNodeReachedLowering | live | BYN9002 | moves |  |
| BYN4003 | NoSuspendingClock | live | BYN9101 | moves | J: a target limit; could be 6xxx concurrency |
| BYN6012 | SuspendOnWasm | plan | BYN9102 | moves | J: could be 6xxx concurrency |
| BYN2022 | Unsupported | live | BYN9200 | moves |  |
| BYN2809 | DynByValue | live | BYN9201 | moves |  |
| BYN2810 | StaticAbstract | live | BYN9202 | moves |  |
| BYN2811 | ExtensionConformance | live | BYN9203 | moves |  |
| BYN2815 | NonStructConformance | live | BYN9204 | moves |  |
| BYN2822 | FunctionTypeNotHere | live | BYN9205 | moves |  |
| BYN2830 | HashMapNotSupported | live | BYN9206 | moves |  |
| BYN6013 | WorkersNotOne | plan | BYN9207 | moves | J: phase-1 limit; could be 62xx tasks |

Retired codes, no new number (tombstones in the alias table): BYN1030, BYN1032, BYN1049, BYN2026, BYN2113, BYN2224, BYN2307, BYN2322, BYN2707, BYN2762.

Notes on the mapping:
- 7xxx keeps 7001, 7002, 7004, 7005, 7007, 7008, 7011, 7012, 7013 and 8001 keeps its number. 5002 and 5003 keep theirs. Only 3 typestate codes move inside 70xx (7003→7014, 7009→7015, 7010→7016).
- **Recommendation:** merge BYN2023 and BYN2742 into one code (2701), since they share a message. The table keeps both until the owner decides.

## 4. Migration cost (measured with `git grep` on `dev`)

| Measure | Count |
|---|---|
| Codes that move (live, plan, reserved; the approvals-branch 5 included) | 364 of 376; 12 keep their number |
| New numbers that equal an old number meaning a different code | 118 (1xxx 17, 2xxx 68, 3xxx 17, 4xxx 3, 5xxx 7, 6xxx 5, 8xxx 1); list in `tmp/codes/work/coll.txt` |
| Files on `dev` that mention any `BYN####` | 30,492 (139,003 occurrences) |
| Files that mention at least one moving code | 30,212 |
| `tests/cases/diag/` goldens that change | 873 of 1,006 `.diag` files, plus 142 `.byn` sources that name a code |
| Other golden trees that change | `lex` 19,014 (9,504 `.tokens`, 9,510 `.json`), `sem` 3,591, `cli` 2,478, `emit-c` 1,919, `inputs` 832, `parse` 226, `style` 33, `manifest` 17, `run` 12; `tests/parity` 247 |
| `docs/diagnostics/` pages to rename | 340 of 361 (the other 21: 10 retired, 11 identity) |
| Site pages (`site/content/`) | 47 |
| Other docs | `docs/specs` 94, `docs/revisions` 27, top-level `docs/*.md` 26 (spec: 604 occurrences, grammar: 268), `docs/laws` 14, `docs/plans` 12, `docs/audits` 12, `docs/decisions` 10, `docs/export` 5 |
| Compiler and tools | `src/semantics` 63, `src/parser` 30, `src/driver` 25 (`diagdocs.byn`: 772 occurrences, the `bayan explain` text), `src/lexer` 6, `src/emitter` 6; `bootstrap/bayan.c` (1,216 occurrences; the C seed); `editors/language-server` 8; 22 files under `scripts/` and `tools/` (including `scripts/ci/diagnostic-codes.test.sh`, `scripts/docs/gen-diagnostics.sh`, `scripts/docs/data/csharp-facts.tsv`) |
| `@allow(BYN####)` in source | 78 files (69 × BYN2230, 12 × BYN5102, 2 × BYN5012); 54 of them in `tests/cases/cli`, 4 in `tests/cases/inputs`, 3 in `tests/cases/style`, 3 in `tests/parity`, 3 site pages, 2 in `src/driver` |
| `lints` knobs in `package.byn` | Keyed by name (`guards.postfix`, …), not by code: no alias needed |

**Logic tied to number ranges:** `scripts/ci/diagnostic-codes.test.sh` checks only the `BYN[0-9]{4}` format. Several comments assume the old ranges: `src/semantics/compile.byn:504` ("no BYN0xxx/BYN1xxx warning", which is false under the proposal: 19xx lints are Notes), `src/semantics/naming.byn:204` (50xx/51xx), and `src/parser/codes.byn:1–6` and `src/semantics/codes.byn:1–4` (table headers). The table split (lexer, parser, semantics) is by phase, not number, so no code path branches on the number. Verify with a test run after the change.

**Is a compatibility alias needed?**
- The grep found no suppression logic for `@allow(BYN####)` in `src/`: `src/parser/decls.byn:407` checks only that `because` is present. So an old code in `@allow` changes no behavior today. That is inferred from grep, not from running the compiler.
- Spec §3 (line 725) documents `@allow(BYN5102)`. Once suppression is built, old numbers in user source would matter.
- The 118 collisions mean an old number cannot always be resolved without knowing its era: `bayan explain BYN1001` would be ambiguous.
- **Recommendation:** for `@allow` and `bayan explain`, no number-level alias. Instead publish the old→new table (this mapping) as a page, and keep old docs URLs as redirects (paths are distinct, so redirects have no collision problem). Alternatively, a lookup that applies only under the old edition. Either way, the project is pre-1.0 (0.4.4-dev) and 0017 step 5 freezes codes at 1.0.

## 5. Q1319 under the proposal

Q1319 asks which BYN50xx naming codes become public-API lints (L9, approvals branch). Under the proposal, public-API naming lints are exactly 59xx. Everything in 50xx, 51xx and 52xx applies to all code.

| Old | Rule | Under option (a), the conservative one in force | Under option (b) |
|---|---|---|---|
| BYN5001 | `-ed` member changes `this` | **BYN5905**, public-API lint | BYN5905 |
| BYN5002 | `isX` member mutates | BYN5002, error on all code | 59xx lint |
| BYN5003 | `tryX` return shape | BYN5003, error on all code | 59xx lint |
| BYN5007 | `Log.level` used as a verb | BYN5011, error on all code | 59xx lint |
| BYN5009 | particle used as a member name | BYN5012, error on all code | 59xx lint |
| BYN5010 (plan) | `on` prefix on a stored function | BYN5013, error on all code | 59xx lint |
| BYN5101–5107 | word-class lints | already lints: BYN5901–5904, 5911, 5912 (5103 leaves naming for BYN1902) | same |
| BYN5014 | unknown word | already a warning: BYN5921 | same |

**Recommendation:** option (a). BYN5002 and BYN5003 guard derived forms (`isX`, `tryX`), which revision 0005 and spec §5.2 make structural, so they stay on all code. Under (a) the public-API lints by new number are **BYN5901–5905, BYN5911, BYN5912, BYN5921**, and only BYN5905 is a change of kind. Writing it in requires amending spec §5.2 and Appendix A to replace "BYN51xx" with "BYN59xx". That needs the owner (Appendix A is settled).
