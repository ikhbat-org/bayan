# Decision 037: the review of the open-questions log

Status: resolved by agreement of three reviewers (Fable, Neon, the lead session) or by the owner; the owner may reverse any row
Release: 0.5.9
Sources: `docs/bayan-questions.md`; the reviews of 2026-12-26 (`tmp/q-review/`, not in git); decision 036

176 entries judged: 172 resolved (81 done, 42 accepted as built, 38 agreed with work or a text change, 4 being fixed in 0.5.9, 7 answered by the owner), 4 left open.
Q1375–Q1378 were first left open; Neon judged them later on 2026-12-26, agreeing with Fable and the lead.
`#1`, `#2` are the first and second entry of a number that has two. "Done" rests on the spec, source or a test, or on the
entry's own record; porting notes about the removed C# compiler are done as obsolete. Entries stay in the log until the
owner has read this.

## The owner's answers, 2026-12-26

Rows with state `owner`, and Q1439. Q1161 replaces decision 036 row 43 (two columns), and Q60 replaces the later half of
its row 4. The owner also asked for Neon's three extensions in 0.6 and to see their sizes first: Q66 and Q1381 (2), (3)
are queued as pending that choice.

## Left open

| Entry | Why |
|---|---|
| Q473 | reviewers disagree: porting note, or fix parent spans |
| Q1099 | reviewers disagree: internal note, or remove the duplicated `t10Big*` |
| Q1243 | not confirmed: the BYN2104 help `write a + 1w` is still only planned |
| Q1407 | reviewers disagree: whether `string` and floats stay ordered types |

## Resolved

