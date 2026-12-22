section: Fixed
- Memory: text made for a call is also kept when the statement stores a view of it through a list copied by `appendAll` or `replace` (`xs.appendAll(split(line()))`), through a span that a function value returns, or through a function held by an object behind an interface. Only 0.5.8 development builds freed it too early.
