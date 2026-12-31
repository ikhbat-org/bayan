section: Fixed

- Fixed memory leaks in `assert` array-diff panic formatting (`byn_panic_with_diff_bufs`), temporary `Set<T>` arguments passed to `Set.subtract`, temporary subjects of optional chains (`?.`), and temporary `Utf8.decode` text values.
