# Moving data between tasks

Status: option B implemented 2026-12-24 (runtime 40); texts still copied, see *What still copies*
Release: 0.5.9
Snapshot: 2026-12-24
Asked by: Lawh (channels, `Mutex`), Dalil (a list into a background task and back)

## In short

- A moved list or map passes between tasks without a copy, through a channel, a `spawn` argument or a `join()`.
- Each `string` inside is still copied when it is handed over (section 5). The type does not say who owns the bytes. The draft type `Text`
  (`docs/specs/033-owned-text`) would remove that copy; nothing here needs a new language rule.
- The copies also leaked the original. That is fixed too.

## 1. What the compiler did (HEAD 8626d28544)

| Step | Copy made | Where |
|---|---|---|
| `send(v)` | the whole value, into a new arena kept in the slot | `t86Send`, `src/emitter/cprint/channel.byn:269` |
| `receive()` | the whole value again, into `context.allocator` | `t86Receive`, `channel.byn:292` |
| `trySend(v)` | as `send`, even when the channel was full | `t86TrySend`, `channel.byn:315` |
| end of a plain child | the result, into the parent's allocator | `t68ArenaBody`, `src/emitter/cprint/fiber.byn:566` |
| `spawn` with `workers: .compute` | each `move` argument, into the child's arena | `t235Copies`, `fiber.byn:775` |
| `join()` of such a child | the result, into the parent's allocator | `t235Joined`, `fiber.byn:727` |

All six called `t68Relocate`, a deep copy: one allocation per list, five per map, one per text. A `move` argument of a plain
`spawn`, a read-only argument of any `spawn`, and `Arc(move v)` copied no list already.

**Why it copied.** A child allocates from its own arena, which ends with it. An arena may not be used by two threads. And
a `string` is a pointer and a length: it may be a literal, a view of somebody's buffer, or text in an arena. A deep copy is
right in every case, so it was applied in every case.

**What the copies also did:**

- `send(move xs)` never freed the original list, nor did a child that returned a list it was given. The move had cleared
  the variable, and no one else knew the buffer.
- A `Sender` inside a list was lost when the `send` failed or was canceled, or when the list was still in the channel at
  its end. The channel of that `Sender` then never ended.
- `send(xs)` without `move` is allowed for a list, unlike everywhere else (BYN2780). There the copy is the meaning.

**The `Mutex` part of the ask.** `take()` and `removeLast()` on a guard already moved the storage (under 100 ns for 100,000
structs). But the checker treated the result as a view of the lock, so it could not be returned (BYN3003), and programs
copied it.

## 2. Options

**A. Pass the slot's arena on.** `send` copies once into an arena, and the receiver's arena takes over its chunks.
Sound, since one arena has one owner at a time. But `send` still copies every buffer, a receiver in the general heap cannot
use it (nothing there would free the arena), and each small item would cost the receiver a 4 KB chunk.

**B. Hand over what lives in the general heap (recommended, implemented).** A buffer whose own `alloc` is the general heap
passes as it is; everything else is copied as before.

**C. Hand over texts as well.** Only sound if the compiler knows that a text has one owner. It does not, so this waits for
`Text`, or another language decision. Not proposed here.

## 3. Why B is sound

1. **One owner.** A list or map is `unique`. An argument, a return value and a `move` have exactly one owner (BYN2780,
   BYN2781), and no view of it can be alive (BYN3006). `send` is the one place the checker lets a list through without
   `move`; there the lowering takes only a `move` of a local or a fresh value (`ldGivesUp`, `src/emitter/lowerdrop.byn`)
   and copies any other form (`send(xs)`, `a ?? b`, `c ? a : b`, `f() catch b`).
2. **Any thread may use the buffer.** The general heap is `malloc`. A list grows and is freed through the `alloc` it carries,
   not through the running task's allocator. A buffer in an arena is copied, so no arena reaches a second thread.
