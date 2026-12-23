# 0038 — Diagnostic codes that can be read

Status: draft (decided by the owner 2026-12-23; applied with the renumbering at the end of 0.5.9)
Release: 0.5.9
Sources: owner 2026-12-23; `docs/specs/038-diagnostic-codes/038-spec.md`; revision 0017, which it replaces as the assignment of areas

## Decision

1. Every `BYN####` code is renumbered once, by `docs/specs/038-diagnostic-codes/038-map.tsv`. The digits mean kind of mistake,
   topic, group and error, as spec 038 defines them. The letters stay `BYN`.
2. In areas 0–8, `x8xx` is an old or foreign spelling and `x9xx` is a lint.
3. Naming errors are `BYN50xx`–`BYN52xx` and naming lints are `BYN59xx`. This changes the settled `BYN51xx`: spec §5.2, §5.4 and
   Appendix A, and the grammar's checker sections, are edited in the renumbering change.
4. The scheme is closed: a new error takes a free number in an existing group. A new group needs a revision.
5. Spec §21.1 gains the scheme (`038-reader-text.md`, full version).

## Why

Numbers were given in the order errors were written, so a code said nothing about its error. Nobody outside this project
uses Bayān yet (owner), so this is the cheapest time to change them.
