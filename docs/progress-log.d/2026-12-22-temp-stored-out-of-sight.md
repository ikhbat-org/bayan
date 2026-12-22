- **2026-12-22 — A call keeps its operand unless it provably cannot (0.5.8 leak work).** Two adversarial hunts found 51
  programs that 0.5.8 development builds freed too early and 0.5.7 did not (or could not compile). One cause behind all of
  them: the release of call temporaries asked the borrow checker's store and return summaries, which exist to report
  errors and simply lack a store they cannot follow (an error payload, a local span or `dyn ref`, a narrowed optional, a
  type parameter, an interface's default method, a closure given an owning list, a query's lambda). The rule is now its
  own file, `src/emitter/lowerkeep.byn`, and fails closed: a call may keep an operand when its types leave room for a view
  (`semantics.typeHasRoom`), and only a proof over the callee's body (`ldReadsOnly`) turns that into a no. `callMayKeep`
  and `callMayStore` are gone. All 51 programs are clean under ASan and the nine measured example programs leak what they
  did before the change. Case `run/temp-stored-out-of-sight`.
