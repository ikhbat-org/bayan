# Kept traces for T11 (spec 020, R3/R11/R27)

Hand-trimmed records of `strace -f -e trace=file,process,network` output (stderr format, `[pid N]` prefixes; the nightly records with `-o`, which prefixes every line with `N  `): the exact format `parse-trace` and `verify`
read, kept small so the test blocks of tools/selfhost/result-cache.byn run them on any host with no strace — they are
inputs the tests read, not recordings the tests make. Paths inside the checkout are relative and resolve against the
`root` argument, so the traces work at any checkout path. One per observation kind and per bar reason, plus a
created-first case:

- read.trace — every read call: `openat`, `open`, `stat`, `newfstatat`, `statx`, `access`, `faccessat`, `readlink`,
  two of them outside the checkout
- exec.trace — the tool's `execve` and a cloned child's `execve` of cc, with a `+++ exited +++` note that is no syscall
- lookup-failed.trace — the read calls and an `execve` that each failed with `= -1 ENOENT`
- list.trace — `getdents64` after an `O_DIRECTORY` `openat`, once against the working directory and once relative to
  a directory fd
- created-first.trace — `mkdir`, an `O_CREAT` open, a `rename` and the reads of what they made (R3: none of it is a
  read outside)
- resumed.trace — `<unfinished ...>`/`<... resumed>` pairs of two processes, cut mid-argument
- children.trace — a `clone` handing the child the parent's open fd, a `chdir`, and the relative open after it
- network.trace — `socket` and `connect` with AF_INET and AF_INET6 addresses (R11)
- tracked-write.trace — a read then a write of `runtime/bayan-rt.c`, and a write of `scripts/test.sh`, both tracked
  files of the checkout (R11)
- volatile.trace — `/etc/ld.so.cache` outside the volatile rows, `/etc/ssl/cert.pem` on one, `/opt/cc/lib/libz.a`
  under a `root` row (R11)
- undeclared.trace — a read of `notes/notes.md`, outside the part's declared inputs (R11, R27)
- hard-link.trace — git's object write in a repository the run made (an `O_EXCL` `tmp_obj_*`, `link` to its object
  name, `unlink`; from the wp1 scripts trace) and a later lookup there, none a read outside; then a `link` of a file
  the run never made into another made directory, whose later lookup stays UNDECLARED (R3)
- symlink-read.trace — a `symlink` the run made to a file that predates it: the `readlink` of the link is the run's own,
  the read through it is UNDECLARED (R3)
- symlink-deleted.trace, symlink-repointed.trace, symlink-chain.trace, symlink-loop.trace, symlink-own.trace — links
  the run made under `tmp/t020-vlink` (the test passes it as the scratch, empty at verify) and read through: deleted
  after the read (and one outside the scratch), re-pointed by a `rename` between two reads, a relative directory
  target and a two-link chain, a loop, and a link to a file the run made in the scratch. Each read is judged by the
  target its link held at the call (020 T13a follow-up V)
