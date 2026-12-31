section: Fixed

- `dyn ref` calls in library packages now use conformer borrow summaries for non-public interfaces and during `bayan test` (`includeTests: true`), avoiding false `BYN3305`/`BYN3326`/`BYN3327` borrow errors when all conformers are closed.
