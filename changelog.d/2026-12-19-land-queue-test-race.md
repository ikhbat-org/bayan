section: Fixed
- Landing: git 2.39 (Debian 12, wp1) reports a held index.lock during the merge into dev as "Unable to write index" and leaves MERGE_HEAD; the landing now treats that as transient and aborts the leftover merge before retrying (entries 36 and 40).
