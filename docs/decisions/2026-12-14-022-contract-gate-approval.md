# 022 — Where the contract-gate approval lives

Status: decided; record, 2026-12-14.
Release: unscheduled (0.5.6)
Sources: owner, 2026-12-14 ("if agents did something behind my back, b; otherwise a for now, as long as we can switch over to b quickly"); Neon (neon-think2) design of the contract diff gate, 2026-12-14 (scratch answer, summarised below).

**Owner, 2026-12-14:** (a) for now, built so that switching to (b) is quick: the approval check is one function behind one interface, and (b) replaces only that function plus the `allowed_signers` setup. Move to (b) if an agent is ever found weakening a contract.

# Contract-diff gate: where the owner's approval lives

The contract-diff merge gate (owner item 2026-12-14, `work/todo.md`) refuses a branch that removes or weakens an `expects`, a `requires` or a law `## Statement`, unless the owner approved it. Agents write the branch's commits, so an approval written on the branch (a commit trailer, or a file the branch adds) can be forged by the same agent. Neon (neon-think2, 2026-12-14) agrees and offers two places an agent cannot write to.

| Option | How the owner approves | Cost |
|---|---|---|
| (a) Approval already on `dev` | Owner commits a line naming the symbol or law and the branch to `docs/decisions/contract-approvals.tsv` on `dev` before the merge; the gate reads it with `git show HEAD:…`, never from the branch | Agents can merge to `dev`, so this stops a branch from approving itself but not an agent that commits to `dev` first; no setup |
| (b) Signed approval | Owner signs an approval commit or tag with their SSH key; the gate checks it with `git verify-commit`/`git verify-tag` against an owner-only `allowed_signers` file | Agents cannot forge it; the owner needs signing set up on each machine they approve from |

Meanwhile: (a) is implemented, because it needs no setup. Switching to (b) later changes only the check function.

Classification (Neon, adopted): a new contract or an added top-level `&&` term passes; a removed contract, a dropped `&&` term or an added `||` term is refused; any other edit to a contract expression, and any non-whitespace edit inside a law's `## Statement`, is refused as "changed, needs approval". A rename counts as removed plus added.
