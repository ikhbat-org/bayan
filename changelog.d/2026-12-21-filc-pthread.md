section: Fixed
- Tests: `run/ffi-callback-foreign-thread-panics` declares `pthread_t` as a pointer, as `run/ffi-callback-nullable` does; under Fil-C an integer handle lost its capability and `pthread_join` trapped whenever the main thread reached it first.
