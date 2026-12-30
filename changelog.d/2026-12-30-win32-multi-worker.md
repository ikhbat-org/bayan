---
section: Fixed
---

Windows programs can now start multiple worker threads (I/O and `.compute` pools) with per-worker I/O completion ports instead of panicking on worker 1+.
