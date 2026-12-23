### 2026-12-24: `@discardable`

Decision 035 item 7b, for 0.5.9, spec §4.4 first. The mark is kept by file and name (`Ctx.discardable`), so an instance of a generic type has it too; the result type is checked once types are known (`t035CheckDiscardable`). Lawh asked for it for calls such as `ui.label(…)`.
