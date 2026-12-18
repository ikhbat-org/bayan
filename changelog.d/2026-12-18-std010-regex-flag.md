section: Fixed
- The `std-010-regex-notice-boards` eval task refuses `(?s)` instead of `(?i)`, which `Regex.parse` accepts since the inline flags landed; the task keeps its `unsupported` case.
