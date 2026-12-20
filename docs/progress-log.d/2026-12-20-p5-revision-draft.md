## 2026-12-20: P5 revision draft

Drafted revision 0037 (module-local extensions, decision 033 P5): `extension T` allowed only in the module that declares `T`, no fields or conformance, migration table for the ~3,150 own-context calls. Checked on 0.5.7 that plain extensions are refused today (BYN2022) while the parser and parts of semantics already handle them.
