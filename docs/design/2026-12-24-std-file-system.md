# File system in std: exclusive names, links, `Fs.info`, extended attributes

Snapshot: 2026-12-24, the design as built.

Asked by Dalil (a file manager), Lawh and Midad. Spec text: §15.1 **Exclusive names**, **Links and file facts**,
**Extended attributes** and **Clones**. Open questions: Q1423 to Q1428.

## API

```byn
void Fs.rename(string path, to: string target, replacing: bool = true) uses fs fails IoError
File Io.create(string path, replacing: bool = true) uses fs, alloc fails IoError
void Fs.syncDirectory(string path) uses fs fails IoError
string Fs.readLink(string path) uses fs, alloc fails IoError
void Fs.symlink(string path, to: string target) uses fs fails IoError
FileInfo Fs.info(string path, followingLinks: bool = true) uses fs fails IoError
List<u8>? Fs.extendedAttribute(string path, name: string) uses fs, alloc fails IoError
void Fs.setExtendedAttribute(string path, name: string, to: ReadOnlySpan<u8> bytes) uses fs fails IoError
List<string> Fs.extendedAttributes(string path) uses fs, alloc fails IoError
void Fs.removeExtendedAttribute(string path, name: string) uses fs fails IoError
void Fs.clone(string path, to: string target) uses fs fails IoError

public enum FileKind { file, directory, symlink, fifo, socket, characterDevice, blockDevice, other }
public struct FileInfo {
    FileKind kind
    i64 size            // a file's byte count; 0 for any other kind
    Instant modified    // the last write
    Instant accessed    // the last read
    Instant? changed    // the last change of content or facts
    Instant? created
    u32? mode           // permission bits; null on Windows
    u64 device
    u64 file
}
```

An option with a default is a second builtin function under a key of its own (`"Fs.rename(replacing)"`), chosen when the
call names the option (`t9NamedForm`, as `Utf8.decode(invalid:)` is). A call without it emits the C it always did, and a
`bool` cannot be passed without its name.

## What each system does

| Call | macOS | Linux | Windows |
|---|---|---|---|
| `rename(replacing: false)` | `renameatx_np(RENAME_EXCL)` | `renameat2(RENAME_NOREPLACE)`, the system call | `MoveFileExW` without `MOVEFILE_REPLACE_EXISTING` |
| `create(replacing: false)` | `O_CREAT \| O_EXCL` | the same | `CREATE_NEW` |
| `syncDirectory` | `fsync` | `fsync` | checks the path, flushes nothing |
| `readLink` | `readlink` | `readlink` | `FSCTL_GET_REPARSE_POINT` |
| `symlink` | `symlink` | `symlink` | `CreateSymbolicLinkW` |
| `info` | `stat`, `lstat` | the same | `GetFileInformationByHandle(Ex)` |
| extended attributes | `getxattr` and the others | the same | `unsupported` |
| `clone` | `fclonefileat` | `unsupported` | `unsupported` |

- **No check followed by an act.** Where the one-step call is missing, the answer is `unsupported`. Linux answers `EINVAL`
  both for a file system without the flag and for a directory moved into itself; both are `unsupported`.
- **A name renamed to itself** with `replacing: false` is the system's answer: macOS succeeds, which is what lets a rename
  that only changes letter case work there; Linux says `alreadyExists`.
- **`syncDirectory` on Windows.** No call flushes one directory: `FlushFileBuffers` needs a handle open for writing. NTFS
  journals a rename, so after a crash it is there whole or not at all, though perhaps not yet.
- **A Windows link has a kind**, file or folder, so `Fs.symlink` looks at the target, from the link's folder when it is
  relative. A target that does not exist makes a file link. `/` in the target becomes `\`, the only separator in a link.
- **`Fs.info` on Windows** follows links only; another reparse point (a cloud placeholder, a socket) is read as it is.

## `Fs.entries` in bulk

On macOS the entries are read with `getattrlistbulk`, up to about 600 for each system call, instead of one `fstatat` per
name. The call answers with the folder's own record of a name. For a mount point, a trigger that mounts and a firmlink
that is not what `fstatat` reads, so those entries are still read with `fstatat`, as is one the file system answered in
part. (Without this, 15 entries of `/` and `/System/Volumes` had another `modified`.) `ENOTSUP`, "this file system has no
bulk call", restarts with one `fstatat` per name; any other error is the result.

Ten listings of a folder of 2,131 files took 37 to 46 ms, against 71 to 72 ms before (M-series Mac under other load).

## Tests

`run/fs-rename-replacing`, `run/fs-create-new` (every system), `run/fs-links`, `run/fs-info`, `run/fs-extended-attributes`,
`run/fs-clone` (POSIX). `runtime/tests/fs-entries-bulk.c`: the bulk read against one `fstatat` per name, over a folder with
each kind of entry and over the system's own folders, and both error roads. `runtime/tests/fs-entries-kind.c`: the Windows
kinds and the target in a Windows reparse buffer, built on every system. The rest of the Windows code compiles
(`zig cc -target x86_64-windows-gnu`) and has not been run.
