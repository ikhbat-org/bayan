---
id: L076
title: The C for a target holds nothing of a comptime if branch not taken on it
status: proposed
release: unscheduled
sources: spec 031 L1, R9, R11
kind: property
scope: src/emitter/lower.byn, src/emitter/lowerstmt.byn, src/emitter/cprint/program.byn, src/semantics/comptime.byn
---

## Statement
For every program `P` and target `t`, the C emitted for `P` with `--target t` contains no code, string literal, symbol, prototype or `@link` line that comes only from a `comptime if` branch whose target set does not contain `t`.

## Counterexample looks like
A program whose macOS branch holds `@link(framework: "AppKit")`, an `extern c` block declaring `NSApplicationLoad` and the literal `"mac"`, built with `--target linux-x64`, whose C still holds `bayan-link-framework`, `NSApplicationLoad` or `"mac"`.

```bayan
comptime if Target.os is .macos {
    @link(framework: "AppKit")
    extern c {
        c_void* NSApplicationLoad()
    }

    string where() => "mac"
} else {
    string where() => "other"
}

void main() uses console {
    print(where())
}
```
