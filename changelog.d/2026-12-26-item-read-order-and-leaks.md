section: Fixed

- An item read through a `Span` (`show(s[0], by: set(s))`) is read before a later argument or operand changes it. The C compiler chose the order, so the call could see the new value, or panic when the item was a list that had been emptied (L072).
- The path given to `Io.readText`, `Fs.readLink` and `Fs.realPath`, and the text they return when the same statement only reads it, are released. So is an empty text read from a file or standard input, a new value sent as `tx.send(make() catch other)`, and a caught error passed only to functions that read it.
