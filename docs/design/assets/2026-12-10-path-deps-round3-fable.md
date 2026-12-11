Qcallbacks-1: pick (a)
Why: (b) needs a release that starts on a foreign thread, which rule 15 forbids, and it reopens the post-versus-release race that rule 16 only closes for posts. No binding needs it yet, and the limit is already stated in the spec.
Agree with doc recommendation: yes.

Qcallbacks-2: pick (a)
Why: (b) makes one binding source legal on one target and illegal on another, so the gap shows up as a port failure later. With (a), add one sentence to the spec: a 16-bit generation caps a 32-bit process at about 4.3e9 registrations in total before `callback registry full`, and `bounds/ffi-callback-no-leak` (high-water mark 1 over 1,000,000 cycles) cannot hold under that layout.
Agree with doc recommendation: yes.

Qpaths-1: pick (a)
Why: (b) builds a release from a directory the developer never built or tested against, and silently. The stated reason is weaker than it reads: `rev` is still checked at an overridden path, and `BAYAN_DEPS` is just as checkout-specific yet accepted, so this is a guard against surprise, not against wrong bytes.
Agree with doc recommendation: yes.

Qpaths-2: pick (a)
Why: under (b) a committed file reaches every other checkout, where it either fails with `depLocalOverrideUnknownPath` or silently redirects a dependency to whatever sits at that path. A warning on stderr will not stop that commit.
Agree with doc recommendation: yes.

Qpaths-3: pick (b)
Why: under (a) a setup script must also copy the `rev`s of transitive dependencies, which live in other packages' manifests. Drift is caught by `depRevMismatch`, so this is a cost issue, and (b) only helps if the command works while dependency directories are still missing and can be re-run after each clone.
Agree with doc recommendation: yes.

Qpaths-4: pick (a)
Why: under (b) an unpinned dependency has no clean-tree check, so the recorded commit can differ from the bytes compiled when `src/` is dirty. The record then describes a build that cannot be reproduced.
Agree with doc recommendation: yes.

Qpaths-5: pick (a)
Why: (b) is wrong as written, not just risky: editing a tracked file under `src/` changes neither `.git/HEAD` nor the index, so the dirty check is skipped exactly when it matters. It also misses a moved tag, and in a worktree `.git` is a file, so the paths it would watch are elsewhere.
Agree with doc recommendation: yes.

Qpaths-6: pick (a)
Why: (b) adds a second spelling for one package's modules, which every prefix rule, the diamond case and the language server must then handle, with no consumer that has a clash. Reserving `as` now means adding it later breaks nothing.
Agree with doc recommendation: yes.

Qpaths-7: pick (a)
Why: (b) compiles a dependency under rules its author never checked it against, so it can fail deep inside its source or change meaning, with only a warning. An error at the `Dep` points at the real fix: the toolchain or the pin.
Agree with doc recommendation: yes.

Owner must decide (preference, not correctness): Qpaths-1 (friction against surprise; consider treating `BAYAN_DEPS` the same way for consistency), Qpaths-3 (timing only), Qpaths-6, and Qcallbacks-2 if no 32-bit target is planned.

Three points from the same sections that the doc does not settle; I did not check any of them against the code:
- **Qpaths-1 wording:** the CLI help says "remove the entry or pass --dep", but the rule says `dist` refuses whenever the local file overrides a dependency. The text should say whether a stronger `--dep` for the same name lifts the refusal.
- **`rev` check scope:** it covers only `package.byn` and `src`. If a dependency can compile C through `build.addCSource` from outside `src/`, those files escape the pin.
- **`as` as a field name:** I did not check whether `as` is a keyword that the data parser would reject before BYN3101 can fire.