| Entry | State | Release | Verdict |
|---|---|---|---|
| Q60 | owner | 0.6 | program arguments and file contents are never marked `Untrusted`; lint the sinks |
| Q64 | done | none | `take()` on `List`, `Map`, `StrBuf` and their optionals; no `take()` on a `unique struct` |
| Q66 | owner | none | a documented limit for now; extending the checker is 0.6, pending the owner's choice in the extensions digest |
| Q68 | accepted | none | keep the statement as written |
| Q69 | accepted | none | keep `move` as a prefix |
| Q70 | accepted | none | keep guard mutations refused |
| Q78 | accepted | later | keep per-local loans; more precision only where an app needs it |
| Q81 | agreed, queued | later | `Diagnostic.Related` is built; converting the "on line n" labels is queued |
| Q114 | done | none | `asSpan()` is gone; a write through a `let` list's `span` is BYN2106 |
| Q160 | done | none | `extern` declarations are accepted |
| Q342 | accepted | later | keep rejecting at the call (BYN7012) |
| Q344 | accepted | none | keep BYN2208 |
| Q364 | accepted | none | named functions as values, as built |
| Q365 | done | none | lifted name shown as is |
| Q366 | done | none | additive `captures` field |
| Q367 | done | none | lambda lifetime built |
| Q370 | done | none | nested shadowing stays BYN2007 |
| Q371 | done | none | one ordered `Map`; `HashMap` is BYN2830 |
| Q415 | done | none | test note, nothing to decide |
| Q430 | done | none | `--package` exists |
| Q431 | agreed, queued | 0.6 | allow `geo.Spot { … }`; the other porting notes are obsolete |
| Q450 | done | none | obsolete: the shims are gone |
| Q460 | done | none | obsolete: the stand-ins are gone |
| Q461 | done | none | porting note, C# compiler removed |
| Q463 | done | none | porting note; keep the empty span |
| Q470 | done | none | obsolete: the stand-ins are gone |
| Q471 | accepted | later | `reparseConstant` works; nothing to build |
| Q475 | done | none | resolved 2026-11-08 |
| Q476 | done | none | obsolete |
| Q485 | done | none | obsolete: the stand-in is gone |
| Q490 | done | none | test-tool note |
| Q491 | done | none | obsolete C# harness |
| Q496 | done | none | test-corpus note |
| Q520 | agreed, queued | 0.6 | build module-level `public const` (as Q1316) |
| Q522 | done | none | porting note |
| Q544 | done | none | process note |
| Q547 | done | none | fixed: `bigToF32` |
| Q550 | owner | none | keep ASCII until someone writes such names |
| Q551 | done | none | porting note |
| Q552 | done | none | porting note |
| Q562 | done | none | stale: `isUnique` is real |
| Q605 | done | none | porting note |
| Q606 | done | none | obsolete C# oracle |
| Q607 | done | none | obsolete |
| Q608 | done | none | note |
| Q609 | done | none | note |
| Q645 | done | none | note |
| Q703 | done | none | porting note |
| Q720 | done | none | stale: `membersDeclared` is real |
| Q1007 | done | none | stale: a `const` from `Target.os` is BYN2219 and `comptime if` covers the need |
| Q1094 | done | none | obsolete: C# comparison removed |
| Q1156 | done | none | compiler internal, built |
| Q1160 | accepted | later | `series` takes `until:` only |
| Q1161 | owner | later | `Period` maps to Postgres `interval`, rejecting a non-zero time part on read; replaces decision 036 row 43 |
| Q1219 | done | none | obsolete with the C# compiler |
| Q1240 | agreed, queued | later | step the civil date, then resolve the zone (with dates) |
| Q1241 | agreed, queued | later | the earlier midnight (with dates) |
| Q1242 | accepted | later | no other range labels until needed |
| Q1272 | done | none | BYN7103 and BYN7104 (BYN2320 and BYN2321 before 0.5.9) name the clause, `expects` or `requires` (spec 038 T8) |
| Q1278 | done | none | the format landed (2b80105c71) and stayed |
| Q1279 | accepted | none | keep the fixed 60 |
| Q1280 | agreed, queued | 0.6 | allow a trailing comma in parameter lists |
| Q1281 | accepted | none | the formatter inserts no blank lines |
| Q1284 | done | none | one kind per run; `out/test/results.json` |
| Q1285 | done | none | record |
| Q1286 | done | none | record |
| Q1287 | being fixed in 0.5.9 | 0.5.9 | being fixed |
| Q1288 | accepted | later | build only if a measurement says so |
| Q1289 | accepted | none | keep rejecting temporaries |
| Q1306 | accepted | later | keep the strict cache rule |
| Q1310 | done | none | record |
| Q1311 | done | none | decided 2026-12-06 and built |
| Q1312 | done | none | built in 0.5.9: an own-name label compiles |
| Q1313 | agreed, queued | 0.6 | `core.Symbol` in source, with user names hiding built-ins |
| Q1314 | done | none | BYN1094 |
| Q1315 | done | none | BYN2836 |
| Q1316 | agreed | 0.6 | `sort` is built; module-level `public const` is queued, spec marked |
| Q1317 | done | none | built: `let b = a` on an `Arena` is BYN2780 |
| Q1319 | done | none | built: BYN5001 |
| Q1321 | done | none | answered (a) |
| Q1322 | accepted | none | no CPU-tuned download |
| Q1323#1 | accepted | none | end of a field-path narrowing, as built |
| Q1323#2 | accepted | none | keep the error at the use |
| Q1324 | done | none | written order, in spec |
| Q1326 | done | none | built: the chunk shape |
| Q1327 | done | none | `else if let` yes, `if unlikely let` no; as built |
| Q1328 | agreed, queued | 0.6 | also look beside the `bayan` binary |
| Q1329 | agreed, queued | 0.6 | `@cases` reads any constant list, tests only |
| Q1330 | done | none | built: `--only` over `@nightly` alone fails |
| Q1331 | accepted | none | as built; widen on request |
| Q1332 | done | none | built: a constant that does not fit is BYN2203 |
| Q1333 | agreed, queued | 0.6 | `saturatingFrom` accepts integers |
| Q1334 | done | none | built: `dyn (A -> B)` |
| Q1335 | agreed | 0.5.9 | as built; `bayan deps` row added to spec §21 |
| Q1340 | accepted | none | keep the 32-bit constant rule |
| Q1341 | done | none | built: `T*?` |
| Q1360 | accepted | none | leak report as built |
| Q1365 | done | none | built |
| Q1366 | done | none | built |
| Q1367 | accepted | none | `@sendable` on generics as built |
| Q1368 | accepted | none | doctest rules as built |
| Q1369 | accepted | none | same 32-bit rule |
| Q1370 | done | none | built |
| Q1371 | done | none | built |
| Q1372 | agreed, queued | 0.6 | element diff for fixed arrays, with lists |
| Q1373 | agreed, queued | 0.6 | more property generators; save failures |
| Q1374 | agreed, queued | 0.6 | byte fuzzing; save and replay findings |
| Q1375 | accepted | none | `fromF64` keeps exactly `digits` places and traps when they do not fit |
| Q1376 | agreed, queued | 0.6 | `dec(x)` on a float: help text only, no fix-it |
| Q1377 | agreed, queued | 0.6 | whole-number literals adopt `dec` |
| Q1378 | agreed, queued | 0.6 | the details are accepted as built; add `{d, digits: n}` |
| Q1380#1 | agreed, queued | 0.6 | `StrBuf` leak is an open defect, fixed through spec 033 |
| Q1380#2 | done | none | narrowing note to the entry above |
| Q1381 | owner | none | the guards stay for now; lifting two is 0.6, pending the owner's choice in the extensions digest |
| Q1383 | done | none | built |
| Q1384 | agreed | later | constants per target later, types no; spec §12.4 says so |
| Q1385 | accepted | none | keep BYN2906 |
| Q1386 | agreed, queued | later | `comptime if` editor features are later work |
| Q1388 | accepted | none | `env` |
| Q1389 | accepted | none | callback registry names as built |
| Q1390 | agreed, queued | 0.6 | add append mode (exclusive create is built) |
| Q1391 | done | none | built |
| Q1392 | done | none | built |
| Q1393 | done | none | built: `where` and `select` copy at once |
| Q1394 | done | none | built: BYN2876 |
| Q1395 | done | none | closed, superseded by spec §18.1 |
| Q1396#1 | accepted | none | `dyn F` stays `Owned<dyn I_F>` |
| Q1396#2 | accepted | later | keep BYN2022 |
| Q1397 | done | none | built |
| Q1398 | done | none | answered (a), decision 035 |
| Q1399 | agreed, queued | 0.6 | remaining temporary leaks: open defect |
| Q1400 | agreed, queued | 0.6 | open defect: non-fresh returns and strings in containers leak |
| Q1401 | agreed, queued | 0.6 | open defect: `(move x) switch` and non-plain `switch` results leak |
| Q1402 | agreed | none | as built; unchecked cross-thread `wake()` added to Known holes |
| Q1403 | agreed, queued | 0.6 | Windows helper thread for `Io.Hosted` |
| Q1404 | accepted | none | keep, decision 035 |
| Q1405 | accepted | none | keep, decision 035 |
| Q1406 | agreed, queued | 0.6 | build `Signals.open` on Windows |
| Q1408 | done | none | built: dialect flags without `--mode` |
| Q1409 | done | none | answered: `bayan cc` stays C only |
| Q1410 | agreed, queued | later | decided (decision 035); split C as the debug default is not built |
| Q1411 | done | none | built on Windows |
| Q1412 | accepted | none | leak check in tests and gates only |
| Q1413 | agreed, queued | 0.6 | open defect: `Result`, error payload and `dyn` cycles still recurse |
| Q1414 | done | none | fixed |
| Q1415 | done | none | fixed |
| Q1416 | done | none | fixed |
| Q1417 | done | none | fixed |
| Q1418 | done | none | fixed |
| Q1419 | agreed, queued | 0.6 | `--link-object` on `run`, `test`, `dist`; a `package.byn` field later |
| Q1420 | being fixed in 0.5.9 | 0.5.9 | the rest (use of `this` after it is handed on) is being fixed |
| Q1421 | accepted | none | leave it to the caller |
| Q1422 | accepted | none | `try` covers `with` |
| Q1423 | agreed, queued | 0.6 | spelling accepted; same-file rename to succeed everywhere |
| Q1424 | accepted | none | exclusive create and `Fs.syncDirectory` as built |
| Q1425 | done | none | built |
| Q1426 | accepted | none | links and `Fs.info` as built |
| Q1427 | agreed, queued | later | names accepted; `followingLinks: false` later |
| Q1428 | accepted | none | `Fs.clone` as built (Neon's Linux and ReFS clone not agreed) |
| Q1429 | accepted | none | Unicode default title case |
| Q1430 | owner | 0.6 | lint ASCII `uppercased`/`lowercased` on non-literal text |
| Q1431 | accepted | later | keep D144; canonical matching later if asked |
| Q1432 | accepted | none | follow the Unicode Standard |
| Q1433 | accepted | none | `bayan bundle --dev` as built |
| Q1434 | agreed, queued | 0.6 | keep payload-first; warn at a payload field named `name` |
| Q1435 | being fixed in 0.5.9 | 0.5.9 | being fixed |
| Q1436 | done | none | built: BYN3004 |
| Q1437 | owner | 0.6 | a lint, off by default |
| Q1438 | agreed, queued | 0.6 | open defect: built strings of a `List<string>` leak |
| Q1439 | owner | 0.6 | open: also a race across two threads (Q1439 notes); 0.5.9 ships it documented (owner 2026-12-26, Neon agreeing); `split(at:)`/`chunks(of:)` not scheduled until an app needs parallel writes into one buffer |
| Q1440 | agreed, queued | 0.6 | open defect: a fresh list passed to `spawn` in a loop leaks |
| Q1441 | agreed, queued | 0.6 | keep the rejection; compare constant ranges |
