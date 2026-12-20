## 2026-12-20: landings run the test blocks

The landing gate ran golden on `run/ diag/ emit/ emit-c/` and the script tests, never the test blocks, so three blocks fell behind dev (the twelfth lint knob, a call string now released, a lambda returning a borrow now BYN3003) and `diag-json/unicode-columns` kept a stale expected file. `land-branch.sh` now runs `suite --only bayan` (`LANDQ_BLOCKS=0` skips it).
