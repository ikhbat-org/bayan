# 035 — Plan
Spec: ./035-spec.md

## Approach
Two Bayān programs replace the five shell files, run the way every ported tool runs today: `bash scripts/bayan-tool.sh
<name>` builds the pinned compiler (`scripts/pinned-bayan.sh`, from the C seed of the pinned ref) and runs
`tools/<name>.byn` as a script (spec 015 R1, decision T2). No Bayān release download is needed: once zig (or cc) is on the
host, the pinned compiler is built from the clone's own C seed, as on the working machine.

- `tools/hosts.byn` (driver, on the working machine): the `run.sh` and `fan-suite.sh` command lines as subcommands
  (`hosts run --host H … <step>`, `hosts fan …`), reading `scripts/hosts/hosts.conf`. It talks to a host only by `ssh`
  child processes with a fixed command string per action (as `lib.sh` does today), so the transport stays one table.
  It does what `run.sh` does before the step: bundle, send the bundle, sync the clone (`git fetch` + `checkout --detach`
  + HEAD guard, sent as plain commands), then starts the host step.
- `tools/hosts-step.byn` (host side, run inside the synced clone by `scripts/bayan-tool.sh`): the steps of `in-clone.sh`
  after the sync: stage-1 build, suite, golden, regen, prepush, pack, zig-cache removal, the `result` line.
- Shell kept (R1), each with its exception in its header:
  - `scripts/hosts/install-zig.sh` — installs zig (download).
  - `scripts/hosts/env-check.sh` — runs before the first compiler build (pinned-bayan.sh needs zig or cc). The driver
    runs it on the host before anything else, as today; `scripts/test.sh` and `scripts/bootstrap-build.sh` keep calling it.
  - `scripts/bayan-tool.sh`, `scripts/pinned-bayan.sh` — unchanged; they build the compiler, so they come before Bayān.
- Removed at retirement (R10): `run.sh`, `fan-suite.sh`, `in-clone.sh`, `lib.sh`, and the parts of `hosts.test.sh` they
  cover.

