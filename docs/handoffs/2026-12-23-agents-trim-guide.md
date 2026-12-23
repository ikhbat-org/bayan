# Trimming what agents load

Status: first pass done 2026-12-23 (map below); use this for the next one
Release: unscheduled
Sources: owner request 2026-12-23; `~/.claude/docs/lessons-compaction-playbook.md`

General method, for repos with a lessons file: `~/.claude/docs/lessons-compaction-playbook.md`.

## What costs context

| Source | Size | Loaded |
|---|---|---|
| `AGENTS.md` | under 5 KB (the cap) | every session |
| `~/Developer/ikhbat.org/coordination.md` | 215 KB, 35 KB after the 2026-12-23 cleanup | was read whole at session start; now by a filter |
| `docs/bayan-spec.md`, `docs/bayan-milestones.md` | 363 KB, 50 KB | were "read before working"; now by section |
| `docs/memory-leaks.md` | 47 KB | was read whole; now *Rules* only |
| `docs/lessons/for-ai.md` | under 6 KB (its cap) | read whole before working |
| `work/todo.md`, `docs/bayan-questions.md` | 538 KB, 233 KB | search only, never whole |
| Claude Code memory index (`MEMORY.md`, outside the repo) | about 6 KB | every Claude Code session |

An instruction to read a large file costs more than any wording in `AGENTS.md`. Cut those first.

There is no `CLAUDE.md` (owner request). Claude Code 2.1.354 does not load `AGENTS.md` on its own (tested 2026-12-23), so its sessions start without these rules unless a one-line `CLAUDE.md` holding `@AGENTS.md` comes back; pi loads `AGENTS.md` itself. Owner to decide before the merge. A trap met in one file becomes a comment at that symbol; one that no code can catch goes to `docs/lessons/for-ai.md`, under its caps; a rule for everyone goes to `docs/bayan-contributing.md`.

## Rules

1. A line stays in `AGENTS.md` only if a session that does not know it does damage or wastes a run. The rest moves to the doc that owns the topic, with a pointer.
2. Rule first; the reason in one clause; no dates, incident stories or "used to be".
3. Before dropping a fact, find it in its destination, or move it there in the same commit. Keep numbers, flags, paths and codes exact.
4. Check each claim against the repo: stale lines are corrected, not shortened.
5. `docs/bayan-contributing.md` points to `AGENTS.md` for the stack, lexer, Appendix A, code ranges and case rules. Keep those here, or move the pointer too.
6. Verify: every backticked path exists, the size is under the cap, and the map below has a row for everything removed.

## Map of the 2026-12-23 pass

Old text: `git show 8157756386:AGENTS.md`.

| Removed or changed | Where it is now |
|---|---|
| "Read the spec and the milestones before working" | By section, *Where things are* |
| "Read the board at session start" (whole) | A filter for lines addressed to this repo, *Sessions* |
| Diagnostic target areas of addendum A2, not renumbered yet; renderer tests | `docs/bayan-contributing.md`, *Diagnostics* |
| C# archive decision link | `docs/decisions/2026-11-23-011-csharp-archive.md`; the tag stays in `AGENTS.md` |
| Fragment assembly script | `docs/bayan-contributing.md`, *Ground rules* |
| Script reuse decision (§1, §7) | `docs/decisions/2026-11-28-012-scripts-speed-interop-hardening-wasm.md` |
| Independent review against the C# (Q712) | `docs/decisions/2026-10-28-001-spec-010-landing-gate-and-lessons.md` |
| mb1 freeze of 2026-12-13, dates, macOS `ulimit` | `docs/memory-leaks.md`, *Process ceiling*; `ulimit -v` fails on macOS ("Invalid argument") and works on Linux (`ulimit -v 4194304`) |
| "Once `BAYAN_MAX_MEMORY` is on `dev`" | Corrected: it is, so mb1 cases use it now |
| `CLAUDE.md` | Deleted; it only included `AGENTS.md`, which is how Claude Code loaded it |

## Cleaned up on 2026-12-23

- `coordination.md`: 167 finished lines moved to `coordination-done.md` beside it. A line is finished when its text says done, answered or shipped, or when it is a notice the reader's pin already contains (`git merge-base --is-ancestor`). Move the whole thread, never one reply.
- `work/todo.md`: 164 closed entries moved to `work/archive/2026-12-23-todo-closed.md`; the open findings that sat under *Dropped* have their own heading.
- `work/tasklist.md` and `work/status/`: brought from 0.5.4 to 0.5.8.

## Left to do

- `work/todo.md`: entries that name `csharp/` files but describe compiler behavior need a check against `src/` before they close.
