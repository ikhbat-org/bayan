## 2026-12-18 — spec 036 R2: unique `Arena`, freed at scope exit

- `Arena` joins the unique handles (`isUniqueHandle`, `t81Droppable`, `ltree.ownsHeap`); its drop `bynh_arena_drop`
  replaces the `using`-only `.freeArena` cleanup, so a plain `let` arena no longer leaks (Lawh leak #1, Q1317,
  decision 030's option (a)). Copies are BYN2780, use after move BYN2781, move while data borrows it BYN3006.
- Cases `run/arena-unique-drop`, four `diag/arena-*`, bound `arena-let-no-leak`.
