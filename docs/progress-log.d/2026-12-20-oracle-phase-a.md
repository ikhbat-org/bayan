## 2026-12-20: LLM-oracle handoff, Phase A

The owner's LLM-oracle handoff is in `docs/handoffs/2026-12-20-llm-oracle-handoff.md` and on the tasklist as T31. Phase A
(doc drift) applied rows A1–A6, A8–A10 and A14 to `docs/bayan-spec.md`, `docs/bayan-style.md` and `docs/bayan-grammar.md`;
A11–A13 were already in the docs (`with` and `into` added in 0.5.8); A7 moves to the BYN2230 implementation (Phase C step 4),
since `docs/DIAGNOSTICS.md` is generated and the page is embedded in the driver. Two style examples now pass `bayan check`
on `dev` (the `Cart` methods declare `uses alloc`, the wrapped `book` parameters take particles). The `select` examples do
not: `select` is still a reserved word (§2.4) and no built-in yet.
