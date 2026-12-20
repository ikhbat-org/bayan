section: Fixed
- Non-`dyn` `Owned<T>` boxes are now released with their owner (as locals, in struct fields, collections, optionals, on assignment over, and with moves clearing the old owner): the payload's owned storage is released first, then the box is freed with its recorded allocator via `byn_owned_release` (Q1329 (6b), plan 058 task 5).
