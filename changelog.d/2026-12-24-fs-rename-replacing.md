section: Added
- `Fs.rename(path, to: target, replacing: false)` fails `IoError.alreadyExists` when the target exists and moves nothing. The system decides in one step, so no other program can take the name in between. A file system that cannot do this fails `unsupported`.
