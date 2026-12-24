section: Fixed
- Debug builds: the ownership checker's bookkeeping for a value moved or returned now releases the owning storage in the payload of a struct's current state, as it does for a union's.
