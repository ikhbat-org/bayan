section: Fixed

- Two errors about the same type in a `.compute` scope (BYN6403, BYN6404) could name it with damaged text in the second one: the compiler read memory it had freed.
