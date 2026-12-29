---
name: board
description: The coordination board shared with Lawh, Midad and Dalil. Use after a merge or release, before asking another repo for something, when another repo's pin or ask is involved, or when the user mentions the board or coordination.
---

# Coordination board

`~/Developer/ikhbat.org/coordination.md`. Never read the whole file. List the legend and Bayān's open and taken lines:

```bash
awk '/^Key:/{print} /^## /{d=/Done/} /^- /{p=!d&&/(→[^:]*bayan|bayan →)/} p&&/^(- |  )/' ~/Developer/ikhbat.org/coordination.md
```

- Finished lines: `coordination-done.md` beside it; search with `rg`, never read it whole.
- A new ask is one line under `## Open`: `MM-DD bayan → to: what — why — blocking|NB`.
- Move only Bayān's asks: **Taken** (+branch) on start, **Done** on landing, then to `coordination-done.md`.
- The board is not in git and other sessions edit it at the same time: re-read your lines before editing, change single lines, never rewrite the file.
