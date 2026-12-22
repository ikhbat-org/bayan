section: Fixed
- A `StrBuf` frees its storage wherever it lives: in a struct field or `List`, returned, passed by `ref`, or over a caller's span. Before, only a local used in place did, and every other one leaked each block it grew out of. Text taken with `finish()` or `view` stays valid as before.
