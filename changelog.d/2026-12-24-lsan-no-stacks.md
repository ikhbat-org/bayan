section: Fixed
- The leak ratchet no longer hides a leak behind a stale address on a stack or in a register: the LeakSanitizer run ignores both (Q1418).
