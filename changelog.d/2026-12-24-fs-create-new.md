section: Added
- `Io.create(path, replacing: false)` makes a file only if nothing has the name, and fails `IoError.alreadyExists` otherwise.
- `Fs.syncDirectory(path)` flushes a folder to disk, so a rename in it lasts through a power cut. On Windows, which has no such call, it only checks the path.
