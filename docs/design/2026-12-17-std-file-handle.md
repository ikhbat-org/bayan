# A file handle in std

Snapshot: 2026-12-17, the design as built.

Snapshot: 2026-12-17 (the design as built on worker/lead-j96o).

Date: 2026-12-17. Asked by Midad (coordination board, "midad → bayan: a file handle in std"; Midad plan 019, huge
files by reference: a 1 MiB page cache over positional reads, not mmap). Spec text: §15.1 **Open files**. Open
questions: Q1390.

## API

```byn
File Io.open(string path) uses fs, alloc fails IoError      // existing file, read only
File Io.create(string path) uses fs, alloc fails IoError    // made or emptied, read and write

i64  file.size() uses fs fails IoError
i64  file.read(at: i64 offset, to: Span<u8> buffer) uses fs fails IoError
void file.write(ReadOnlySpan<u8> bytes) uses fs fails IoError        // ref this
void file.sync() uses fs fails IoError
(i64 size, i64 modified, u64 device, u64 file) file.identity() uses fs fails IoError
```

| Call | Result | Errors |
|---|---|---|
| `Io.open`, `Io.create` | a `unique` `File` | `notFound`, `permissionDenied`, `isDirectory`, `invalidInput` (NUL in the path), `other` |
| `read(at:, to:)` | bytes read: the buffer's length unless the file ends first; 0 at or past the end | a negative offset traps |
| `write(bytes)` | all bytes, after the previous write's | `invalidInput` on a file from `Io.open` |
| `sync()` | the written bytes on the device | `invalidInput` on a file from `Io.open` |
| `identity()` | size, last write (ns since 1970), device, file id | |

Names follow the existing members: `read(to:)` of `ChildReader` and `Io.stdin` gains `at:`, `write(bytes)` is
`ChildStdin.write`'s, and the statics sit beside `Io.readFile`/`Io.start`. `File` is a compiler built-in like `Child`
(std source has no `extern`), resolved after user types, so a program's own `File` still wins.

Reads and the size need no `ref this`: they name their offset and change nothing in the handle, so a `let` holds a
reader. `write` takes `ref this` (it moves the write offset), as `ChildStdin.write` does.

## Short reads and writes, large offsets

`read` loops over `pread` (ReadFile) until the buffer is full or a read returns 0, retrying `EINTR`, at most 1 GiB per
call. `write` loops the same way over `pwrite` (WriteFile) at the offset the handle keeps. Offsets are `i64`; a read
whose end would pass `INT64_MAX` stops there, and a write whose end would pass it fails `invalidInput` and writes
nothing. The runtime refuses a negative read offset (`invalidInput`) though the emitter traps one first. `fstat`
retries `EINTR`. The last write time saturates at the `i64` nanosecond range (before 1677, after 2262).

## Drop and close

A `File` is a `byn_file*` on the runtime heap (descriptor or HANDLE, a writable flag, the write offset). It is
`unique`: a copy is BYN2780, a second handle does not exist, so a double close cannot be written.

- A local closes at the end of its block, or when reassigned (the old handle first); a moved-from local is null and its
  drop does nothing (the spec 027 handle drops, `t81Droppable`).
- A `File` inside a struct, optional, tuple, list, map or union closes when that value is released (`ltree.ownsHeap`
  counts `File`, `bynh_rel_file` drops it).
- A call result no name holds, as a receiver (`(try Io.open(p)).identity()`) or an argument to a plain or `in`
  parameter, is held in a temporary closed at the end of the statement (`ldHoldFile`), in any statement: a `scope`
  body, a `defer` body and a `switch` too, and in a generator a statement that reaches no `yield` while it is held. So
  is a struct, list or tuple holding a `File` that no name holds, read through a field, an index, a tuple item or a
  member (`(try openSource(p)).size`). A loop condition or a `switch` subject closes its temporaries once it has its
  value (`ldLowerReleasing`), so each round of a `while` closes its own.
- In a `scope` body a value holding a `File` closes as anywhere else: a local of a nested block at that block's end,
  one assigned over before the store, a `switch move` subject with its arm (no task borrows them: BYN3002, BYN3004).
  A `File` local of the body's own block closes once the scope has joined its tasks, which may borrow it. A `spawn`
  argument holding a `File` that no local holds, for a plain or `in` parameter, is BYN3225: the task would read it
  after its statement closed it; take it with `move` or hold it in a local of the body.
- A generator cannot hold a `File` (BYN2844).
- A close error is dropped; `sync()` is how a writer learns of a failed write (Q1390 (b)).

## POSIX and Windows

| | POSIX | Windows |
|---|---|---|
| open | `open(O_RDONLY \| O_CLOEXEC)` | `CreateFileW(GENERIC_READ, share read/write/delete, OPEN_EXISTING)` |
| create | `open(O_RDWR \| O_CREAT \| O_TRUNC \| O_CLOEXEC, 0666)` | `CreateFileW(GENERIC_READ \| GENERIC_WRITE, same share, CREATE_ALWAYS)` |
| directory | `fstat` after open, or `EISDIR` | `ERROR_ACCESS_DENIED` and the path is a directory |
| size | `fstat` | `GetFileSizeEx` |
| read at | `pread` | `ReadFile` with an `OVERLAPPED` offset; `ERROR_HANDLE_EOF` is the end |
| write | `pwrite` at the kept offset | `WriteFile` with an `OVERLAPPED` offset |
| sync | `fsync` | `FlushFileBuffers` |
| identity | `fstat`: `st_size`, `st_mtim`, `st_dev`, `st_ino` | `GetFileInformationByHandle`: size, `ftLastWriteTime`, `dwVolumeSerialNumber`, `nFileIndexHigh/Low` |
| close | `close` | `CloseHandle` |

Windows handles are not inherited (no `bInheritHandle`), which matches `O_CLOEXEC`. The share flags let another editor
replace the file while Midad holds it. A synchronous handle's `ReadFile` with an offset also moves the handle's own
pointer; nothing here reads that pointer, since writes name their offset too.

## Identity

`(size, modified, device, file)`, compared with `==`. The same file opened twice has the same identity; a rewrite in
place changes size or time and keeps `device` and `file`; a file renamed over the path has another `file`. An open
handle keeps naming the file it opened, so to learn whether the path now names another file, open the path again and
compare (`(try Io.open(path)).identity()`, closed at the end of the statement).

## Open questions (Q1390)

Untrusted bytes; an explicit `close` that reports errors; 128-bit ReFS ids; `F_FULLFSYNC` on macOS; append, write at
an offset, truncate.
