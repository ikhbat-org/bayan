section: Added

Added C variadic `...` declarations and calls in `extern c` blocks (spec §18, Harf B2), allowing trailing `, ...` after at least one fixed parameter, validating C-ABI variadic arguments with C default argument promotions (`f32`/`c_float` to `double`, sub-`int` integers and `bool` to `int`), and emitting direct C variadic prototypes and call sites without `static inline` wrappers.
