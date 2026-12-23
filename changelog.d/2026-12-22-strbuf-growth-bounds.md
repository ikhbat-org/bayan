section: Fixed
- `StrBuf` growth checks its capacity arithmetic: an append that would pass the largest block size panics with `out of memory` instead of overflowing.
