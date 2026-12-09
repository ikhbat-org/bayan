# Blocked (ccc): stored-callback options doc cannot be pushed

Status: blocked on GitHub access; the work itself is done.
Release: unscheduled
Sources: docs/handoffs/2026-12-10-0000-ccc-callback-options.md; local commits on `claude/autocompact-250000-jmkboc`

## What blocks
Every `git push -u origin claude/autocompact-250000-jmkboc` returns HTTP 403:
"Claude doesn't have GitHub access to ikhbat-org/bayan for your organization."
Tried 6 times with backoff, before and after re-authoring the commit as `Claude <noreply@anthropic.com>`.

## Fix (owner)
Install the Claude GitHub App on `ikhbat-org/bayan` (https://github.com/apps/claude/installations/select_target),
or reconnect GitHub in claude.ai settings. Then ask the session to push.

## What is ready locally
- `docs/design/2026-12-10-stored-callbacks-options.md`: what 0.4.4-dev implements (21 rows, checked against
  golden cases and probes run on a compiler built from `bootstrap/bayan.c`), options A/B/C, recommendation
  (A staged: non-capturing storage now, `dyn (A -> B)` with `Event<T>`), 7 owner questions, 11 spec gaps.
- `docs/design/assets/2026-12-10-stored-callbacks-options/`: probe sources as text.
- `scripts/docs/check.sh`: the new doc listed as a snapshot doc.
- `docs/bayan-progress-log.md`: session entry.

If the container is reclaimed before access is fixed, these commits are lost; rerun the brief.
