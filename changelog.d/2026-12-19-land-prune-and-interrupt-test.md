section: Fixed
- The landing queue prunes finished test clones on a host whose disk floor refuses a landing, before each retry (`in-clone.sh prune`, `run.sh ... prune`); the driver interrupt test counts only its own sleepers, not every `sleep` on the host.
