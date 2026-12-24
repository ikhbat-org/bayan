# `bayan bundle --dev` (2026-12-24)

- `src/driver/bundle.byn`: the build is `buildCommand` with `-o` into a hidden stage directory in `out/<mode>/<target>/`, then `Info.plist`, `locales`, `codesign`, and a rename. Asked by Lawh on 2026-12-20.
- `codesign -s - --force` refuses text files under `Contents/MacOS`, so `locales` is in `Contents/Resources` with a link beside the executable.
- The `BayanDevBundle` key of `Info.plist` marks an app the command may replace.
- `package.byn` has a new field, `bundle: Bundle { id: … }`; its list of fields is in `manifest/unknown-field` and two `sem/SelfhostSemanticsT10Tests` cases. Choices left to the owner: Q1433.
