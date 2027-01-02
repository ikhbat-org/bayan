section: Added

- **`StrBuf.toText()` (`Q1380`):** Converts a `StrBuf` into an owned `Text`. When the buffer is unviewed and heap-owned, transfers its backing allocation directly with zero copy and resets the `StrBuf`; when viewed or borrowed, copies into a fresh `Text`. `StrBuf.finish()` remains unchanged and returns `string`.
