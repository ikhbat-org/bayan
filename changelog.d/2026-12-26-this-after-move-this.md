section: Fixed

- Inside a `move this` method, a use of `this` or its fields after another `move this` method was called on it is BYN2781, also through a branch, a loop or a `defer`. It read a value that was already used up (Q1420).
