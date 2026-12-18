section: Fixed
- `scripts/ci/result-cache-nightly.test.sh` runs without `pipefail`: its checks pipe into `grep -q` or an `awk` that stops reading early, and the writer then dies of SIGPIPE, which failed the test at random on CI.
