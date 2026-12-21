## 2026-12-21: Fil-C and pthread_t

`run/ffi-callback-foreign-thread-panics` failed the Fil-C job in 2 of 3 CI runs ("cannot read pointer with null object", exit 133, stdout lost). Neon traced it: Fil-C uses musl, where `pthread_t` is a pointer; the test declared it `c_ulong`, which strips the capability, so `pthread_join` trapped when the main thread got there before the foreign thread's panic. It now uses `c_void*?`, as `run/ffi-callback-nullable` does; native builds are unchanged.
