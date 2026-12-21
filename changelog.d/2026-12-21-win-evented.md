section: Fixed
- Tests: the in-process `--jobs 4` golden driver test runs under `Io.Evented`, so on Windows its workers start (a test block's simulated scheduler starts no child).
