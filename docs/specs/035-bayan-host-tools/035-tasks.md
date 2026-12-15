# 035 — Tasks
Plan: ./035-plan.md
Status: draft
Release: unscheduled (planned 0.5.7; the shell scripts in `scripts/hosts/` stay the process for 0.5.6)
Sources: `./035-plan.md`; `./035-spec.md`

- [ ] T1 std check — files: `tmp/` probes, `docs/bayan-questions.md`, `work/todo.md` — covers: R7, R11 — done when: each of
  the five Tech checks (append writes, binary-safe Child stdout, streamed stdin from a file, `Io.start` redirect to files,
  crash-safe lock) is answered with a reduced example; each gap has a question or todo line.
- [ ] T2 std additions T1 found missing (lock first) — files: `lib/std/…`, `src/driver/runtime.byn`, a `run/` case each —
  covers: R4, R11 — done when: each addition has a run/ case and the lock's case shows a killed holder releases it.
- [ ] T3 `tools/hosts-step.byn` + `tools/hosts-step.test.byn` — covers: R4, R5, R7, R8, R12 — done when: lock before
  sync, every `in-clone.sh` refusal and the `result` line are tested without a host, each test break-tested.
- [ ] T4 `tools/hosts.byn run` + `tools/hosts.test.byn` (stub ssh) — covers: R2, R3, R5, R8, R12 — done when: direct
  `check`/`setup` over ssh, allowlist refusals (incl. `hosts.conf` args), `\r` stripping, `changes:` fetch and commit, all
  `run.sh` cases of `hosts.test.sh` pass, break-tested.
- [ ] T5 `tools/hosts.byn fan` + tests — covers: R6, R8 — done when: one host down → others finish, total FAIL naming it.
- [ ] T6 memory probe: a full fan-out driver run on wp1 under `MemoryMax=512M` — covers: R7 — done when: peak RSS
  recorded and flat over the run (no Q31 growth per chunk).
- [ ] T7 parity runs: every step × host with both versions on one commit → `035-parity.md` — covers: R9 — done when:
  every row matches.
- [ ] T8 retirement: remove `run.sh`, `fan-suite.sh`, `in-clone.sh`, `lib.sh`; headers on kept shell (R1); references
  updated — covers: R1, R10 — done when: `grep -r` for each removed name is empty and script tests pass.
- [ ] T9 draft law L-next "result line and exit code agree" (`/laws new`) — covers: law candidate 1 — done when the owner
  enacts it.
- [ ] T10 prove it (`/prove`) after T4 — done when `laws-check.js --run` holds.
- [ ] T11 draft law L-next "nothing built before the environment check" — covers: law candidate 2 — done when enacted.
- [ ] T12 prove it after T3 — done when `laws-check.js --run` holds.
