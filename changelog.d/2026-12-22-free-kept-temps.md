section: Fixed
- Memory: the call operands that a `for` iterable, a `switch` with a view binding or a `where`/`select`/`first` receiver keep alive are released when the enclosing block ends, where no view can escape the block (a function's top-level block with no `defer`, in a function that returns, fails with and stores out no borrow); elsewhere they are still kept.
