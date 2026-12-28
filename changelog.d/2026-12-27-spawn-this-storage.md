section: Fixed

- A task that holds `this`, a field of it, or a map entry of it (`spawn bump(ref nums.slot(1))`) now keeps that storage: passing `ref this` on, calling a method that changes the field, storing an item, or using the map before the task ends is refused (BYN3323, BYN6214, BYN3324). These programs compiled before and could read freed memory.
- A spawn in one arm of an `if` or `switch` no longer refuses a change in the other arm, unless a loop runs both.
