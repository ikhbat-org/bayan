section: Changed
- `bayan test tests/cases --jobs N`: golden workers claim cases one at a time (`claim-<i>`, read from 100-line `chunk-<c>` files) instead of taking the fixed `i mod N` slices, so no worker runs on alone at the end; a case with no result names the worker that claimed it (Q1411 (d)).
