section: Fixed

- `send(move xs)` leaked the sender's list, and so did a task that returned a list it was given.
- A `Sender` inside a list is now closed when its `send` fails or is canceled, or when the channel is dropped with the list still in it. Its channel stayed open before, and a `receive` on it could wait forever.
- `trySend` of a list without `move` on a full channel gave back the sender's own list, which was then freed twice; it gives back a copy.
- `trySend` from two threads at once could lose or repeat an item: it did not take the channel's lock (runtime 40).
