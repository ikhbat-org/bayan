### 2026-12-24: `Instant`, and plain function parameters for the call only

Decision 035 items 4 and 1, for 0.5.9. `Time` became `Instant` in two bootstrap steps (accept both, then rename), because the compiler that builds the next one has to know the name first.

BYN3227 is reported in the function that keeps the parameter, so a call needs no rule about what the callee might do: the BYN2022 refusal of a `dyn` closure passed as a plain function now covers only `extern` callees. Each plain function parameter, and each plain function a lambda captured, has a region of its own (`lentFunctions` in `region.byn`). A lambda may return a function it captured; the result still carries the region, so keeping that result is reported. A struct literal in a local that holds the parameter is refused too, the strict reading of "stored". Freeing a closure while it runs, by passing its owner by `ref` in the same call, is still BYN3005.
