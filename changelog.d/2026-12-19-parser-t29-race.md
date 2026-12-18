section: Fixed
- The parser test `parser t29: main routes its arguments` no longer removes the shared `tmp/parser-t29` directory, which raced with a test running in parallel and failed it on macOS CI.
