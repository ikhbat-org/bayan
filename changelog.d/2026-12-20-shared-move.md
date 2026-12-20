section: Fixed
- Building an `Arc`, `Mutex` or `AsyncMutex` from a moved list, map or struct no longer leaks the original: buffers already in the general allocator are taken in place, and strings copied into the shared value are released when it drops (Q1416).
