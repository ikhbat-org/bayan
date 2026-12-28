section: Fixed

- A store through a narrowed optional (`if held is not null { held[0] = [4, 5, 6] }`) releases the value it replaces, as it does for any other place. So does one through a span a call returns (`all(ref s)[0] = v`).
- A temporary borrowed by a `var` local (`var xs = wrap(fresh().span)`) is released at the end of the block when parts of the local are read or passed as `ref` (`read(ref xs[i])`), unless the function called could keep a view of it.
