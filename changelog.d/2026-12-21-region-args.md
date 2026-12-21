section: Fixed
- Memory: a fresh owning argument to a user function is now freed at the end of the statement whenever the borrow checker shows the result cannot borrow it (plan 058 task 4 step 4); before, only arguments of a few self-contained types were.
