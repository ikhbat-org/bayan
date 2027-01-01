# Runtime libc & OS Boundary Audit (Plan 006 W1)

Version: 0.5.11-dev (matches `bayan --version`)
Status: active (enforced by `scripts/ci/runtime-libc-audit.test.sh`)
Sources: `docs/plans/2026-11-07-006-in-band-errors-and-c-boundary.md`, `runtime/libc-uses.txt`, `runtime/bayan-rt.h`, `runtime/bayan-rt.c`

Every C library, OS, and compiler-intrinsic call in `runtime/libc-uses.txt` (296 symbols) is audited here so that return checks, in-band sentinels, interior-NUL boundaries, `errno` protocols, and libc divergences are re-reviewed whenever the pinned toolchain changes.

## 1. Pinned Toolchain & libc Versions

| Component | Pin | Notes |
|---|---|---|
| Zig (`zig cc`) | `0.17.0` | Matches `.zig-version` (checked by `scripts/ci/runtime-libc-audit.test.sh`) |
| Linux static libc (musl) | `1.2.5` | Bundled by Zig `0.17.0` (`libc/musl/src/internal/version.h`) for `x86_64-linux-musl` and `aarch64-linux-musl` |
| Windows mingw-w64 CRT | `UCRT` (`_UCRT`, `__MSVCRT_VERSION__ 0xE00`) | Verified via `zig cc -target x86_64-windows-gnu -x c -dM -E` (`stdio.h`); provides C99-compliant `snprintf` |
| macOS libc | Apple `libSystem` | System SDK; uses `arc4random_buf`, `mach_continuous_time`, `getattrlistbulk` |

## 2. Known In-Band Runtime API Returns

Internal C runtime helpers whose return value uses a sentinel are translated immediately by the emitter into a Bayān optional (`T?`) or error union (`fails`). Each declaration in `runtime/bayan-rt.h` names its Bayān surface (verified by `scripts/ci/runtime-libc-audit.test.sh`).

| Runtime function | Sentinel | Bayān surface | Declaration |
|---|---|---|---|
| `byn_str_position` | `-1` | `string.position` → `i64?` | `runtime/bayan-rt.h:262` |
| `byn_str_last_position` | `-1` | `string.lastPosition` → `i64?` | `runtime/bayan-rt.h:264` |
| `byn_int_parse_at` | `-1` ok, `-2` overflow, else offset | `T.parse` → `fails ParseError` | `runtime/bayan-rt.h:491` |
| `byn_hex_decode` | `-1` ok, else offset | `Hex.decode` → `fails ParseError` | `runtime/bayan-rt.h:498` |
| `byn_map_find` | `-1` | `Map.tryGet` (`V?`), `Map[k]`, `Map.contains` | `runtime/bayan-rt.h:551` |
| `byn_env_get` | `bool` + out param | `Env.get` → `string?` | `runtime/bayan-rt.h` |
| `byn_path_directory_name` | `bool` + out param | `Path.directoryName` → `string?` | `runtime/bayan-rt.h` |

## 3. Locale, Float Parsing, and Hashing Invariants

- **Zero `setlocale` calls:** `runtime/bayan-rt.c` never calls `setlocale` (0 matches, verified by `scripts/ci/runtime-libc-audit.test.sh`).
- **Pure-C float engine:** Float formatting (`byn_w_float`) and parsing (`byn_float_parse` / `f64.tryParse` / `f32.tryParse`) use the runtime's own Ryu/Eisel-Lemire implementation with zero `strtod`/`strtod_l`/`atoi` calls, making float conversion locale- and libc-independent across musl, glibc, macOS, and UCRT. Overflow (`"1e999"`, `"-1e999"`) saturates to IEEE-754 `±inf` (non-null), subnormal underflow (`"1e-999"`) flushes to `0.0`, and malformed text returns `null` (verified in `tests/cases/run/runtime-errno-and-env.byn`).
- **Hashing & CSPRNG:** Map and symbol hashing uses SipHash-1-3 keyed from the OS CSPRNG (`getrandom` on Linux, `arc4random_buf` on macOS, `BCryptGenRandom` via `LoadLibraryExW(L"bcrypt.dll", LOAD_LIBRARY_SEARCH_SYSTEM32)` on Windows), with a deterministic fixed key only under `--test`. No password or message hashing (`crypt`, etc.) exists in the runtime.

