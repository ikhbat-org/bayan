section: Fixed

- A program that only drops an `Arena` (or a `File`/other handle) no longer runs `main` as a scheduled fiber with a worker pool; only ops that need the scheduler do (regression from spec 036 R2).
