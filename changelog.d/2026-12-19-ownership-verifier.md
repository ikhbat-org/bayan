section: Added
- The ownership verifier (plan 058 task 6): after lowering, every expression making a value that owns storage must be moved, returned, bound, stored or held by a cleanup, else an internal error names its span; off by default until the compiler's own findings are fixed (Q1412), with the known gaps Q1399, `dyn F` closure arguments and Q1401 allowlisted.