## 4. Interior-NUL Rejection Boundaries

Every runtime entry point that hands a `byn_str` to libc or OS APIs rejects embedded `\0` bytes instead of silently truncating at the first NUL (tested in `tests/cases/run/runtime-interior-nul.byn`):

| API family | Runtime function(s) | Behavior on embedded `\0` |
|---|---|---|
| Open / Read / Write | `byn_io_open`, `byn_file_open`, `byn_io_read`, `byn_io_read_text`, `byn_io_write_file` | Returns `IoError` (`ENOENT` / `BYN_IO_INVALID_INPUT`) |
| Directory listing & FS ops | `byn_io_list_dir`, `byn_fs_entries`, `byn_fs_remove`, `byn_fs_rename`, `byn_fs_copy`, `byn_fs_real_path`, `byn_fs_xattr_*` | Returns `IoError` (`BYN_IO_NOT_FOUND` / `BYN_IO_INVALID_INPUT`) |
| File existence | `byn_fs_file_exists` | Returns `false` (Plan 006 W1/W3) |
| Process execution | `byn_spawn_refuse` (`Io.run`, `Io.start` program, argv, directory, env keys & values) | Returns `IoError` (`BYN_IO_NOT_FOUND` / `BYN_IO_OTHER` / `BYN_IO_INVALID_INPUT`) |
| Environment lookup | `byn_env_get` (`Env.get`) | Returns `false` (`null` in Bayān) on POSIX and Windows |
| Path normalization | `byn_path_full`, `byn_path_relative` | Panics with explicit NUL error |

## 5. `errno` Protocol Audit

- **`readdir` (`byn_io_list_dir`, `byn_fs_entries_each`):** sets `errno = 0` immediately before every `readdir(d)` call and reads `errno` only when `readdir` returns `NULL`.
- **`fread` / `fwrite` / `fclose` (`byn_io_read`, `byn_io_write_file`):** sets `errno = 0` before `fread`/`fwrite`, checks `ferror(f)` or short write count before reading `errno`, and checks `fclose(f) != 0` independently.
- **`stdout` flush (`byn_out_flush`):** sets `errno = 0` before `fwrite` and `fflush`, checks return value before inspecting `errno == EPIPE`.
- **`waitpid` / `WaitForSingleObject` / `GetExitCodeProcess`:** retries only `EINTR` and routes all wait outcomes through the L031 status mapper (`runtime/tests/wait-status.c`).
- **`clock_gettime` / `QueryPerformanceCounter`:** checked at every call site (`byn_io_monotonic_nanos`, `byn_uptime_os`, `byn_time_now`, `byn_handler_ms`).

## 6. Complete `runtime/libc-uses.txt` Audit (300 symbols)

