section: Changed

- CI now caches the pinned zig installation and `tmp/zig-global` (`ZIG_GLOBAL_CACHE_DIR`), skips re-downloading zig when already present, and retries network fetches (`curl`, `apt-get`, and `git fetch`).
