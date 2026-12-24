section: Added
- `e.name` is the name of an error's case, as on an enum: `"timeout"` for `DbError.timeout`, payload or not. It works on a caught error and on `Result.err`, so a failure report needs no mapping of its own. Where the case is known and has a payload field named `name`, that field is still what `e.name` reads.
