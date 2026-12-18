section: Fixed
- The driver test `mutation-runner: statuses, reach, the first failure, timeouts and the mark` accepts either covering test as the one that kills `inc`: since spec 037 R5 sorts covering tests by baseline time, two tests that take about the same may run in either order (it failed on CI, passed on wp1).
- `scripts/ci/result-cache-nightly.test.sh` checks the `Checkout dev` steps with `sed` and `grep` instead of an `awk` exit status, which failed on ubuntu-latest.
