section: Fixed

- Reject access to a receiver field a spawned task holds by `ref`, mutation of a field while a view returned by a method on `this` still borrows it, and consuming method calls while a view still borrows the receiver.
