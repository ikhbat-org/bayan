section: Fixed
- `sanitize.sh --leak-shapes`: the ASan probe runs under `setarch -R`, a file-size cap and a 30 s timeout, like the runners; on wp1 WSL (kernel 6.18) the bare probe looped on `AddressSanitizer:DEADLYSIGNAL` and wrote 17.6 GB of log.
