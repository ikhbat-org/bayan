section: Added
- On macOS `Fs.entries` reads a folder many entries at a time (`getattrlistbulk`) instead of asking for each name: about half the time on a folder of 2,131 files, with the same results.
