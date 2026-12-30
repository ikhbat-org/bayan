section: Fixed

`.compute` tasks spawned inside `provide io: Io.Hosted(…)` now run on the compute worker pool and wake the host when complete instead of running inline on `Io.turn()`.
