---
name: finish
description: Bayān's checklist for finishing or handing off a task. Use before ending a working session, merging a branch, writing a handoff, or when asked to wrap up.
---

# Finishing a task

- `docs/progress-log.d/<date>-<slug>.md`: what was done and what is open.
- User-visible change: `changelog.d/<date>-<slug>.md`, first line `section: Added|Changed|Fixed|Removed`, then the bullet.
- Never edit `CHANGELOG.md` or `docs/bayan-progress-log.md` directly.
- Unfinished work: `## Handoff` in `work/status/current.md`: goal, state, next step, files, traps; under 40 lines. Delete it once the task is done.
- Found and not fixed: one line in `work/todo.md`.
