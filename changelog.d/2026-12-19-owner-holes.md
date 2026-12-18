section: Fixed
- A `StrBuf` local that is only grown and measured (`append`, `insert`, `clear`, `length`) frees its buffer when its block ends; one whose text is read with `finish()`, `asString` or `take()` still keeps it (spec 036 R1).
