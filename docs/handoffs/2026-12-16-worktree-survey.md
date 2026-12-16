Status: record, 2026-12-16
Release: unscheduled
Sources: tmp/memsafe/wt-survey.sh (read-only)

# Worktree survey 2026-12-16 (read-only; nothing removed)

Source: tmp/memsafe/wt-survey.sh. ahead/behind are vs dev. dirty = `git status --short` lines (build output counts).

## A. Merged into dev, 0 dirty files (remove candidates)
- dev-land (dev), last 2026-12-16
- docs-session-1213 (feat/float-f3-swap), last 2026-12-15
- land-float-f0-f1 (feat/owned-dyn-cleanup), last 2026-12-15
- review-fix-1213-2 (chore/release-0.5.5), last 2026-12-14
- string-frees-hold (fix/string-frees-sampler-hold), last 2026-12-15
- worker-b037fix345 (feat/build-speed-0345), last 2026-12-15
- worker-mem036 (chore/worker-mem036), last 2026-11-05
- worker-mem036b (feat/memory-ceiling-036), last 2026-12-15

## B. Merged into dev, dirty (check the dirty files; usually build output or stray tests/cases)
- dev-land/tmp/pre-push/wt-28806 ((detached)), dirty 8169, last 2026-12-10
- dev-land/tmp/pre-push/wt-43892 ((detached)), dirty 11310, last 2026-12-15
- docs-020-t6a-report (docs/020-t6a-report), dirty 1, last 2026-12-01
- feat-019-dotnet-exit (feat/019-dotnet-exit), dirty 1, last 2026-11-23
- fix-dev-nightly-regressions (fix/dev-nightly-regressions), dirty 1, last 2026-12-11
- fix-divergences-run-cases (docs/027-028-tasks), dirty 1, last 2026-11-28
- land-float-f0-f1/tmp/pre-push/wt-31839 ((detached)), dirty 10036, last 2026-12-13
- land-rev0024-dec-1211 (land/rev0024-dec-1211), dirty 1, last 2026-12-11
- lsan-035 (feat/035-lsan-ratchet), dirty 1, last 2026-12-13
- worker-020-t16 (chore/worker-020-t16), dirty 158055, last 2026-12-05
- worker-byn3004-lent-take (chore/worker-byn3004-lent-take), dirty 14, last 2026-12-05
- worker-iflet-r11 (chore/worker-iflet-r11), dirty 147697, last 2026-12-08
- worker-lawh-gaps-fix (chore/worker-lawh-gaps-fix), dirty 29, last 2026-12-11
- worker-peak-rss-race (chore/worker-peak-rss-race), dirty 173137, last 2026-12-10
- worker-rv1207-span-cycle (chore/worker-rv1207-span-cycle), dirty 160688, last 2026-12-07

## C. NOT merged, clean (real commits not on dev: decide merge or drop)
- chore-release-0.5.6 (chore/release-0.5.6): 8 ahead, 0 behind: test: regenerate EmitCAsCliApp goldens for the drop fixes (cause 1e6a2
- contract-diff-manifest (fix/lsan-rc21-rows): 1 ahead, 53 behind: test(lsan): raise 10 ratchet rows to the ubuntu-24.04 counts of releas
- worker-b037fix0 (chore/worker-b037fix0): 2 ahead, 214 behind: chore(worker): b037fix0: fix(driver): build again when another build e
- worker-ownedyn (chore/worker-ownedyn): 5 ahead, 213 behind: test: expected output for owned-dyn-in-map (map remove releases)
- worker-tempdir-056 (chore/worker-tempdir-056): 2 ahead, 153 behind: chore(worker): tempdir-056: Reverted the three non-fixture changes. Th

## D. NOT merged, dirty
- bisect-symlink ((detached)): 1 ahead, 2140 behind, dirty 108: start
- dev-land/tmp/pre-push/wt-18721 ((detached)): 240 ahead, 2169 behind, dirty 8079: docs: Status, Release and Sources lines on three review result docs
- dev-land/tmp/pre-push/wt-35011 ((detached)): 86 ahead, 2171 behind, dirty 8293: chore: bootstrap unchanged after the libc inventory fix
- trial-027-wlt1 (trial/027-wlt1): 1 ahead, 3795 behind, dirty 1: trial merge
- worker-ffi-023 (chore/worker-ffi-023): 27 ahead, 2170 behind, dirty 28: chore(worker): ffi-023: Items 1–6 have source changes, but only items 
- worker-p020-t31 (chore/worker-p020-t31): 2 ahead, 3733 behind, dirty 162469: chore: regenerate DIAGNOSTICS.md and diagdocs (cause: 027 effects merg
- worker-site-type-first (chore/worker-site-type-first): 106 ahead, 873 behind, dirty 174650: fix(bootstrap): regenerate bayan.c through stage 1 of land/l22 (correc
- worker-sync027-1209 (chore/worker-sync027-1209): 1 ahead, 2319 behind, dirty 9: chore(worker): sync027-1209: Not finished. All conflict markers are re
- /Users/sy/Developer/ikhbat.org/bayan/tmp/027/t32chk/48dba3540f ((detached)): 4600 ahead, 8465 behind, dirty 1: feat: 027 T32 built-in error sets: DeadlineError, ChannelError, IoErro
