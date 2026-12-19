section: Fixed
- Calling a public generic of another module or package with your own type no longer panics with "internal error: instantiating a generic reported BYN2005" when the generic calls an interface method that your type implements without `public`. A generic's body is checked for access once, in its own module.
