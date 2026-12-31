# Basically: Channels between tasks

**Module:** `std.channel` (`lib/std/channel.bas` and `lib/std/task_runtime.bas`)  
**Status:** steps 1 to 7 of [section 9](#9-implementation-steps-and-tests) are complete: `std.channel` is built, tested under Release/TSan/ASan, benchmarked, and documented in [tasks.md](tasks.md#channels).

## 1. Overview

Tasks share nothing: what a task uses is copied or moved into it, and what it makes is its result. Channels let tasks pass values while they run. A channel is a bounded queue with two kinds of end, a `Sender` and a `Receiver`. A value is copied or moved in, and moved out, so two tasks do not use the same transmitted value. The channel's bookkeeping is shared, not its ordinary payload objects. Types that explicitly support synchronized shared ownership retain their own semantics.

Small values are held directly in a preallocated queue. Large or unusually aligned values are boxed, much like large errors, avoiding a heap allocation for every small message.

```basic
import std.channel
import std.task

function Main( ) as Int32
    var sender as std.channel.Sender( of String )
    var receiver as std.channel.Receiver( of String )
    std.channel.open( sender, receiver, 16 )

    var counter = std.task.run( function( ) as Int64
        var total = 0
        while true
            var line = receiver.receive( )
            if not line.has_value( ) then
                return total
            endif
            total = total + line.take( ).size( )
        wend
    endfunction )

    sender.send( "hello" )
    sender.send( "world" )
    sender.close( )
    std.io.println( "total={}", std.task.wait( counter ) )
    return 0
endfunction
```

The first version provides bounded, buffered, multi-producer/multi-consumer (MPMC) channels. Unbuffered channels, unlimited queues, and waiting on several channels at once are not goals of the first version.

## 2. Interface

`std.channel.open( sender, receiver, capacity )` makes a channel and gives its two ends. Both output parameters are `mutable` and must not already hold an open end. The capacity is a number of values, at least 1; less is a precondition violation. The capacity and storage arithmetic must be checked for overflow before allocation. `T` must be sendable (`std.refl.is_sendable( T )`), and cannot contain an escaping borrow.

Opening does not publish either endpoint until initialization succeeds. Allocation failure follows Basically's existing allocation-failure policy; it must not leave one output open and the other invalid.

| `Sender( of T )` | |
|---|---|
| `send( value )` | Waits while the queue is full, then adds the value.  Throws `std.channel.ClosedError` when no `Receiver` is left |
| `send( value, token )` | The same, and also stops when the supplied token is cancelled |
| `try_send_for( value, time )`, `try_send_for( value, time, token )` | Waits at most the given duration for space.  Gives an `Optional( of T )`: nothing when the value was sent, or the value when time ran out or no `Receiver` is left |
| `is_closed( )` | Whether no `Receiver` is left.  Once true it stays true |
| `close( )` | Gives up this end |

| `Receiver( of T )` | |
|---|---|
| `receive( )` | Waits for a value and gives it as an `Optional( of T )`; nothing when the channel is closed and empty |
| `receive( token )` | Also stops when the supplied token is cancelled |
| `try_receive_for( time )`, `try_receive_for( time, token )` | Waits up to the given duration for a value or end-of-stream.  Gives an `Optional( of T )`: nothing when time ran out, or the channel is closed and empty |
| `is_closed( )` | Whether no `Sender` is left and the queue is empty.  Once true it stays true |
| `close( )` | Gives up this end |

* Both ends can be copied, which gives several producers and several consumers. Each committed value is received at most once; values not received are destroyed when the receiving side closes.
* An end that was never opened, moved from, or closed cannot be used: a precondition violation. Destruction of such an end is harmless. Explicit `close` is only valid on an open end.
* Values are received in the order they were actually added, not the order in which producers began to call `send`. Completion of work by different receiving tasks need not be ordered.
* No fairness or strict ordering between blocked producers or consumers is promised, although the runtime should avoid unnecessary starvation.
* Copies represent independently owned ends. The same endpoint variable may not be concurrently moved, closed, or destroyed while being used; ordinary ownership rules apply.
* A channel's capacity bounds the number of queued values, not the total memory occupied by those values, their owned allocations, or pending sends.

| Error | When |
|---|---|
| `std.channel.ClosedError` | `send` when there is no `Receiver` left |
| `std.task.CancelledError` | The current task, or the given token, is cancelled |

### 2.1 Ownership of a send

`send` and `try_send_for` take their argument by value, with the ordinary copy and last-use move rules.  They differ in what happens when the value cannot be sent:

| | `send` | `try_send_for` |
|---|---|---|
| Sent | Returns nothing | Gives an empty `Optional( of T )` |
| No `Receiver` left | Throws `std.channel.ClosedError`, and destroys the value | Gives the value back |
| Out of time | It has no time limit | Gives the value back |
| Cancelled | Throws `std.task.CancelledError`, and destroys the value | The same |

`send` is the everyday call: it has no result to check, and a producer cannot miss that the receivers have gone.  `try_send_for` is for code that has something else to do with the value, so a move-only value is not lost, and a retry does not have to copy it:

```basic
var unsent = sender.try_send_for( job, std.time.milliseconds( 10 ) )
while unsent.has_value( ) and not sender.is_closed( )
    ' do something else, then try again
    unsent = sender.try_send_for( unsent.take( ), std.time.milliseconds( 10 ) )
wend
```

* `is_closed( )` tells a closed channel from a timeout
* A cancelled task is being stopped, and would destroy the value while unwinding.  `Main`, or a task cancelling through an explicit token, loses it too, and must pass a copy if it needs the value afterwards
* A sent value is not removed because its sender is cancelled later

All copies or construction needed to prepare a message happen outside the runtime mutex.  Allocation and copy construction failures follow the ordinary language rules, and do not publish a partly made value.

### 2.2 Receiving

Receiving transfers ownership out of the channel into an `Optional( of T )`. If the queue is empty but still has producers, the operation waits. Once the last producer has gone, an empty queue returns an empty optional.

An item already transferred to a consumer is not reclaimed if that consumer later throws, is cancelled, or returns early. The consumer owns it and its ordinary destruction rules apply.

`try_receive_for` does not throw when its time runs out, as that is routine for a consumer that has other things to do.  `is_closed( )` tells that apart from the end of the stream:

```basic
var item = receiver.try_receive_for( std.time.milliseconds( 100 ) )
if item.has_value( ) then
    batch.append( item.take( ) )
elseif receiver.is_closed( ) then
    return batch
else
    flush( batch )      ' nothing arrived in time
endif
```

## 3. Closing and lifetime

* The sending side closes when the last `Sender` is closed or destroyed. No new values arrive; receivers drain what is left, then receive nothing. All waiting receivers are notified.
* When the last `Receiver` goes, the receiving side closes and what remains in the queue is destroyed.  Waiting and later calls of `send` throw `ClosedError`, and of `try_send_for` give the value back, unless cancellation takes precedence.  All waiting senders are notified.
* A task that fails or returns early destroys its ends, so the other side wakes when the corresponding endpoint count reaches zero.
* A lambda that uses an end has its own copy, or the end is moved into it when the variable is not used after. An end that is still held keeps its side open.
* Closing one copied endpoint does not close the other copies.
* Once one side has reached zero ends it cannot be reopened by creating another endpoint for that side.

The shared control block survives as long as any endpoint, active runtime operation, waiter registration, or deferred cleanup can access it. Endpoint counts determine logical closure; internal lifetime pins do not constitute open endpoints. Reference counting, waiter removal, and final release must not race.

When the last receiver closes, nothing can add to the queue or receive from it.  Its values are moved out one at a time, and destroyed in Basically code **without holding the mutex**, while the last receiver still holds its reference.  The control block and ring are freed when the last reference goes.

### Reference cycles

A channel whose queue holds an end of itself can keep itself alive forever. This includes indirect cycles between several channels, or cycles through other shared runtime objects.

Reference counting does not collect such cycles. This is a documented limitation, not a reason to make channel ends unsendable or to forbid sending an endpoint. Users must arrange shutdown and avoid abandoning cycles. Weak endpoints may be useful later.

## 4. Cancellation and time limits

A channel wait **watches the token of the task it runs in**, without being given it. This is an exception to tokens being passed explicitly, which `token.check( )` and `token.sleep( )` still are.

Without this rule, leaving out a token can hang when an error leaves: a `Task` may be destroyed before the `Sender` declared before it. The destructor cancels and joins a task that would otherwise keep waiting for a sender that cannot be destroyed yet.

* `Main` is not a task, so only a token given to its call cancels a channel operation.
* If an explicit token is given inside a task, either that token or the task's own token can cancel the operation.
* A task that `std.task.wait` runs in the waiting thread uses its own token while it runs. The previous token is restored when leaving its invocation, including on errors.
* Cancelling a channel operation does not close the channel. Others go on using it.
* Task destruction still joins the task. The join required for lifetime safety is not made interruptible by cancellation of the joining task.

### 4.1 Commit points and competing events

Cancellation, availability, closure, and timeout may race. The operation must have a well-defined commit point synchronized with cancellation and channel state:

* Before committing a send or receive, check for cancellation. If cancellation has already been observed, throw `CancelledError`, even if a queue operation would otherwise succeed.
* A send commits when the queue takes ownership of the value. A receive commits when ownership is removed from the queue for the consumer. The empty result on a drained, closed channel also commits at its observation of end-of-stream.
* Once committed, a later cancellation, timeout, or close does not change that operation's successful result.
* A timed operation uses one absolute monotonic deadline; wakeups and mutex reacquisition must not restart its duration. Durations at or below zero perform a single non-blocking attempt.
* Every attempt, the first and each after a wakeup, checks in the same order: cancellation, then a ready result (including closure), then expiry, then waits.  A value that is there when a thread wakes late is taken, not reported as a timeout.
* The runtime must not describe a cancelled send as successful, lose a dequeued item on cancellation, give back a value it committed, or report a timeout after a committed transfer.

Cancelling a token wakes the waits that watch it.  A cancellation that happens before a call is always seen by it; one that races with the commit can go either way.  Wakeups may be spurious, and predicates are rechecked under synchronization.

| | Close | Cancel |
|---|---|---|
| Meaning | No more values coming or no consumers remain | Stop now, the result is not wanted |
| Queued values | Drained after sender closure; destroyed after receiver closure | Left for other receivers unless independently closed |
| Affects | All users of that channel side | Operations observing the cancelled token |

## 5. Scheduling and deadlocks

Tasks alone mostly cannot deadlock through task dependencies, as a task only waits for tasks it was given. With channels they can, and no general type rule stops it.

### 5.1 Scheduler progress

A blocked task must not prevent a runnable producer or consumer from executing. Every task-aware channel wait informs the pool when a worker becomes blocked and when it becomes runnable again.

A fixed pool can be exhausted by tasks waiting on channels while their counterpart tasks are queued. The runtime should compensate by creating replacement workers as needed and retire unnecessary workers later. Hardware concurrency is the normal pool target for runnable work, not a hard limit on blocked OS threads.

`std.task.wait` keeps running a task that no thread has started in the waiting thread, so tasks can wait for others to any depth without needing a free thread.  This is safe with channels: the caller is waiting for that task, so it could not send, receive or close anything until the task ends, on whichever thread the task runs.  The inline task watches its own token, and the thread counts as one waiting participant.  See [section 12](#12-alternatives-considered).

A hard worker limit may itself prevent progress; exhaustion of thread resources is a resource failure, not evidence of a logical channel deadlock. Fibers or coroutines could later reduce the number of OS threads required.

### 5.2 Detection

The runtime stops the program when its tracked participants are all indefinitely blocked and no possible source of progress remains. This is a conservative global quiescence detector, not a general dependency-cycle detector.

A participant is stuck when it is waiting, without a deadline, on a channel or task, and no registered event or cancellation source could independently wake it.  The detector considers `Main`, every busy thread of the pool (including those running detached tasks), and runnable or queued work.  Idle pool workers do not count as stuck work.

The runtime may declare deadlock only when all relevant active participants are accounted for, every one is stuck, no runnable work exists, and there are no ready-but-not-yet-dispatched wakeups or pending cleanup operations that can create progress.

A thread executing code, sleeping, waiting for a signal, or inside a C call is not counted as stuck.  Neither is a wait with a deadline, or with a token that a signal can cancel.

**Only executables detect deadlocks.**  A library built with `--shared` or `--static` can be called from C threads that the runtime knows nothing about, so it never declares one.  In an executable, C callbacks cannot carry state yet, so a thread that C code makes has no way to reach an existing channel end.  Callbacks with state would have to revisit this.

An ordinary token without a deadline is not itself a source of progress when every possible task that could cancel it is stuck.

Detection and publication of waiting and runnable state use the same runtime mutex, so that a thread woken but not yet scheduled cannot be mistaken for one that is blocked.

Example: a sender is still held by `Main` while it waits for a consumer which is receiving from an empty channel. No other task can close the sender. This should be diagnosed.

The detector does **not** catch some tasks stuck on each other while another task stays busy, an infinite loop, or all possible foreign-code deadlocks. Timed operations can be used to bound channel waits. A timeout alone does not resolve every underlying dependency cycle.

### 5.3 Diagnostics

When detection stops the program, report enough information to identify the dependency:

```text
Fatal error: task/channel deadlock detected
Main: waiting for task #4
Task #4: waiting to receive on channel #2
Channel #2: 0/16 queued; 1 sender, 1 receiver
No runnable tasks or independent wake sources remain.
```

The first version reports task and channel IDs and what each thread waits for.  Creation and wait locations can be added later.  The report is written while the mutex is held, as the program then stops; no user code runs.  At most 20 waiting threads are listed.

## 6. Implementation

### 6.1 Storage policy: inline up to a size limit

Use the same initial size and alignment limits as the documented Basically error representation: **256 bytes and 16-byte alignment**. Unlike error slots, a channel has just one element type, known at `open`, so the storage mode and slot stride are fixed for its lifetime. These are implementation constants, not language-level guarantees; benchmark smaller thresholds before fixing them permanently.

| Representation of `T` | Queue representation |
|---|---|
| Size at most 256 bytes, alignment at most 16 bytes, holding no lambda captures | Inline, in a correctly aligned ring slot |
| Size greater than 256 bytes | Pointer to an owning box |
| Alignment greater than 16 bytes | Pointer to an owning, correctly aligned box |
| Holds lambda captures | Pointer to an owning box, regardless of size |

Size and alignment refer to the compiler's inline object representation, not transitive heap allocations. An owning `String` or dynamic array can qualify if its descriptor meets the conditions, even if it owns megabytes of data. Moving that descriptor does not copy or allocate its underlying elements.

An inline slot contains only the space needed for that particular `T` (rounded for alignment), not a fixed 256 bytes. For boxed channels a slot holds one pointer. The ring is allocated once at channel creation, with correctly aligned storage and checked capacity/stride multiplication.

For example, ignoring control block and allocator overhead:

| Example payload | Storage per slot | Capacity 1,024 | Allocations for each successful send |
|---|---:|---:|---|
| `Int64` | 8 bytes | 8 KiB | None for channel payload |
| 32-byte relocatable descriptor | 32 bytes | 32 KiB | None for channel payload |
| 256-byte relocatable value | 256 bytes | 256 KiB | None for channel payload |
| 1 KiB value, boxed (64-bit pointer) | 8 bytes | 8 KiB plus live boxes | Normally one box |

An empty type takes an ordinary small slot; a path of its own would save almost nothing.

A bounded channel does not necessarily bound the memory needed for pending sends: producers can retain their staged arguments or boxes while waiting. The initial implementation stages a send before committing it; avoid eager extra copies. Later measurement may justify deferring boxing or constructing directly into a reserved slot, but reservations introduce additional close and cancellation cases.

### 6.2 Inline ownership transfer

The runtime does not know the language type of a payload, only its size and alignment.  The compiler moves a value by copying its bytes, except for one that holds lambda captures, whose move can copy what it refers to.  So those are boxed, and every inline value can be relocated by copying its bytes, with no further metadata.

For an inline-capable type:

1. The library/compiler prepares an owning value in staging storage outside the mutex.
2. The runtime waits for space; under the mutex it copies the bytes into the next slot, marks the source uninitialized and the slot live, updates the ring, and commits.  When it does not commit, the staging owner still has the value, which the library destroys, or gives back from `try_send_for`.
3. A receive similarly transfers the initialized slot into aligned result staging storage, marks the slot empty, and commits while synchronized.
4. Outside the mutex, the library constructs or adopts the result's `Optional( of T )` using compiler ownership-transfer operations. Error paths must destroy the result staging owner if it has not been adopted.

Inline movement runs no copy constructor, destructor, user code or allocation under the lock.  Copying bytes is a move only when the source is then not destroyed, which the library has to make sure of.

Track exactly which ring slots are initialized. Queue accounting is independent of zero-filled bytes; do not default-construct or clear the entire payload storage on open unless required by the representation. The ring never inspects the payload's internal fields.

### 6.3 Boxed ownership transfer

For a boxed type the compiler/library prepares an aligned owning box outside the mutex, and the runtime transfers only its pointer into and out of a queue slot. When possible, reuse an existing compatible box or construct the value directly in it rather than copying a large value.

The send transfers ownership of the pointer to the queue only on commit.  Otherwise the staging owner keeps it, and the library destroys the value, or gives it back from `try_send_for`.  Receive transfers ownership of the box to an appropriately typed owner; the library adopts or moves from it according to the existing box/value ABI.  The box is freed exactly once.  Whether a large class can adopt the allocation directly depends on its existing representation.

The threshold avoids heap allocations for common small messages, while limiting how much large-object storage is reserved in every ring slot.

### 6.4 Runtime synchronization

* Each channel uses a bounded lock-free MPMC FIFO ring (Vyukov sequence-numbered slots, with `2 * pos` / `2 * pos + 1` sequence encoding so capacities from 1 upward work without special cases) and cache-line-separated `enqueue_pos`, `dequeue_pos`, endpoint/reference counts, and wait state.
* The top bit of `enqueue_pos` records receiver closure so senders commit atomically with respect to the last receiver closing; `discard` waits for any sender that already claimed a slot to finish copying its bytes before taking and destroying remaining items outside any lock.
* Uncontended and non-blocking `send`, `receive`, `retain`, `release`, `is_closed`, and `free` operations do not acquire any mutex, except that releasing the last end of a side takes the channel's, to wake those that wait.  A brief bounded spin (when no other waiters are queued on that side) handles short handoffs before falling back to sleeping.
* Each channel has its own mutex and two condition variables (`send_cv` and `recv_cv`) used only when a thread must sleep or wake a sleeping waiter.  A waiter counts itself in `waiting_senders` or `waiting_receivers` before it reads the slot's sequence, and the other side publishes the sequence before it reads the count, all `seq_cst`, so a fast-path sender or receiver only touches the channel's mutex and calls `notify_one()` (after releasing the mutex, avoiding lock convoying) when a waiter is actually sleeping.
* A waiter is ready when the slot's sequence says the oldest value can be taken, or the next slot filled.  The positions alone do not say: they move before the bytes are copied, and a waiter that trusted them would spin.
* Senders, and receivers, can finish out of order, and a later one's wake finds nothing to do while the oldest is unfinished.  So one that sends or receives also wakes the next on its own side, when that one can go on.
* Each side counts the waiters it has notified that have not looked since (`pending_senders`, `pending_receivers`, under the channel's mutex), and notifies another only when there are more values, or free slots, than that.  A waiter lowers the count whenever it looks again.  One that is still counted looks after whoever skipped a notification, so it sees what was published.  This halves the time per message with 64 receivers.
* A value or a free slot wakes one waiter that can use it.  One that leaves without using it, because it was cancelled or timed out, checks whether space or a value remains and wakes the next waiter.  Closure wakes all on the channel, and cancellation wakes all waiting tasks and channels.  (Waking everyone on every send/receive was tried first, and a single global scheduler mutex was tried next; both became major bottlenecks under contention and across independent channels.)
* Only threads that actually block register in the global scheduler's intrusive waiter list (O(1) link/unlink) for cancellation and conservative deadlock detection.  Deadlock detection checks mirrored atomic pool counts (`m_queued_count`, `m_busy_count`) first in O(1) and only scans waiters when no runnable work remains; a waking channel waiter clears its `active` flag before mutating `enqueue_pos`/`dequeue_pos`, and `is_stuck` checks `ready` before `active` to prevent false positives.
* The pool is told of every blocking wait (`begin_blocked`/`end_blocked`), with replacement OS threads spawned outside both the pool mutex and the scheduler mutex.  The current task's token is recorded in a `thread_local` with scoped restoration.
* Lock order is strictly `scheduler::mutex` → `channel::mutex` (used only when token cancellation wakes a channel waiter); fast-path channel operations acquire neither, and slow-path channel waits never hold `channel::mutex` while registering or unregistering with the scheduler.

**No user code may execute while any runtime mutex is held.** In particular, payload copy constructors, destructors, potentially allocating or throwing moves, foreign calls, user callbacks, and task joins must run outside it. Internal bounded, non-throwing relocation and bookkeeping are allowed.

The last receiver takes the queued values out one at a time, and destroys each outside any mutex.  Logical closure is visible before cleanup begins.  The runtime never joins a task, invokes cancellation callbacks, or calls a user-defined destructor while holding its synchronization lock.

### 6.5 Compiler and library

* Intrinsics for the standard libraries, `channel_new`, `channel_send`, `channel_send_for`, `channel_receive`, `channel_receive_for`, and `channel_discard`, take a `__Maybe( of T )`, which owns a value or nothing.  The compiler chooses inline or boxed from `T`, moves the value out of the `__Maybe` when it is sent and into it when it is received, and makes and frees any box.  The library never sees a box or a size.
* `try_send_for` and `try_receive_for` use `channel_send_for` / `channel_receive_for`, passing a relative duration in nanoseconds so the runtime only reads the steady clock when the fast path cannot commit immediately (and skips the clock read altogether for durations `<= 0`).
* A value that was not sent is still in its `__Maybe`, so it is given back or destroyed like any other.
* The queue records the representation once for each channel. The runtime does not execute arbitrary type-specific code while synchronized. The library/compiler destroys remaining payloads according to their type, outside the mutex.
* The ends are classes with a `Handle`, `unsafe sendable`, whose copy constructor and destructor count them. Their unsafe sendability is justified by synchronized bookkeeping, and their type parameter still has to meet the language's sendability restrictions.
* A constant cannot use a channel.
* `--certain-violation` does not take a channel call as sure to return.

## 7. Interaction with views and shared data

`View` and `MutableView` are non-escaping borrows. A channel can hold messages after the original task exits, so neither views nor a value containing an escaping view may be sent through it. Merely checking that their element type is sendable is insufficient.

Channels already support zero-copy transfer of owning buffers, such as an array of bytes. The consumer makes local views of the received owner and destroys them before the owner ends. This remains distinct from `parallel_for_chunks` and `parallel_for_rows`, which lend disjoint mutable views to tasks whose completion is guaranteed before the operation returns.

A future `Frozen( of T )` can provide shared immutable ownership, so many tasks receive a copy of the frozen owner and independently make local read-only views. A frozen class must be deeply immutable, or otherwise prove that all exposed operations and referenced resources are safe for concurrent reads. Simply wrapping a foreign handle in a read-only interface does not suffice.

General scoped borrowing tasks are another independent extension. Such tasks must be joined before their borrow ends, and cannot be detached or left running by timeouts or races. Channels themselves should not relax the borrow rules.

## 8. Costs and limits

* A waiting task holds an operating system thread, so many waiting tasks can mean many threads. Worker compensation avoids simple pool starvation but adds thread and stack costs. Coroutines or fibers would be a larger project.
* Independent channels do not share locks on the fast path; blocking waits still register briefly with the global scheduler mutex for cancellation and deadlock detection.
* Each slot adds one `std::atomic<std::size_t>` sequence number alongside the payload storage.
* The small-message path avoids a per-message queue allocation. Large or over-aligned values remain boxed.
* Inline slot storage is reserved according to capacity; a large capacity near the threshold may consume significant memory even if usually empty. Boxed channels reserve small pointer slots but allocate live messages separately.
* A destructor's `send` cannot propagate an error out of the destructor; in a cancelled task such a send fails if cancellation is observed before commit. Avoid relying on blocking destructor sends for mandatory protocol completion.
* Channel references can form cycles. Deadlock detection is intentionally incomplete.
* Fairness and deadlines are not hard real-time guarantees.

## 9. Implementation steps and tests

1. Waits in the runtime (then C++, since 2026-12-29 `lib/std/task_runtime.bas`, and its C++ tests are `tests/task_waits/waits.bas`): unified wait registration, task wait migration, current task's token, worker compensation, and conservative deadlock detection.  **Done.**  The deadlock check is turned on by a call that the compiler puts at the start of `main`, in programs that use tasks.  Until channels exist no program can deadlock this way, so `tests/runtime/task_waits.cpp` tests the waits from C++, and tests of whole programs come with step 2
2. Channel control block, endpoint lifetime, closure, and bounded ring implementation with boxed payloads.  **Done.**  The ring copies slots of a given size and alignment, so a box is a slot of one pointer, and inline values need nothing more from the runtime.  Tested from C++ by `tests/runtime/task_waits.cpp`
3. Compiler internal ownership-transfer operations and the inline representation, using the 256-byte/16-byte initial limits.  **Done.**  Tested by `tests/channels.cmake`, with a library of its own until `std.channel` exists
4. Implement `lib/std/channel.bas` and integrate the compiler's sendability and non-escaping borrow restrictions. **Done.**  `open` requires `std.refl.is_sendable( T )`, which already refuses views. Tested by `tests/programs/*channel*.bas`
5. Test under normal builds, sanitizers (including ThreadSanitizer), and sustained multi-producer/multi-consumer contention.  **Done.**  Allocation and copy failures are not tested, as nothing can force them yet
6. Benchmark allocation count, throughput, memory high-water mark, wakeups, and latency. Compare all-boxed, inline/boxed hybrid, and alternative thresholds.  **Done.**  Summary below.
7. Add the guide in [tasks.md](tasks.md), examples, and deadlock diagnostics.  **Done.**  `examples/channels.bas`

### Benchmark summary (step 6)

Measured on an 8-core x86-64 Linux machine (`-O2`, Vyukov lock-free MPMC ring with per-channel slow-path waits and 64-pause claim backoff):

* **Zero per-message allocations verified:** Global `operator new` instrumentation confirms 0 heap allocations per message on the inline path (500,000 messages transferred with 0 queue/payload allocations) versus 1 allocation and 1 free per message on the boxed path.
* **Inline vs. boxed threshold (`cap = 1024`, 500k SPSC; `cap = 64`, 4p/4c 400k MPMC):**

| Payload | SPSC inline | SPSC boxed | MPMC 4p/4c inline | MPMC 4p/4c boxed | Ring (`cap=1024`, inline) |
|---|---:|---:|---:|---:|---:|
| `8 B` (`Int64`) | 51.3 M/s (19.5 ns) | 4.4 M/s | 17.9 M/s | — | 16 KiB |
| `24 B` (descriptor) | 16.1 M/s (62.3 ns) | 2.4 M/s | — | — | 32 KiB |
| `64 B` | 16.0 M/s (62.3 ns) | 2.6 M/s | 12.7 M/s | 5.1 M/s | 72 KiB |
| `128 B` | 15.0 M/s (66.5 ns) | 2.4 M/s | 12.7 M/s | 5.2 M/s | 136 KiB |
| `256 B` | 36.3 M/s (27.5 ns) | 2.5 M/s | 10.2 M/s | 5.1 M/s | 264 KiB |
| `512 B` | 31.8 M/s (31.4 ns) | 3.4 M/s | 8.3 M/s | 5.1 M/s | 520 KiB |
| `1024 B` | 18.5 M/s (54.0 ns) | 2.5 M/s | — | — | 1032 KiB |

* **Threshold decision:** Keeping the **256-byte / 16-byte alignment** inline cap is well-supported: inline storage remains 2×–14× faster than boxing up through 256 bytes while bounding empty-ring memory at 264 KiB for `cap = 1024`. Beyond 256 bytes, ring memory grows rapidly (520 KiB–1 MiB for `cap = 1024`) and MPMC throughput begins to narrow against boxing.
* **Scaling and batching:** `spsc cap=1` runs at ~6.3 M/s, `mpmc 8p/8c cap=64` at 13–21 M/s, 4 independent channel pairs at 42–44 M/s, and moving a 24-byte owning-array descriptor of 64–640 `Int64`s achieves 165 M–1.35 B items/s.
* **Lazy deadlines:** Deferring `steady_clock::now()` in `basically_channel_send_for` / `basically_channel_receive_for` increased uncontended `try_*_for` throughput from 19.5 M/s to 42.0 M/s (**2.16×**).

### Required test cases

| Area | Cases |
|---|---|
| Storage | Empty type, small scalar, 255/256/257-byte representations, alignment at/beyond 16, move-only and nontrivial destructor types, owning arrays/strings, values holding captures, ring wraparound |
| Ownership | Exactly-once destruction; moved-from send; copied send; `send` throwing on closure; `try_send_for` giving the value back on closure and timeout; retry with a move-only value; `try_receive_for` timing out, and `is_closed` while closed with values left; value destroyed on cancellation; queue cleanup; allocation/copy failures; no partially live slots; destructor reenters runtime |
| Closing | Last sender drains; last receiver discards; multiple copies; endpoints moved between tasks; invalid endpoint operations; open failure/overflow |
| Cancellation | Implicit and explicit tokens separately and together; cancelled task during unwinding; nested token restoration; cancellation before and after commit; waiter deregistration |
| Timing | Immediate attempt; expired deadline; spurious wakeups; cancellation versus timeout; close versus timeout; no restarted timeout |
| Scheduling | More blocked tasks than hardware workers; queued producers and consumers; nested and inline task waits; worker retirement; no false deadlock from queued/runnable work |
| Deadlocks | Sender still held during join; mutually blocked channels; detached participant; pending wakeup; deadline, signal or foreign activity prevents false positive |
| Concurrency | MPMC with unique message IDs; no loss or duplication of committed messages when normally drained; per-channel FIFO commit order; close/send/receive races; repeated open/close stress |
| Compile-time | Non-sendable values, escaped views or view-containing values, move-only element support, forbidden constant evaluation |
| Resource safety | No leaked waiter registrations or boxes; no access to freed control blocks; test reference cycles separately as documented limitations |

Run benchmarks for scalars, small descriptors, threshold-sized values, and large boxed objects. Include 64, 128 and 256-byte inline caps, SPSC and MPMC workloads, queue capacities from 1 upward, and batched owning-array messages. Verify that the inline path has no per-message queue allocation, rather than merely assuming it from the storage design.

## 10. Future work

### 10.1 Multi-channel `select`

Waiting on several channels, tasks, timers, or cancellation tokens at once—committing **at most one** ready arm—is the primary ergonomic feature needed once channels are a language's default concurrency primitive (fan-in, work + heartbeat/flush, priority shutdown).

* **Semantics:**
  * Evaluates readiness across all arms with a randomized starting index (or round-robin offset) so no arm starves when several are ready simultaneously.
  * Exactly one arm commits: a receive arm commits only if it dequeues a value or observes end-of-stream; a send arm commits only if it claims a slot or observes closure.
  * **Ownership of unselected `send` arms:** Values staged for `send` arms that are *not* chosen must remain owned by the caller (or be cleanly destroyed/returned if staged), never lost or double-destroyed—matching `try_send_for`'s ownership model.
  * Supports an optional immediate `default` / non-blocking branch, an optional deadline/timer arm, and implicit observation of the current task's cancellation token (plus optional explicit token).
* **Surface design options:**
  * *Language construct* (e.g., `select` / `case` statement): cleanest ergonomics, lets send expressions be evaluated lazily or bound cleanly per arm, and allows `break`/`return`/control flow inside each arm.
  * *Library builder* (e.g., `std.channel.Select` with `.on_receive(...)` / `.on_send(...)` / `.wait()`): needs no new syntax, though returning heterogeneous values and preserving move-only unsent payloads is more verbose.
* **Runtime synchronization (compatible with the lock-free Vyukov ring):**
  * **Fast pass (lock-free):** Poll all arms once from a randomized start offset using `try_dequeue` / `try_enqueue` and closure checks. If any arm commits (or a `default` arm is present), return immediately without locking or registering waiters.
  * **Slow pass (multi-channel wait):** Allocate a shared per-wait `select_state` (with one mutex/CV and an atomic `selected` state) on the stack, register a lightweight waiter node on each arm's channel (locking channels in address order only if needed, or per-channel independently with a `select_state` pointer), re-poll each arm once after registration to close the lost-wakeup window, then sleep on `select_state`'s CV.
  * On wakeup, the thread tries ready arms; the first arm whose `try_dequeue`/`try_enqueue` commits wins, unregisters from all channels, and hands off a wakeup on any other channel that became ready while this thread was waking.
  * **Deadlock detection:** Register one `waiter` entry in `the_scheduler()` with `wait_kind::select` whose `ready` callback checks all arms (and `has_time_limit` if a timer arm is present), so a deadlocked `select` participates cleanly in global quiescence detection and diagnostics.

### 10.2 `foreach` over a `Receiver`

Allowing `foreach item in receiver` to consume values until the channel is closed and drained removes boilerplate `while true` / `has_value()` / `take()` loops:

* Lowers to repeatedly calling `receiver.receive( )` until it yields empty, moving each received `T` into the loop variable (supporting move-only types with zero extra copies).
* Respects the current task's cancellation token (throwing `CancelledError` and unwinding cleanly if cancelled).
* `break` and `return` leave the `Receiver` open so remaining items can still be received by the caller or other `Receiver` copies; `continue` advances to the next `receive()`.

### 10.3 Non-blocking `try_send` and `try_receive`

* Add non-blocking `try_send` and `try_receive` that return an explicit three-state result (e.g., a `variant` distinguishing `Ready( value )` / `Empty` / `Closed` for receive, and `Sent` / `Full( value )` / `Closed( value )` for send).
* Do not use a bare `Optional( of T )` for `try_receive`, because it cannot distinguish temporarily empty from closed-and-drained without a racy follow-up `is_closed()` call.
* The runtime already supports zero-clock non-blocking attempts via `basically_channel_send_for(..., 0)` / `basically_channel_receive_for(..., 0)`.

### 10.4 Other future work

* **Small-descriptor copy specialization:** Specialize `copy_to_slot` / `copy_from_slot` for common descriptor sizes (`16`, `24`, `32` bytes) in addition to `8` bytes to eliminate generic `memcpy` calls for `String` and dynamic array descriptors (which currently run at ~16 M/s vs. 51 M/s for 8-byte scalars).
* **Batch send and receive operations:** Only if moving an owning array (`165 M–1.35 B items/s`) proves insufficient for some workloads; specify partial progress and ownership of unsent items explicitly.
* **Other sharing primitives:** `Frozen( of T )` for shared immutable data with local read-only views, scoped borrowing tasks, parallel reductions/scans, `Atomic`, and actors built on channels.
* **Reference cycle mitigation:** Weak channel ends or explicit shutdown helpers.
* **Lightweight tasks & slot placement:** Fibers/coroutines to support tens of thousands of concurrently blocked channel waiters without OS-thread stack overhead, and constructing large/boxed payloads directly into reserved slots if measured workloads justify it.

## 11. Design decisions

The API, bounded MPMC model, move/copy ownership, cooperative cancellation, global wait synchronization, and future-work scope are as first planned.

The design takes the existing error mechanism's 256-byte/16-byte limits as the initial storage threshold, not as a permanent language guarantee.  It chooses a `send` that throws beside a `try_send_for` that gives an unsent value back, one order of checks for every wait attempt, strict endpoint opening and closing preconditions, inline execution in `wait`, conservative deadlock detection in executables only, and a prohibition on arbitrary user code under the runtime mutex.  Batching, shared immutable ownership and general scoped borrowing remain separate future features.

## 12. Alternatives considered

### Dispatching queued tasks instead of running them inline

An earlier draft proposed that in a program that uses channels, `std.task.wait` would give a task that could depend on a channel to a worker, or a replacement worker, and not run it on the waiting stack.  The worry was that the task might need its suspended caller to send or close.

Not taken:

* It prevents no deadlock.  The caller waits for the task wherever it runs, so it cannot act until the task ends either way
* It gives up the guarantee that waiting for an unstarted task needs no free thread
* It needs an analysis of which tasks can depend on a channel
* It makes more threads and more context switches

It would be worth another look if the waiting caller could ever do something else while it waits, as with a wait on several things at once, or with coroutines.

### Only sends that throw

Earlier drafts had the timed send consume the value too, and throw `std.channel.TimeoutError`.

Not taken: the value was lost, so a timed send could not be retried without a copy, and a move-only value could not be retried at all.  A `Task` that was lost this way was also cancelled.

### Only sends that give the value back

Every send would return an `Optional( of T )`.

Not taken: the everyday `sender.send( x )` would warn about its unused result, and writing `_ = sender.send( x )` to quiet it would hide that the receivers have gone.

### A receive that throws on timeout

Earlier drafts had `receive_for`, which threw `std.channel.TimeoutError`.

Not taken: running out of time is routine when receiving, such as when flushing a batch now and then, and should not need a `try`.  `try_receive_for` matches `try_send_for`, and `TimeoutError` is no longer needed.

### Callbacks

A send could take a lambda to call when it succeeds, or one that is given the unsent value when it fails.

Not taken: a success callback does nothing that an `if` does not, and leaves the unsent value to be returned some other way.  A failure callback cannot leave the loop or function of the producer, which is what a producer usually wants to do then.
