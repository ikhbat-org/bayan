section: Added
- `Fs.info(path)` gives a `FileInfo`: kind (file, directory, link, fifo, socket, device), size, times, mode, device and file number. `followingLinks: false` reads a link itself.
- `Fs.readLink(path)` reads the text of a link; `Fs.symlink(path, to: target)` makes one.
