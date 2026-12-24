section: Changed
- A comparison, `&&` or `||` in a `catch` fallback must be inside parentheses (BYN1094): `ready() catch false && on` meant `ready() catch (false && on)`. `bayan format` adds the parentheses without changing the meaning, and `catch (…)` around an operator expression is now that fallback (Q1314).
