section: Fixed

- **`Map<string, V>` keys no longer leak (`Q1400`):** A map now owns a copy of each `string` key and frees it on `remove`, `clear` and drop; a built key passed to a map operation is freed at the end of its statement. A key that a `for` loop over the map keeps is copied, so it stays valid after the map goes; that copy is a `string` with no owner and is not freed (spec 033).
