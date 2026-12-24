section: Added
- Extended attributes on macOS and Linux: `Fs.extendedAttribute(path, name:)`, `Fs.setExtendedAttribute(path, name:, to:)`, `Fs.extendedAttributes(path)` and `Fs.removeExtendedAttribute(path, name:)`. On Windows they fail `IoError.unsupported`.
