---
name: board
description: The coordination board shared with Lawh, Midad and Dalil. Use after a merge or release, before asking another repo for something, when another repo's pin or ask is involved, or when the user mentions the board or coordination.
---

# Coordination board

`~/Developer/ikhbat.org/coordination.md`. Never read the whole file. Use `bayan-board` (or `bash scripts/bayan-tool.sh board` / `bayan run tools/board.byn --`):

```bash
# List Key: and Bayān's active (Open + Taken) entries
bayan-board list --repo bayan
# Directional / section filters (combinable): asks to Bayān, or open asks from Lawh
bayan-board list --to bayan --section open
bayan-board list --from lawh --section open

# Add a new ask under ## Open
bayan-board add --from bayan --to lawh --what "..." --why "..." --priority NB --date YYYY-MM-DD

# Move a unique matching entry to Taken or Done (fails safely on 0 or >1 matches)
bayan-board move --match "<unique substring>" --to taken --note "branch <name>"
bayan-board move --match "<unique substring>" --to done --note "merged dev"

# Archive a Done entry into coordination-done.md
bayan-board archive --match "<unique substring>"

# Search active board or coordination-done.md (case-insensitive)
bayan-board search "<query>"
bayan-board search "<query>" --done
```

- Finished lines: `coordination-done.md` beside it; search with `bayan-board search <query> --done` or `rg`, never read it whole.
- Move only Bayān's asks: **Taken** (+branch) on start, **Done** on landing, then archive to `coordination-done.md`.
- The board is not in git and other sessions edit it at the same time: keep matches unique and never rewrite the whole file by hand.
