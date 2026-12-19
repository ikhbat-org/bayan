## 2026-12-19: params.resultStruct lint (BYN5109)

Added the style lint BYN5109 beside BYN5108 (`lintResultStruct` in `src/semantics/naming.byn`, manifest key default `.none`). It reads the function body as text: a `ref` parameter counts as assigned whole when every use is a statement-start `name =`. Golden `.diag` files for the new cases are generated on the test host; the manifest listings that name every lint were updated by hand.