| Symbol | Platform | Return check / protocol | Locations |
|---|---|---|---|
| `AcquireSRWLockExclusive` | Windows | cannot fail: blocking SRW lock acquire (void) | `bayan-rt.c:137,14325,14340 (+4)` |
| `AssignProcessToJobObject` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8200,13225` |
| `CancelIoEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11702,13801,13807` |
| `CancelSynchronousIo` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:14295,14298,14309 (+2)` |
| `CloseHandle` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5638,6067,6081 (+47)` |
| `CommandLineToArgvW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5336,7963` |
| `CompareStringOrdinal` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6095,8085` |
| `ConvertFiberToThread` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:12017,12618` |
| `ConvertThreadToFiberEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10135` |
| `CopyFileW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6381,6386` |
| `CreateDirectoryW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5996` |
| `CreateEventW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13772,13833` |
| `CreateFiberEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10145`, `bayan-rt.h:1059` |
| `CreateFileA` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13187` |
| `CreateFileMappingW` | Windows | checked at call site (mapped to `IoError` in `byn_io_map`) | `bayan-rt.c:7680` |
| `CreateFileW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5632,6054,6075 (+5)` |
| `CreateIoCompletionPort` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11428,11543,12074 (+1)` |
| `CreateJobObjectW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8153,13158` |
| `CreateNamedPipeA` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13182` |
| `CreatePipe` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8163` |
| `CreateProcessW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8191,8950,8977 (+1)` |
| `CreateSymbolicLinkW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7065` |
| `CreateThread` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8231,8235,8238 (+3)` |
| `DeleteCriticalSection` | Windows | cannot fail: teardown (void) | `bayan-rt.c:12908,12926` |
| `DeleteFiber` | Windows | cannot fail: fiber teardown (void) | `bayan-rt.c:10179,12013` |
| `DeleteFileW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5902,5906` |
| `DeviceIoControl` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6999` |
| `EnterCriticalSection` | Windows | cannot fail: blocking critical section acquire (void) | `bayan-rt.c:12818,12850,12860 (+3)` |
| `FindClose` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5791,5856,6879` |
| `FindFirstFileW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5788,5838,6854`, `bayan-rt.h:931` |
| `FindNextFileW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5854,6877` |
| `FlushFileBuffers` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6291,7484`, `bayan-rt.h:1016` |
| `FreeEnvironmentStringsW` | Windows | cannot fail: teardown on valid pointer | `bayan-rt.c:8131` |
| `GetActiveProcessorCount` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7604` |
| `GetCommandLineW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5336` |
| `GetCurrentFiber` | Windows | cannot fail: returns current fiber pointer | `bayan-rt.c:10135` |
| `GetCurrentProcess` | Windows | cannot fail: returns pseudo-handle | `bayan-rt.c:3579` |
| `GetCurrentProcessId` | Windows | cannot fail: returns current PID | `bayan-rt.c:5635,7676,13179` |
| `GetEnvironmentStringsW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8091` |
| `GetEnvironmentVariableW` | Windows | checked: interior NUL rejected, `ERROR_ENVVAR_NOT_FOUND` maps to `null`, empty string to `""` | `bayan-rt.c:5630,5732,8017 (+1)` |
| `GetExitCodeProcess` | Windows | checked: L031 unified status mapper; failed wait/query maps to `IoError`, never exit 0 or 259 | `bayan-rt.c:8249,11478,11667 (+1)`, `bayan-rt.h:655,1237` |
| `GetFileAttributesExW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6476`, `bayan-rt.h:921` |
| `GetFileAttributesW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5784,5820,5998 (+7)` |
| `GetFileInformationByHandle` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6085,6086,6361 (+3)`, `bayan-rt.h:1018` |
| `GetFileInformationByHandleEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7100,7111` |
| `GetFileSizeEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7392`, `bayan-rt.h:1006` |
| `GetFileTime` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6449` |
| `GetFileType` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8188,11534` |
| `GetFinalPathNameByHandleW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6527,6531` |
| `GetFullPathNameW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:4651,4665,4669 (+3)` |
| `GetLastError` | Windows | cannot fail: reads thread-local Windows error | `bayan-rt.c:4604,5628,5733 (+81)` |
| `GetLongPathNameW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:4557,4560,4600` |
| `GetModuleFileNameW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7540,7547` |
| `GetModuleHandleW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10127,11535` |
| `GetOverlappedResult` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13808,13840,13844` |
| `GetProcAddress` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:4934,9750,11535` |
| `GetQueuedCompletionStatus` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11501,11512,12811 (+2)`, `bayan-rt.h:1220` |
| `GetStdHandle` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8183` |
| `GetSystemDirectoryW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9681` |
| `GetSystemTimeAsFileTime` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6390` |
| `GetSystemTimePreciseAsFileTime` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9773` |
| `InitializeConditionVariable` | Windows | cannot fail: initializes condvar (void) | `bayan-rt.c:12902,12903` |
| `InitializeCriticalSection` | Windows | cannot fail: initializes critical section (void) | `bayan-rt.c:12901` |
| `InitializeSRWLock` | Windows | cannot fail: initializes SRW lock (void) | `bayan-rt.c:140` |
| `InterlockedCompareExchange` | Windows | cannot fail: atomic Win32 intrinsic (main IOCP port claim) | `bayan-rt.c:11695` |
| `InterlockedCompareExchange64` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:117,16757` |
| `InterlockedCompareExchangePointer` | Windows | cannot fail: atomic Win32 intrinsic (main IOCP port init) | `bayan-rt.c:11680,11684` |
| `InterlockedDecrement64` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:15216` |
| `InterlockedExchange` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:11622` |
| `InterlockedExchange64` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:118,120,16757` |
| `InterlockedExchangeAdd64` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:119,16757` |
| `InterlockedIncrement` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:13180` |
| `InterlockedIncrement64` | Windows | cannot fail: atomic Win32 intrinsic | `bayan-rt.c:15206` |
| `IsThreadAFiber` | Windows | cannot fail: returns bool | `bayan-rt.c:10135,12016,12569 (+1)`, `bayan-rt.h:1137` |
| `K32GetProcessMemoryInfo` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3579` |
| `LeaveCriticalSection` | Windows | cannot fail: releases critical section (void) | `bayan-rt.c:12829,12858,12864 (+3)` |
| `LoadLibraryExW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:4933,9749` |
| `LocalFree` | Windows | cannot fail: frees CommandLineToArgvW buffer | `bayan-rt.c:5351` |
| `MapViewOfFile` | Windows | checked at call site (mapped to `IoError` in `byn_io_map`) | `bayan-rt.c:7686` |
| `MoveFileExW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6158,6168,6195 (+1)`, `bayan-rt.h:898,902` |
| `MultiByteToWideChar` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5387,5390,5617 (+1)` |
| `OpenProcess` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11596` |
| `PeekNamedPipe` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13748,13865` |
| `PostQueuedCompletionStatus` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11435,11623,11784 (+9)` |
| `QueryPerformanceCounter` | Windows | checked: panics on false; cannot fail on Windows XP+ | `bayan-rt.c:9716,9719` |
| `QueryPerformanceFrequency` | Windows | checked: panics on false or freq <= 0; cannot fail on Windows XP+ | `bayan-rt.c:9716,9719` |
| `ReadFile` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5507,7422,8052 (+13)`, `bayan-rt.h:983,1221` |
| `RegisterWaitForSingleObject` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11368,11634,11673`, `bayan-rt.h:1223` |
| `ReleaseSRWLockExclusive` | Windows | cannot fail: releases SRW lock (void) | `bayan-rt.c:138,14331,14336 (+8)` |
| `RemoveDirectoryW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6018` |
| `ResumeThread` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8201,13225` |
| `S_ISLNK` | POSIX | cannot fail: stat mode macro | `bayan-rt.c:6678` |
| `S_ISREG` | POSIX | cannot fail: stat mode macro | `bayan-rt.c:5425,6270,6682` |
| `SetConsoleCtrlHandler` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11745,11818` |
| `SetFileCompletionNotificationModes` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13192` |
| `SetFileTime` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6391,6510` |
| `SetHandleInformation` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8176,8177,8178` |
| `SetInformationJobObject` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8154,13159,13396` |
| `SetLastError` | Windows | cannot fail: sets thread-local error (void) | `bayan-rt.c:5641,5731,6057 (+1)` |
| `Sleep` | Windows | cannot fail: sleeps thread (void) | `bayan-rt.c:409,14382` |
| `SleepConditionVariableCS` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:12820,12887` |
| `SleepConditionVariableSRW` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:14326,14470` |
| `SwitchToFiber` | Windows | cannot fail: switches fiber context (void) | `bayan-rt.c:10168`, `bayan-rt.h:1059` |
| `SwitchToThread` | Windows | cannot fail: yields timeslice | `bayan-rt.c:14381,15185` |
| `TerminateJobObject` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8205,8263,13457 (+1)`, `bayan-rt.h:1287,1314` |
| `TerminateProcess` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8205,13227` |
| `TryAcquireSRWLockExclusive` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:139` |
| `UnmapViewOfFile` | Windows | teardown on valid mapped view in `byn_mapped_file_drop` | `bayan-rt.c:7752` |
| `UnregisterWaitEx` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11474,11713` |
| `WaitForMultipleObjects` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:13794` |
| `WaitForSingleObject` | Windows | checked: L031 unified status mapper; failed wait/query maps to `IoError`, never exit 0 or 259 | `bayan-rt.c:8206,8244,8259 (+9)`, `bayan-rt.h:654` |
| `WakeAllConditionVariable` | Windows | cannot fail: wakes waiters (void) | `bayan-rt.c:12852,12863,14330 (+2)` |
| `WakeConditionVariable` | Windows | cannot fail: wakes waiter (void) | `bayan-rt.c:12876,12922,14467` |
| `WideCharToMultiByte` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5344,5348,5743 (+9)` |
| `WriteFile` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5637,7461,8069 (+3)` |
| `_NSGetExecutablePath` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7569,7572` |
| `__asan_unpoison_memory_region` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:10232` |
| `__asm__` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9930,9959` |
| `__atomic_add_fetch` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:127,130,8669 (+2)` |
| `__atomic_compare_exchange_n` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:3416,13028,16765` |
| `__atomic_exchange_n` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:128,16763` |
| `__atomic_fetch_add` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:16762` |
| `__atomic_fetch_and` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:8736` |
| `__atomic_fetch_or` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:8675` |
| `__atomic_load_n` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:125,3415,3428 (+28)`, `bayan-rt.h:725` |
| `__atomic_store_n` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:126,5181,8588 (+20)`, `bayan-rt.h:706` |
| `__atomic_sub_fetch` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:8672,8678,15218` |
| `__atomic_thread_fence` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:13066` |
| `__has_feature` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9804,9807,9808 (+2)` |
| `__sanitizer_finish_switch_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:10197` |
| `__sanitizer_start_switch_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:10268` |
| `__tsan_create_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9828,10254` |
| `__tsan_destroy_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9829,10283` |
| `__tsan_get_current_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9827,10271` |
| `__tsan_switch_to_fiber` | Compiler builtin | cannot fail: compiler/sanitizer intrinsic | `bayan-rt.c:9830,10272` |
| `_exit` | POSIX | cannot fail: noreturn process termination | `bayan-rt.c:8622,8873,8889` |
| `_fileno` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:108,109,5490` |
| `_get_osfhandle` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11547,11572,14393` |
| `_getmaxstdio` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:11567` |
| `_msize` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3395,3404` |
| `_read` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:14522` |
| `_set_invalid_parameter_handler` | Windows | cannot fail: installs CRT handler | `bayan-rt.c:11571,11573,14392 (+1)` |
| `_setmode` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:108,109,5490 (+1)` |
| `_wcsnicmp` | Windows | cannot fail: bounded case-insensitive compare | `bayan-rt.c:7991` |
| `_wfopen` | Windows | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5394` |
| `abort` | C11 (all) | cannot fail: noreturn abnormal termination | `bayan-rt.c:146,149,257 (+15)`, `bayan-rt.h:148,149` |
| `access` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6050,6052,6054 (+7)`, `bayan-rt.h:924` |
| `arc4random_buf` | macOS | cannot fail: BSD/macOS CSPRNG fills buffer (void) | `bayan-rt.c:53,4949` |
| `atexit` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:750,762,3429 (+2)` |
| `calloc` | C11 (all) | checked: panics `out of memory` on NULL | `bayan-rt.c:622,3863,8700 (+19)`, `bayan-rt.h:403` |
| `chdir` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8880` |
| `clearerr` | C11 (all) | cannot fail: clears stream error indicator (void) | `bayan-rt.c:5431,5525` |
| `clock_gettime` | POSIX | checked: panics on non-zero in monotonic/uptime/wall clocks; returns 0 in signal handler | `bayan-rt.c:6,8529,9726 (+2)` |
| `close` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3569,5379,5408 (+50)`, `bayan-rt.h:443,997` |
| `closedir` | POSIX | cannot fail: directory handle teardown after read | `bayan-rt.c:5882,5887,6900 (+1)` |
| `dirfd` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:80,6897` |
| `dup2` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8879` |
| `execvp` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8372,8883,8884` |
| `exit` | C11 (all) | cannot fail: noreturn process termination | `bayan-rt.c:577,750,3397 (+25)`, `bayan-rt.h:440,443` |
| `fchmod` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6349` |
| `fclonefileat` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:70,6275`, `bayan-rt.h:907` |
| `fclose` | C11 (all) | checked: `errno = 0` before I/O, `ferror`/count checked before reading `errno`, mapped to `IoError` | `bayan-rt.c:3424,5449,5574 (+2)` |
| `fcntl` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:30,34,54 (+8)` |
| `fdopen` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5405` |
| `ferror` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5447,5523,9311` |
| `fflush` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:431,514,576 (+13)` |
| `fileno` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5425` |
| `flock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:55,7665`, `bayan-rt.h:1041,1046` |
| `fopen` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3421,9294,9334` |
| `fork` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:82,8819,8835 (+2)`, `bayan-rt.h:1267` |
| `fprintf` | C11 (all) | best-effort diagnostic/console output (stderr/stdout) | `bayan-rt.c:385,574,829 (+7)` |
| `fputc` | C11 (all) | best-effort diagnostic/console output (stderr/stdout) | `bayan-rt.c:386,575,815 (+3)` |
| `fputs` | C11 (all) | best-effort diagnostic/console output (stderr/stdout) | `bayan-rt.c:383,572,813 (+6)` |
| `fread` | C11 (all) | checked: `errno = 0` before I/O, `ferror`/count checked before reading `errno`, mapped to `IoError` | `bayan-rt.c:5443,5519,9307` |
| `free` | C11 (all) | cannot fail: heap teardown (void) | `bayan-rt.c:250,443,587 (+272)`, `bayan-rt.h:426,727` |
| `fseek` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5427,5431` |
| `fstat` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5425,6265,6326 (+4)`, `bayan-rt.h:1006,1018` |
| `fstatat` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6676,6706,6738 (+1)` |
| `fstatfs` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7659` |
| `fsync` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6309,7487`, `bayan-rt.h:910,1016` |
| `ftell` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5428` |
| `ftruncate` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6332` |
| `fwrite` | C11 (all) | checked: `errno = 0` before I/O, `ferror`/count checked before reading `errno`, mapped to `IoError` | `bayan-rt.c:384,573,737 (+7)` |
| `getattrlistbulk` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:80,6737,6753` |
| `getcwd` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:4684,8348,8368` |
| `getenv` | C11 (all) | checked: interior NUL rejected (`false`), NULL maps to `string?` `null` | `bayan-rt.c:3420,3493,3590 (+8)` |
| `getpgrp` | POSIX | cannot fail: POSIX specifies getpgrp always succeeds | `bayan-rt.c:13588` |
| `getpid` | POSIX | cannot fail: POSIX specifies getpid always succeeds | `bayan-rt.c:7678,8840,13589` |
| `getppid` | POSIX | cannot fail: POSIX specifies getppid always succeeds | `bayan-rt.c:8873` |
| `getrandom` | Linux | checked: retries `EINTR`, panics on error | `bayan-rt.c:4940` |
| `getrlimit` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10217,10320` |
| `getxattr` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:72,7170,7176` |
| `ioctl` | Linux | checked at call site (`FS_IOC_GETFLAGS` in `byn_fs_case_rule`; `ENOTTY`/`EOPNOTSUPP`/`ENOSYS`/`EINVAL` -> `unknown`) | `bayan-rt.c:6340` |
| `kill` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7838,7951,7955 (+22)`, `bayan-rt.h:1323,1326` |
| `listxattr` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:74,7172,7178` |
| `longjmp` | C11 (all) | cannot fail: noreturn non-local jump | `bayan-rt.c:490,496,504` |
| `lstat` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5800,5938,5944 (+3)`, `bayan-rt.h:931,945` |
| `mach_continuous_time` | macOS | cannot fail: monotonic tick counter | `bayan-rt.c:9742`, `bayan-rt.h:694` |
| `mach_task_self` | macOS | cannot fail: returns current Mach task port | `bayan-rt.c:3556` |
| `mach_timebase_info` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9741` |
| `malloc` | C11 (all) | checked: panics `out of memory` on NULL | `bayan-rt.c:391,424,3400 (+83)`, `bayan-rt.h:354,686` |
| `malloc_size` | macOS | cannot fail: returns usable size or 0 | `bayan-rt.c:3395,3400,3401` |
| `malloc_usable_size` | Linux | cannot fail: returns usable size or 0 | `bayan-rt.c:3395,3406,3407` |
| `memchr` | C11 (all) | checked: NULL return handled at every call site | `bayan-rt.c:4888,4900,5382 (+18)` |
| `memcmp` | C11 (all) | cannot fail: pure byte comparison | `bayan-rt.c:523,2471,2476 (+12)` |
| `memcpy` | C11 (all) | cannot fail: bounds-checked non-overlapping copy | `bayan-rt.c:442,474,494 (+103)` |
| `memmove` | C11 (all) | cannot fail: bounds-checked overlapping copy | `bayan-rt.c:6653,6657,6661 (+1)` |
| `memset` | C11 (all) | cannot fail: bounds-checked byte fill | `bayan-rt.c:651,3577,5058 (+33)` |
| `mkdir` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5958,5960,5972` |
| `mmap` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9894,10227`, `bayan-rt.h:1058` |
| `mprotect` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10229` |
| `munmap` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10286,12042` |
| `nanosleep` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8563,8572,8761` |
| `open` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:355,587,3560 (+33)`, `bayan-rt.h:127,534` |
| `opendir` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5868,6891` |
| `pathconf` | macOS | checked at call site (`_PC_CASE_SENSITIVE` in `byn_fs_case_rule`; `errno = 0` before call) | `bayan-rt.c:6321` |
| `pause` | POSIX | cannot fail: blocks until signal | `bayan-rt.c:411` |
| `pipe` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8188,8415,8416 (+45)`, `bayan-rt.h:1215,1217` |
| `pipe2` | Linux | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8416,8435` |
| `poll` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:35,8786,9577 (+24)`, `bayan-rt.h:630,1160` |
| `posix_spawn_file_actions_adddup2` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9062,9063,9064` |
| `posix_spawn_file_actions_destroy` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9086` |
| `posix_spawn_file_actions_init` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9061` |
| `posix_spawnattr_destroy` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9081` |
| `posix_spawnattr_init` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9068` |
| `posix_spawnattr_setflags` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9070` |
| `posix_spawnattr_setpgroup` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9072` |
| `posix_spawnattr_setsigdefault` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9077` |
| `posix_spawnattr_setsigmask` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:9078,9079` |
| `posix_spawnp` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8332,9053,9080 (+1)` |
| `prctl` | Linux | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:46,8873` |
| `pread` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7431`, `bayan-rt.h:983` |
| `printf` | C11 (all) | best-effort diagnostic/console output (stderr/stdout) | `bayan-rt.c:9199,9200,9201 (+12)` |
| `pthread_attr_destroy` | POSIX | cannot fail: teardown on initialized attr | `bayan-rt.c:10349` |
| `pthread_attr_init` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10340` |
| `pthread_attr_setstacksize` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10347` |
| `pthread_cond_destroy` | POSIX | cannot fail: teardown on idle condvar | `bayan-rt.c:10048,10352,10385 (+1)` |
| `pthread_cond_init` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10037,10335,12739` |
| `pthread_cond_signal` | POSIX | cannot fail: wake on initialized condvar | `bayan-rt.c:10368,10381,12721 (+1)` |
| `pthread_cond_wait` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10299,12664` |
| `pthread_create` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10348,12095,12744` |
| `pthread_equal` | POSIX | cannot fail: compares pthread_t values | `bayan-rt.c:8784` |
| `pthread_exit` | POSIX | cannot fail: noreturn thread exit | `bayan-rt.c:10302` |
| `pthread_join` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:10384,12280,12760` |
| `pthread_key_create` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:257` |
| `pthread_mutex_destroy` | POSIX | cannot fail: teardown on unlocked mutex | `bayan-rt.c:158,252,12763` |
| `pthread_mutex_init` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:155,269,12738` |
| `pthread_mutex_lock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:146,8778,10309 (+10)` |
| `pthread_mutex_trylock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:152` |
| `pthread_mutex_unlock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:149,8783,10301 (+15)` |
| `pthread_once` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:270` |
| `pthread_rwlock_rdlock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8449` |
| `pthread_rwlock_unlock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8445,8452` |
| `pthread_rwlock_wrlock` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8441` |
| `pthread_self` | POSIX | cannot fail: returns current pthread_t | `bayan-rt.c:8587,8784` |
| `pthread_setspecific` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:271` |
| `pthread_sigmask` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8477,8494,8619 (+28)` |
| `putchar` | C11 (all) | best-effort diagnostic/console output (stderr/stdout) | `bayan-rt.c:9358,9366,9368` |
| `pwrite` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7469` |
| `qsort` | C11 (all) | cannot fail: in-place sort (void) | `bayan-rt.c:5893,6924,7276 (+1)` |
| `raise` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:744,3499,8458 (+6)` |
| `read` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:1808,3434,3445 (+129)`, `bayan-rt.h:487,514` |
| `readdir` | POSIX | checked: `errno = 0` before call, `errno` inspected when NULL returned | `bayan-rt.c:5874,6710,6716` |
| `readlink` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7023,7579` |
| `realloc` | C11 (all) | checked: panics `out of memory` on NULL | `bayan-rt.c:3640,3642,3677 (+14)`, `bayan-rt.h:354` |
| `realpath` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3,6554,7572` |
| `removexattr` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:75,7173,7179` |
| `rename` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6039,6123,6178 (+2)`, `bayan-rt.h:611,898` |
| `renameatx_np` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:65,6220`, `bayan-rt.h:902` |
| `rewinddir` | POSIX | cannot fail: resets directory stream (void) | `bayan-rt.c:6910` |
| `rmdir` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6027` |
| `sched_yield` | POSIX | cannot fail: cooperative yield hint | `bayan-rt.c:15187` |
| `setjmp` | C11 (all) | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:541`, `bayan-rt.h:99,106` |
| `setpgid` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8879` |
| `setxattr` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:73,7171,7177` |
| `sigaction` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8611,8615,8631 (+23)` |
| `sigaddset` | POSIX | cannot fail: valid signal number | `bayan-rt.c:8476,8491,8524 (+4)` |
| `sigemptyset` | POSIX | cannot fail: clears signal set | `bayan-rt.c:8475,8490,8523 (+12)` |
| `sigfillset` | POSIX | cannot fail: fills signal set | `bayan-rt.c:8837,9075,12093 (+1)` |
| `sigismember` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8474,8487,8560` |
| `sigpending` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8473,8486,8558` |
| `sigtimedwait` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:8492` |
| `snprintf` | C11 (all) | checked: fixed-size buffers; UCRT/musl/glibc/macOS are C99-compliant | `bayan-rt.c:553,661,693 (+33)` |
| `stat` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:41,5424,5798 (+35)`, `bayan-rt.h:921,956` |
| `strchr` | C11 (all) | checked: NULL return handled | `bayan-rt.c:8310,8347,8364` |
| `strcmp` | C11 (all) | cannot fail: pure NUL-terminated comparison | `bayan-rt.c:5880,6713,6795 (+1)` |
| `strlen` | C11 (all) | cannot fail: pure NUL-terminated length | `bayan-rt.c:563,4686,5359 (+27)` |
| `strnlen` | C11 (all) | cannot fail: bounded length | `bayan-rt.c:7267` |
| `symlink` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5763,6023,7044 (+1)`, `bayan-rt.h:951` |
| `syscall` | Linux | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:48,6224` |
| `sysconf` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:7606,9997,10025` |
| `task_info` | macOS | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:3556` |
| `unlink` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:5915,6031` |
| `utimensat` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:6515` |
| `waitid` | POSIX | checked: L031 unified status mapper; failed wait/query maps to `IoError`, never exit 0 or 259 | `bayan-rt.c:9652` |
| `waitpid` | POSIX | checked: L031 unified status mapper; failed wait/query maps to `IoError`, never exit 0 or 259 | `bayan-rt.c:8542,8900,9622 (+9)`, `bayan-rt.h:654,659` |
| `wcschr` | Windows | checked: NULL return handled | `bayan-rt.c:8027,8031,8081 (+1)` |
| `wcscmp` | Windows | cannot fail: pure wide-string comparison | `bayan-rt.c:5847,6863` |
| `wcscpy` | Windows | cannot fail: sized buffer copy | `bayan-rt.c:5779,5780,8020 (+1)` |
| `wcslen` | Windows | cannot fail: pure wide-string length | `bayan-rt.c:5771,5776,5829 (+14)` |
| `wcsrchr` | Windows | checked: NULL return handled | `bayan-rt.c:8023` |
| `write` | POSIX | checked at call site (mapped to `IoError`, `bool`, or panic) | `bayan-rt.c:782,974,6039 (+34)`, `bayan-rt.h:691,918` |
