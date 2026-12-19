section: Fixed
- `lib/std/json` tests release a 10,000-level tree instead of a 1,000,000-level one, whose recursive release overflowed the stack now that `assert` temporaries are released (Q1413: iterative release proposed for 0.5.9).
