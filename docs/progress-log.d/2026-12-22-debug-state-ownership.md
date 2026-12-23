## 2026-12-22 — 0.5.9 follow-up: state payloads in the debug ownership bookkeeping

`handsOverStorage` and `t7AppendOwnStatements` (`src/emitter/cprint/own.byn`) walked a struct's fields but not its state
payloads (`semantics/region2.byn` walks both). Both now do; the release statements are behind the state's tag, only for
the payload of that state. Debug builds only; `claim` and `drop` are unchanged, as for unions. Case:
`tests/cases/run/debug-state-payload-return.byn`; its `.stdout` came from the 0.5.7 compiler (the program's output does
not depend on the fix). Pending on a build of this tree: `bayan test tests/cases --only 'run/debug-state-payload-return/'`.
