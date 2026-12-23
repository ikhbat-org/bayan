section: Changed

- `bayan test --mutate` mutates only the project's own code. Each site in std or a dependency cost a whole-program recompile, so a project with dependencies looked hung (Midad). It prints `mutate: N sites in M files` and `mutate: type-checking mutant k/N` on stderr (spec §19.2, §20).
