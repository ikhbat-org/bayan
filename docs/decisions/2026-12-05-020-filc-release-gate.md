# 020 — Fil-C gates every release

Status: decided; record, 2026-12-05.
Release: unscheduled
Lands: from 0.4.4 on, as a step in `docs/RELEASING.md` (step 3).
Sources: owner, 2026-12-05: "Fil-C should be part of the development process. All final builds / releases go through
fil-c first."

## Decision

Every release candidate runs the golden `run/` cases under Fil-C (`scripts/hardening/filc.sh`, plan 020 step 3) before
the release commit, and the release waits until the run reports 0 findings. A finding is a memory-safety bug: it gets a
fix with a `run/` case, or the release is held, and holding it is the owner's call.

Until now Fil-C ran once, by hand (November, 0.687 on wp1's Debian WSL): it found HF-0003 (`run/list-sort`), fixed on
`fix/hf0003-sort-swap-memcpy`, after which it reported 0 findings.

## How it runs today

By hand on wp1's Debian WSL, the only Linux x86_64 host with Fil-C installed; the steps are in `docs/RELEASING.md`.

## Open (not yet decided)

- Enforcement: a `filc` step in `scripts/release/preflight.sh` (wp1 WSL), or a Fil-C job in `.github/workflows/release.yml`
  on a Linux runner (`install-filc.sh` downloads a pinned, checksummed release, so a runner can install it), or both.
- "Part of the development process": a nightly Fil-C run on `main` or `dev`, like `laws-nightly`.
