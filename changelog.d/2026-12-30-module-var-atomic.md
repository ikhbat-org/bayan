section: Added

Implemented module-level `var Atomic<T>` storage (spec §4.2, 027 T263) with explicit or inferred `Atomic<T>(constExpr)` initializers and optional `public`/`private` visibility, emitted as lock-free static C globals usable across functions, modules, concurrent fibers, and `Process.cleanup` handlers without heap allocation or locks.
