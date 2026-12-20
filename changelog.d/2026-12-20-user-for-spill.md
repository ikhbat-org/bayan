section: Fixed
- A `for` loop over a user iterator (`IIndexable` or `IEnumerator`) returned as an rvalue now releases its spilled iterable when the loop ends on every exit path; before, its owned storage leaked.
