## 2026-12-26 — Pi worker reports overflowed Bayān sessions

Three Bayān sessions received a roughly 2.7 MB Git diffstat in a background worker report just before Claude Sonnet returned `Prompt is too long`. In the latest case, the preceding successful response used about 96,000 tokens; the report pushed Pi's estimate past 734,000. This was a single oversized report, not normal context growth or a Bayān compiler issue.

The shared worker fix (`~/.pi` commit `54cd50a`) caps the landing diffstat at 30 file entries plus the summary. On `worker/lead-gpt-ze99`, its command reports 36,017 changed files in 32 lines. But the Claude bridge log confirms that the full 2,737,307-character worker report still reached Claude 45 minutes after the fix was on disk. That Pi process started before the fix; an update on disk does not bound later messages from a running process.

Bayān's project extension now caps background worker results at 12,000 characters on delivery, before Pi saves them, and on the normal model-request path when replaying older results. It retains the start and end, strips duplicate oversized renderer details, and leaves other messages alone. The worker's own report and branch remain intact. The regression test covers both hooks; replaying the actual failure through Pi 1.12's SDK with an offline provider verified that both delivery and history replay reached the provider with about 12 KB of report text instead of 2.7 MB.

The guard loads in trusted Bayān sessions. If an already-affected session still fails during automatic compaction of its old history, start clean without `--continue` or `--resume` and carry over the handoff and worker ID. The guard does not rewrite saved history or fix unrelated context overflows.
