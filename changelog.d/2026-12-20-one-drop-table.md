section: Fixed
- The last `Arc<T>` handle and a dropped `Mutex<T>` or `AsyncMutex<T>` now release what their `T` owns, through the same drop table as any other value: a `Sender` in a struct inside an `Arc` ends its channel (it stayed open forever), and the `List` and `Map` buffers inside a lock or an `Arc` are freed (they leaked). Plan 058 task 3.