Order on a host per run: env-check (shell, exit 2 on a miss) → sync (driver's git commands) → `bayan-tool.sh hosts-step`
(the pinned build is cached under the clone's `tmp/`, so a warm clone pays it once per pin) → step → result line.

Alternative rejected: download a Bayān release on each host. It adds a second install path and a second version to keep in
step; the C seed is already in every clone, and pinned-bayan.sh already builds it the same way on every machine.

Alternative rejected: one program for both sides. The driver needs `ssh`, `git bundle` and the working machine's paths;
the host step needs systemd-run and the clone; one program would carry both sides' flags and refusals.

## Tech / dependencies
- Bayān std as on dev: `Io.run` (with `timeout:`; returns exitCode, stdout, stderr in memory — used only for short
  commands), `Io.start` + `Child` (spec 027: streamed chunks, `wait`) for anything long (ssh to a host, the suite, golden
  runs), `Env.get`, `Fs.*`, `Io.writeFile`/`readText`/`remove`/`removeDirectory`, `Path.*`, `std.time` for durations.
- To check in T1 (do not assume): whether `Child`'s chunks can be appended to a file as they arrive without holding the
  whole output; whether std has an exclusive lock (`flock`-like). If no lock: a lock directory made by
  `Io.createDirectory` only if it fails on an existing directory, else a std addition (R11: question + reduced example),
  and the port waits on it rather than calling `flock` through a shell.
- Parallel fan-out: one `Io.start` per host (`ssh … `), all started before the first `wait`; per-host logs written as
  chunks arrive.
- External commands it runs (as the shell does today): `ssh`, `git`, `tar`, `systemd-run` on the host, `incus` through
  ssh for bayan-test01. These are programs, not shell scripts; R1 is about the tooling's own code.

## Changes by area
- `tools/hosts.byn` (new) — driver: argument parsing and refusals (R3), `hosts.conf` reading, transport table, bundle and
  send, sync, start the step, parse the `result` line, fetch the changes tar and commit into `--worktree` (R3, R4, R5);
  `fan` subcommand (R6) and the `suite-passed` record for `pre-push.sh`. Child output to `tmp/hosts/*.log` by chunk (R7).
- `tools/hosts-step.byn` (new) — host steps (R4): cap prefix, stage-1 build, each step, pack, zig cache removal at exit
  (R4), `result` line; `--update` (BAYAN_UPDATE=1 for golden), `--keep-zig-cache`.
- `tools/hosts.test.byn`, `tools/hosts-step.test.byn` (new, Bayān `test` blocks) — every case `hosts.test.sh` checks for
  run/fan-suite/in-clone (R8), through a stub `ssh` on PATH; each break-tested.
- `scripts/hosts/env-check.sh`, `install-zig.sh` — header line naming the R1 exception; no behaviour change.
- `scripts/hosts/hosts.test.sh` — keeps the env-check and install-zig cases; the rest move to the Bayān tests at
  retirement.
- `docs/specs/035-bayan-host-tools/035-parity.md` (new) — the parity table (R9).
- Retirement change (R10): remove `run.sh`, `fan-suite.sh`, `in-clone.sh`, `lib.sh`; update `scripts/ci/script-tests.sh`,
  AGENTS.md, `docs/memory-leaks.md` if it names them, memory notes; `grep -r` for each removed name returns nothing.
- `docs/bayan-questions.md` / `work/todo.md` — one entry per Bayān gap met (R11).

## Data / interfaces
- Command lines: identical to today's (`run.sh` flags → `hosts run` flags; `fan-suite.sh` flags → `hosts fan` flags). A
  thin `scripts/hosts/run.sh` is not kept as a wrapper: callers change to `bash scripts/bayan-tool.sh hosts run …`.
- Output contract kept byte for byte where the tests check it: `run.sh: …`, `env-check: …`, `in-clone: …`,
  `result <step> rc=<n> <s>s`, `changes: …`, fan-suite's per-host and total lines.
- Exit codes: step rc; 2 for usage, environment and transport.
- `hosts.conf` format unchanged.

## Risks & mitigations
- Remote command injection: the driver builds ssh command strings; keep today's refusal of whitespace and quotes in every
  interpolated value (host, clone, bundle, mem, jobs, disk, step args), tested per value.
- Destructive remote actions (`rm -rf` of the kit/caches, `checkout -f` in the clone): only paths under `~/code/<clone>`
  and `~/code/.hosts`; the clone name is validated (no `/`, no `..`).
- Memory (Q31, R7): no `Io.run` on a long command; outputs stream to files; the driver's own loop allocates per line, so
  a 90-minute fan-out is measured on wp1 under `MemoryMax=512M` before it runs unbounded on the working machine (which
  has no cap); `BAYAN_MAX_MEMORY` set once 036 is on dev.
- Pinned-compiler build time on a cold host clone (~1–2 min): paid once per pin; measured in the parity run.
- A Bayān gap blocks a step: R11 — the step waits, with a question and reduced example; no shell fallback.
- Parity noise (times, temp paths): the parity check strips `\d+s` on the result line and `tmp/` paths before comparing.

## Coverage check
| Req | Covered by |
|---|---|
| R1 | Approach (shell kept), Changes (headers) |
| R2 | Approach (order per host), `run --host H setup` via env-check + install-zig + pinned build |
| R3 | `tools/hosts.byn` |
| R4 | `tools/hosts-step.byn` |
| R5 | env-check first, unchanged script |
| R6 | `hosts fan` with one `Io.start` per host |
| R7 | Tech (Child chunks to files), Risks (memory) |
| R8 | `tools/hosts*.test.byn`, break tests |
| R9 | `035-parity.md`, parity run per host and step |
| R10 | Retirement change |
| R11 | Questions/todo entries; Tech (lock check) |

## Tasks (outline; `/tasks` writes 035-tasks.md)
1. T1 std check: Child chunk streaming to a file, a lock primitive, `Io.createDirectory` on an existing directory;
   record gaps (R11).
2. T2 `tools/hosts-step.byn` + tests (no host).
3. T3 `tools/hosts.byn run` + tests (stub ssh).
4. T4 `tools/hosts.byn fan` + tests.
5. T5 memory probe of a fan-out on wp1 under MemoryMax=512M.
6. T6 parity runs: every step × host with both versions on one commit → `035-parity.md`.
7. T7 retirement change; grep clean; script tests green.
