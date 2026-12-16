Real repro is the `rect` case of ../../main.byn with the last argument of sendRangeForRect left `null`:
  ./probe-bin rect   (with `null` instead of the view as `actual`)
  -> panic: callback `firstRect` got C NULL into `c_void*`   (exit 134, SIGABRT)
A callback pointer parameter cannot be declared nullable (callback-nullable-type), so AppKit's NULL actualRange aborts the process.
