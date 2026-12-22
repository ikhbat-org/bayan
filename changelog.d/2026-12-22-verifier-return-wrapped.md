section: Fixed
- The debug ownership verifier now tracks storage through optionals, unions, fixed arrays, `Result`s, and error payloads, and releases returned error payloads in `returnError`. Returning an owning local wrapped in an optional (such as `std.regex` `search` / `findAll`) or error payload no longer triggers a false-positive `second owner` panic.
