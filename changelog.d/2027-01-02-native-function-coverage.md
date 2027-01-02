section: Added

- **Native function/method coverage (`--coverage`).** The compiler now emits one entry counter per user function, method, constructor, and getter alongside line, branch, and error-path counters. `bayan test --coverage` reports function coverage (`functions` hit/total/uncovered/rate) in both text and JSON output, and `scripts/quality/coverage.sh` enforces a ratchet floor on function coverage.
