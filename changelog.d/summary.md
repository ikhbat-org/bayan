Bayan 0.5.10 refines `dyn ref` borrow checking, adds optional chaining, `extern "C"` variadics, module-level `var Atomic<T>`, Win32 hosted runtime parity, `bayan-mcp` code-graph tools, and closes compiler/runtime memory leaks across the release gate.

### Highlights

- **Borrow checker (`dyn ref` precision):** `dyn ref` interface calls now summarize actual implementing methods instead of conservatively merging every `ref` and value parameter, removing false-positive BYN3305/BYN3326/BYN3327 rejections across dynamic interface dispatch.
- **Language & stdlib polish:** Optional chaining (`?.`), `extern "C"` variadic functions, module-level `var Atomic<T>`, and Wave 3.3 language/stdlib ergonomics.
- **Runtime & platform:** Win32 hosted signals, multi-worker compute pool, and hosted runtime parity.
- **Tooling & MCP:** `bayan-mcp` code-graph tools and bundled distribution, `bayan test --mutate` JSON/fix-it improvements, and `format`/`fix` arena hardening.
- **Memory safety & leaks:** Closed four LeakSanitizer leaks in the compiler/runtime, fixed golden runner RSS regression, and hardened the Linux, macOS, and Windows release memory gates.

### Before you upgrade

Nothing. Code that compiles on 0.5.9 continues to compile on 0.5.10, and some `dyn ref` call patterns rejected by 0.5.9 are now accepted.

### Known limits

- Generic methods remain unimplemented (BYN9200).
- Strings stored in containers and non-fresh string results still leak by design until 0.6.0.
- `bayan bundle --dev` builds ad-hoc-signed macOS apps only; release signing/notarization is not built yet.
