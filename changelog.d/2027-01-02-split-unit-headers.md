section: Changed

- **`--split-c` object reuse:** Each unit compiles against a header that holds only the declarations it uses, so programs that share a module reuse its object from the cache unless an error payload changes the layout of `byn_err`.
