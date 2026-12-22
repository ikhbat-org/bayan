## 2026-12-22: audited the 0.5.8 release hold

GPT-6.3 Astra checked Actions and the release scripts. The first candidate failed full LeakSanitizer and frozen re-export; the seed 202652 re-export fix is on `dev`, but the leak branch still has two over-limit cases, stale golden output, and no fresh bootstrap. The recovery plan assigns fixes and verification by gate, preserves the old release branch and PR, and defines the handoff to 0.5.9. No CI runs were started and no refs were changed.
