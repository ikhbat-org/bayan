section: Fixed

- `count(move x)`, where `count` only borrows its parameter, releases `x` when the statement ends. It leaked before, and a `Sender` handed over this way never ended its channel (Q1437).
- A local list of structs releases the text its items hold when every item is appended as a struct literal with freshly built text (`rows.append(Row { name: $"row {i}" })`) and items are only read field by field. Other strings held in lists, maps and structs are still not freed (Q1400).
