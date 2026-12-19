section: Added
- Style lint `params.resultStruct` (BYN5109, off by default, `bayan check` only): reports a function with more than one `out` parameter, or a `ref` parameter that is only ever assigned whole; return a value or a result struct instead (decision 033 P6, spec §10, §19.2).
