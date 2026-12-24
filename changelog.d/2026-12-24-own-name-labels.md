section: Changed

- A required parameter without a particle is labeled by its own name: `void transfer(i64 amount, i64 fee)` compiles and is called `transfer(7, fee: 2)`. It was an error before (BYN5004 and BYN5006, both retired). A call that leaves the label out is BYN5005. `bayan check` suggests a particle for the names `source`, `src`, `destination`, `dest`, `via` and `using` (BYN5110, `particles.ownName`).
- `bayan check` now warns when `through` labels something that is not the last value of a range (BYN5108, `particles.through`), and says what to write instead. Set `lints: ["particles.through": .none]` in `package.byn` to turn it off. Builds are not affected.
- `bayan check --count-lint <name>` prints how often a style lint fires, whatever its severity.
