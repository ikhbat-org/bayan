section: Changed
- An `expects` clause and a `requires` rule must be pure (BYN6008): no printing, files, waiting or other effect, and in `expects` no new memory. Move such a check into the body: `fail .unknownAccount unless lookup(payer)`.