3. **It lives long enough.** A general block ends only when its owner releases it. No arena's end touches it.
4. **Nothing inside points elsewhere.** A sendable type holds no view (BYN6017). Texts, which could, are copied. While an
   item is in a channel, everything it reaches is in the general heap and belongs to the item alone.
5. **It is released once.** The buffer no longer goes with an arena, so each path without a receiver releases it:

   | Path | Released by |
   |---|---|
   | `send` fails or is canceled | the send helper; a value a parked `send` got rid of counts as sent (`w.sent`) |
   | the receiver is dropped with items left | `t86ItemDrop` on each item |
   | a cancel seen right after `receive()` took an item | the receive helper |
   | `spawn` with a cancel pending starts nothing | the launcher (`t235Unspawned`) |
   | a compute child's result with no task kept, or canceled | the child (`t235OwnedBody`) |
   | a compute child's result nobody joined | the task's end, through the new `byn_task.drop` |
   | a panic | nobody: the process ends without unwinding memory |

6. **Values taken out of a lock.** Spec §13.10: every value stored in a lock is first put in the general heap and refers to
   nothing outside. So what `take()` or `removeLast()` moves out borrows nothing, and may leave the guard.

`trySend` asks first whether there is room (`byn_channel_try_room`), so a value that comes back from a full channel was
never touched. If another thread takes the last slot in between, the sender gets the prepared value back, which it owns.
`byn_channel_try_send` now takes the channel's lock, which it did not, although a `Sender` may be used on several threads.

## 4. Measured

100,000 items, `--mode fast`, macOS arm64, a machine with other jobs: the median of nine rounds, old and new binaries run in
turn. `Row` is `{ i64 id, string name }`.

| Step | `List<Row>` before | after | `List<i64>` before | after |
|---|---:|---:|---:|---:|
| `send(move xs)` | 1.36 ms | 2.32 ms | 39 µs | 0.04 µs |
| `receive()` in `main` | 2.35 ms | 0.25 µs | 96 µs | 0.08 µs |
| `receive()` in a child | 2.46 ms | 2.48 ms | not measured | not measured |
| plain `spawn` and `join()` | 2.77 ms | 2.36 ms | 87 µs | 1.4 µs |
| compute `spawn` | 1.48 ms | 1.19 ms | 70 µs | 8.6 µs |
| compute `join()` | 3.02 ms | 2.78 ms | 108 µs | 36 µs |

- The compute `join()` figures include waiting for the child and waking its thread.
- **`send` of a list with texts got slower.** It allocates each text on its own now, not in one arena, so that a receiver in
  the general heap need not copy it. Both sides together take 2.3 ms instead of 3.7 ms when `main` receives, but 4.8 ms
  instead of 3.8 ms when a child does. Only owned text removes that cost.

## 5. What still copies

- **Every `string`,** at `send`, into a compute child, and at the end of a child or at `join()`; also once more at a
  `receive()` in a child, whose arena then frees it.
- **Buffers in an arena:** a list built inside a child and sent or returned.
- **Texts stored in a lock or an `Arc`,** as before.
- **Error payloads.** An error value may be copied, so its list has no proven single owner. If a compute child fails with
  a list it was given, that list's buffer is copied and the original leaks.

A copied text's original is not freed, as anywhere a text's owner is unknown
(`docs/design/2026-12-22-text-memory-before-after.md`).

**Not changed:** a plain `spawn` that a pending cancel stops leaks its arguments, and a plain child's result nobody joins
leaks, as before.

## 6. Advice for the two apps

- Dalil: `let t = spawn work(move entries)` and `entries = t.join()` copies no list. To share a list for reading only, pass it
  to a parameter without `move`: no copy at all, texts included, and the children end before the scope does. For readers that
  outlive the scope, use `Arc(move entries)` and `share()`: texts are copied once, when the `Arc` is made.
- Lawh: receive in `main` (not in a child), where nothing is copied.
