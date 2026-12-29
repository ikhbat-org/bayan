# 034: the bundled toolchain, measured

Status: measured; two owner decisions open (last section)
Release: unscheduled
Sources: `./034-spec.md` R5, `./034-tasks.md` C1 to C5; LLVM's release files on GitHub; Apple's agreement, linked below

Measured 2026-12-23 with LLVM 23.1.5, the newest release with an official build for all five hosts below. LLVM has published no macOS x64 build since 20.1.7.

## C1: size of clang + lld

Sizes in MB (10^6 bytes). "Official" is LLVM's whole download. "Trimmed" is `clang`, `lld` and clang's own headers from it, stripped, packed with `zstd -19`.

| Host | Official (.tar.zst) | Trimmed, unpacked | Trimmed, packed |
|---|---|---|---|
| macOS arm64 | 871 | 291 + 16 headers | 74 |
| Linux x64 | 1199 | 391 + 16 | 103 (xz 96) |
| Linux arm64 | 1102 | 439 + 16 | 120 (xz 104) |
| Windows x64 | 276 | 190 + 16 | 56 (xz 53) |
| Windows arm64 | 258 | 172 + 15 | 53 (xz 46) |
| macOS x64 | none | - | - |
| Linux x64, our own build | - | 137 + 15 | 41 (xz 37) |

- The last row is one program that is both `clang` and `lld` (`LLVM_TOOL_LLVM_DRIVER_BUILD`), with only the x86, AArch64 and WebAssembly backends. Only the Linux x64 one was built; the other hosts are expected to be near it, not measured.
- The packed size of the last row leaves out the 15 MB of headers. Bayān's C needs about 0.1 MB of them.
- The link inputs of one linux target (musl, its headers, compiler-rt builtins) are 0.6 MB packed.
- For comparison: the macOS Bayān download is 3.2 MB; the installed zig 0.17.0 is 419 MB, its program 190 MB.

Archives were checked against the SHA-256 GitHub publishes; the macOS one also against LLVM's signed attestation (`gh attestation verify`).

## C2: order of discovery

Proposed: `BAYAN_CC`, then the system compiler, then the bundled one. `BAYAN_CC` is an explicit choice. A system compiler comes before the bundled one only for a host build: it cannot link for another system, so a cross build goes from `BAYAN_CC` straight to the bundled compiler. While zig is still supported it keeps its present place, before the system compiler, so no existing setup changes. The code change is in `ccFindCompiler`, which then needs the target.

## C3: link inputs built from upstream

`tools/link-inputs/musl.byn` builds a static linux target from sources: musl's headers, `crt1.o`, `crti.o`, `crtn.o` and `libc.a` (1349 objects), and compiler-rt's builtins (147 objects for x64, 272 for arm64). It runs nothing from the archives; it reads the file lists and applies the flags itself. About 50 s per target on wp1.

| Source | Version | SHA-256 | Checked with |
|---|---|---|---|
| musl | 1.2.6 | `d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a` | signature by `8364 8929 0BB6 B70F 99FF DA05 56BC DB59 3020 450F` |
| llvm-project | 23.1.5 | `fb50b1eac93ddeb3aa8dab4cfe324dff74f4a9c2bdee6160c9e36188f8d06a6e` | GitHub's published digest |

Not built yet: mingw-w64 (import libraries, start files and headers) and macOS stubs.

### macOS

Apple's Xcode and Apple SDKs Agreement (https://www.apple.com/legal/sla/docs/xcode.pdf, read 2026-12-23):

- §2.2 A: "Install a reasonable number of copies of the Apple Software on Apple-branded computers that are owned or controlled by You".
- §2.5: "You are expressly prohibited from separately using the Apple SDKs or attempting to run any part of the Apple Software on non-Apple-branded hardware."
- §2.7: "The grants set forth in this Agreement do not permit You to, and You agree not to, install, use or run the Apple Software or Apple Services on any non-Apple-branded computer or device, or to enable others to do so."

So Bayān may not ship Apple's SDK, and a user may not use it on Linux or Windows. This is a reading of the text, not legal advice. A build on a Mac can use the SDK that Apple's Command Line Tools install. A Mac without them has no libc headers and no `libSystem.tbd`, so there a macOS build needs either the tools or headers and stubs from another source; the bundled clang alone does not remove that need. Frameworks (`@link(framework:)`) need the SDK in any case.

How others do it (checked 2026-12-24):

| Project | macOS from another system | Apple's SDK |
|---|---|---|
| zig 0.17.0 | yes, for console programs: it carries 560 Darwin headers (7.5 MB) and one `libSystem.tbd` (344 KB); linking frameworks this way is still an open issue (ziglang/zig#1349) | not carried; a user points to one for frameworks |
| cargo-zigbuild | yes, through zig | `SDKROOT` for frameworks |
| osxcross | yes | the user packages it from Xcode, or uses its Open SDK, built from open source only |
| rustc | yes with clang | may need `MacOSX.sdk` for C code and linking (`SDKROOT`) |

By a text search of zig's 560 headers, 441 name Apple's open source license (APSL), 39 are BSD style, 24 Apache or LLVM, 26 mention Apple without one of those licenses (mostly `simd/`), and 30 carry no notice. So our own set must come from Apple's published open source, file by file, not from zig's folder as it is.

**Prototype.** On Linux x64 (wp1), LLVM 23.1.5's `clang` and `ld64.lld` built a small Bayān program (a list, a loop, `print`) and the runtime for macOS arm64 with zig's headers and `libSystem.tbd`, no Apple SDK and no `zig cc`. The linker signed it ad hoc, and it printed the expected line on a Mac. One program only: fibers, sockets, child processes and macOS x64 were not tried.

## C4: licenses the release must carry

| Part | License | What to ship |
|---|---|---|
| clang, lld, compiler-rt builtins | Apache-2.0 with LLVM exceptions (`llvm-project/LICENSE.TXT`, which also lists third-party parts) | the file |
| musl | MIT (`COPYRIGHT`) | the file, with its author list |
| mingw-w64, when added | per file: `COPYING`, `COPYING.MinGW-w64-runtime` | to be checked against the version taken |

LLVM's exception and musl's terms put no notice duty on the programs Bayān users build; to be confirmed when `NOTICE.md` is written.

## C5: prototype

On macOS arm64, with an empty environment and no zig: `bayan build --emit-c --target linux-x64`, then the bundled `clang` (`-nostdinc`, our musl headers) and `ld.lld -static` with our `crt*.o`, `libc.a` and builtins. The static programs ran on Linux x64 (wp1): 10 `run/` cases, among them fibers, a channel, floats and traps, each with the expected stdout and exit code. One arm64 program gave the expected output under `qemu-aarch64`. The steps are not in `bayan build` yet, so C5 stays open.

## Owner decisions

1. **Fetched on first use** (owner, 2026-12-24), checksum pinned in the Bayān release. The download stays 3.2 MB, and a user with a system compiler never needs the archive. The same archive is offered as a separate download for machines without network access.
2. **macOS programs are built on a Mac first** (owner, 2026-12-24), after looking at how others do it. The table above shows that console programs can also be built elsewhere without Apple's SDK, as zig does. Proposed, waiting for the owner: support that too, with headers and a stub from Apple's open source; programs that use a framework stay Mac-only. Until then `--target macos-*` from Linux or Windows keeps working through zig, so D1 (dropping zig) must not land before this is settled.
