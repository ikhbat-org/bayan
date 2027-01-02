section: Changed

### Before you upgrade

- **`std.text` struct renamed from `Text` to `Unicode` (clean break, no alias).** Core `0.6.0` adds the owned UTF-8 string type `Text`, so `std.text`'s static Unicode utility struct is now `Unicode` (module name stays `std.text`). Calling the old `Text.<member>` (e.g. `Text.graphemes(s)`, `Text.normalized(s, as: .nfc)`) reports `BYN2801` with an automatic fix — run `bayan fix` to rewrite call sites to `Unicode.<member>`.
