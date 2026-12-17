# Folder entries in std: `Fs.entries`

Snapshot: 2026-12-17, the design as built.

Date: 2026-12-17. Asked by Dalil (coordination board, "dalil → bayan: std for a file explorer", item 1): a folder's
entries with kind, size, modified time and the hidden flag from one call. Before this, `Io.listDir` gave names only, and
`Fs.fileExists`, `Fs.fileSize` and `Fs.modified` cost three `stat`s per name. Spec text: §15.1 **Folder entries**. Open
questions: Q1392.

## API

```byn
List<DirEntry> Fs.entries(string path) uses fs, alloc fails IoError

public enum EntryKind {
    file
    directory
    symlink
    other
}

public struct DirEntry {
    string name       // the entry's name, not its path
    EntryKind kind
    i64 size          // a file's byte count; 0 for any other kind
    Time modified     // the last write
    bool hidden       // POSIX: a leading `.`; Windows: FILE_ATTRIBUTE_HIDDEN
}
```

`DirEntry` and `EntryKind` are types of the builtin module, as `Os` and `ChildStream` are: a program names them bare,
and a type of its own with the same name comes first. `Io.listDir` is unchanged.

## Choices

- **Under `Fs`, not `Io`.** `Fs` holds the metadata calls (`fileExists`, `fileSize`, `modified`, `realPath`); `Io.listDir`
  stays the names-only call.
- **A struct, not a tuple.** `File.identity()` returns a tuple, but an entry is stored, passed and sorted by a file
  explorer, so it gets a name a signature can write (`List<DirEntry>`).
- **`directory`, not `folder`.** The std names it so everywhere else (`Io.createDirectory`, `IoError.notADirectory`,
  `.isDirectory`).
- **The entry itself, not a link's target.** POSIX `fstatat(dirfd(d), name, AT_SYMLINK_NOFOLLOW)` on each name (one
  call per entry, after `readdir`, through the open folder: no joined path that could pass `PATH_MAX` or name another
  folder if a component of the path is replaced meanwhile); Windows the `WIN32_FIND_DATAW` that
  `FindFirstFileW`/`FindNextFileW` already return, so no extra call at all. A Windows symbolic link or junction (a
  reparse point tagged `IO_REPARSE_TAG_SYMLINK` or `IO_REPARSE_TAG_MOUNT_POINT`, the tag read from `dwReserved0`) is
  `.symlink`; an AF_UNIX socket and the WSL fifo, character and block device tags (`IO_REPARSE_TAG_AF_UNIX`,
  `IO_REPARSE_TAG_LX_FIFO`, `_LX_CHR`, `_LX_BLK`) are `.other`, as POSIX reports them; any other reparse point (a cloud
  placeholder, a deduplicated file) is the file or folder its attributes name. A POSIX fifo, socket or device is
  `.other` (Windows: `FILE_ATTRIBUTE_DEVICE`). A caller that wants the target calls `Fs.realPath` or `Fs.modified` on
  the path.
- **Windows paths made full first.** As .NET's `Directory.EnumerateFileSystemEntries`, the path goes through
  `GetFullPathNameW` before the search: a relative path joins the working folder, and a drive-relative one joins that
  drive's working folder, so `Fs.entries("C:")` lists the folder `C:.` names (the process's working folder when it is on
  `C:`), not `C:\`. A full path that, with the `\*` the search adds, reaches `MAX_PATH` (260) is searched as `\\?\`
  plus the path, or `\\?\UNC\server\share\…` for `\\server\share\…`; a path that already starts `\\?\` or `\\.\` is
  used as given, never prefixed twice.
- **`size` only for files**, saturated at `i64`'s maximum (a Windows size is two 32-bit halves of an unsigned count).
  A directory's `st_size` is file-system specific (4096 on ext4, other values
  elsewhere) and a link's is its target text's length; Windows reports 0 for both. 0 keeps the value portable.
- **`hidden`.** A leading `.` on POSIX (macOS `UF_HIDDEN` is not read: the runtime builds under `_POSIX_C_SOURCE`, where
  `st_flags` is hidden; Q1392 (a)); `FILE_ATTRIBUTE_HIDDEN` on Windows, where a dotfile is not hidden.
- **Order and errors as `Io.listDir`.** Sorted by name in byte order, `.` and `..` left out; a missing path is
  `notFound`, a file `notADirectory`, a path holding NUL `invalidInput`, a name that is not UTF-8 `invalidUtf8`. An entry
  removed between `readdir` and its `fstatat` is left out, not an error.

## C

`byn_fs_entries(path, &ptr, &len, alloc)` fills an array of `byn_fs_entry { byn_str name; int32_t kind; int64_t size;
int64_t modified; bool hidden; }` from `alloc`. The emitter's helper `bynh_fs_entries` copies each record into the
generated `DirEntry` C struct (field by field, so the runtime does not depend on the generated layout), moves the names
into the list and releases the array; a discarded result releases the names. `BYN_RUNTIME_VERSION` 19; the review
fixes above (fstatat, full Windows paths, reparse tags, saturated sizes) 29.

## Tests

`run/fs-entries` (unix): a folder with a file, a folder, a dotfile and a symlink made by `ln -s`, printed in order with
kind, size and hidden flag; each `modified` equals `Fs.modified` of the path (a link's is only checked to be after 1970);
a file is `notADirectory`, a missing path `notFound`, an empty folder has no entries. `run/fs-entries-long-name` (unix):
a name whose joined path passes macOS's `PATH_MAX` is listed. `run/fs-entries-windows` and
`run/fs-entries-windows-paths` (windows): hidden flags, non-ASCII order, `C:x` and `C:`, a folder path past `MAX_PATH`
with and without `\\?\`. `runtime/tests/fs-entries-kind.c`: the Windows kind of each reparse tag (built on every system)
and the size saturation.

## Left from the Dalil request

Items 2 to 6 of the board line are not built: move to Trash (`NSFileManager trashItemAtURL:` / `IFileOperation`),
extended attributes, file watching as a stream, mounted volumes with sizes, a pseudo-terminal child. Each needs new
platform code on three systems and a design of its own.
