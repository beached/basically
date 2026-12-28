# Basically: Signals and cooperative shutdown

**Module:** `std.signal` (`lib/std/signal.bas` and `runtime/basically_signals.cpp`)  
**Targets:** Linux and macOS

This is how the library is designed.  [signals.md](signals.md) is the guide to using it.

## 1. Overview

Signals are notifications to the process.  They are not exceptions, and no Basically code runs in a signal handler.  A program either waits for them, or has them cancel a `std.task.Token`.

- **`Watcher`:** an owned subscription to one or more signals, with cancellable waits.
- **`Shutdown`:** an owned subscription whose first signal cancels a token, and can end the process on a later one.

A minimal native handler records that a signal arrived and wakes a dispatcher thread, which does everything else.  When the last subscription to a signal ends, what the signal did before is restored.  A program that does not subscribe has no dispatcher, pipe or handler.  No language features were added for it.

Recovering from hardware faults, interrupting code with an exception, and counting or ordering signals are not goals.

## 2. Signals

```basic
enum Signal
	interrupt
	terminate
	hangup
	quit
	user1
	user2
	window_change
	console_break
endenum
```

| Member | POSIX | Meaning |
|---|---|---|
| `interrupt` | SIGINT | Interactive interruption |
| `terminate` | SIGTERM | Termination request |
| `hangup` | SIGHUP | Terminal hangup, often used to reload |
| `quit` | SIGQUIT | Quit request |
| `user1` | SIGUSR1 | Defined by the application |
| `user2` | SIGUSR2 | Defined by the application |
| `window_change` | SIGWINCH | The terminal's size changed |
| `console_break` | None | Ctrl+Break, which only Windows has |

Every target has all the members, as `when` works neither inside an `enum` nor at namespace level.  The numbers are not the operating system's.  SIGPIPE, the fault signals such as SIGSEGV, and SIGKILL and SIGSTOP are not included.

### 2.1 Targets

`std.signal.is_supported(signal)` says whether the target has a signal.  Subscribing to, or sending, one that it does not have is an error:

| The signal | Result |
|---|---|
| A constant, alone or in a list of constants | Compile error |
| Only known when the program runs | Precondition violation |

The parameters are `Signal const` and `Signal[] const`.  The version of a function made for a constant checks it in a `const`, where `std.compile_error` is a compile error.  Code for one target goes in a `when`, as both branches of an `if` are checked:

```basic
when std.signal.is_supported( std.signal.Signal.hangup ) then
	var reloads = std.signal.watch( std.signal.Signal.hangup )
endwhen
```

## 3. Interface

| Function | Result |
|---|---|
| `is_supported(signal)` | `Boolean` |
| `watch(signal, override_ignored = false)` | `Watcher` |
| `watch(signals, override_ignored = false)` | `Watcher` |
| `shutdown(policy = terminate_on_interrupt)` | `Shutdown` |
| `shutdown(signals, policy, override_ignored = false)` | `Shutdown` |
| `send_self(signal)` | None |

A list must not be empty, and a signal listed twice counts once.

| `Watcher` member | Result | What it does |
|---|---|---|
| `wait()` | `Signal` | Waits for a signal, and takes it |
| `wait(token)` | `Signal` | The same, and throws `std.task.CancelledError` when the token is cancelled |
| `wait_for(time)`, `wait_for(time, token)` | `Optional(of Signal)` | Nothing when the time passes first |
| `poll()` | `Optional(of Signal)` | Does not wait |

| `Shutdown` member | Result |
|---|---|
| `token()` | `std.task.Token` |
| `is_cancelled()` | `Boolean` |
| `reason()` | `Optional(of Signal)` |

Both classes can be moved but not copied.  A moved `Watcher` can go to a task:

```basic
var signals = std.signal.watch( std.signal.Signal.hangup )
var hangup = std.task.run( |token| signals.wait( token ), stop )
```

## 4. Delivery

- **Broadcast:** every watcher of a signal gets its own notification, and taking it from one does not take it from another.
- **Merged:** a signal that arrives again before it is taken counts once.  The operating system can merge them too.  Each watcher has one bit for each signal, so a flood takes no memory.
- **No order:** signals of different kinds have none.  A watcher takes them in turn, so that none is starved.
- **No replay:** a new watcher is not given what was already dispatched.  A signal that arrives while a subscription is being made or ended can follow the old or the new disposition, or be lost.

## 5. Waiting

Waiting uses the same code as `token.sleep()`, so cancelling the token wakes it, and the thread pool is told that the thread is blocked.  Waiting tasks therefore do not stop other tasks from running.

- Cancellation is looked at before a pending signal is taken, and the signal stays.
- Times are of the steady clock.  A time that is not positive looks without waiting.
- A watcher has one consumer, which ownership gives: it cannot be copied, and a task that has it has the only one.

## 6. Shutdown

A `Shutdown` owns its subscription, and makes a token of its own.  Its signal-driven cancellation ends when it is destroyed, and the token keeps its state.

The first signal it observes is its `reason()`, set before the token is cancelled.  Cancelling the token in code gives no reason and does not count as a first signal.  `token()` gives that token, not a child of it, so cancelling it is seen by everything that has it.

`shutdown()` subscribes to `interrupt` and `terminate`.  Signals that are ignored stay ignored, so when all are, the token is never cancelled by a signal.

| `ShutdownPolicy` | After the first signal |
|---|---|
| `terminate_on_interrupt` (default) | `interrupt` ends the process |
| `terminate_on_repeat` | Any of its signals ends the process |
| `cooperative` | Nothing more happens |

The dispatcher ends the process itself, so it does not matter what the program is doing.  It exits with 128 plus the signal's number, and no destructors run.  What counts is what the dispatcher observes, so signals close together can count as one.

Each `Shutdown` gets the notification, and any of them can end the process.  A signal is not restored while a `Watcher` or a `Shutdown` subscribes to it.

## 7. Dispositions

The runtime has one registry for the process: for each signal, how many subscribe, how many of those override an ignore, and what it did before.  The handler is installed by the first subscription that needs it, and what was there before, with its flags and mask, is restored when the last one ends.

| Disposition before | Result of subscribing |
|---|---|
| Default | The handler is installed |
| Ignored | Nothing is changed and nothing is delivered, unless a subscription has `override_ignored` |
| A handler of other code | `SignalConflictError`, and nothing is changed |

- Ignored is not an error, as it is ordinary: hangup under `nohup`, or interrupt when a script runs the program with `&`.
- While a handler of the library's is installed, every watcher of the signal gets it, also one without `override_ignored`.
- A subscription to several signals takes all of them or none.
- Ending a subscription never sends a signal that was taken or pending to the restored disposition.
- Foreign code must not change the disposition of a signal that is subscribed to.  POSIX has no way to detect that reliably.
- A restore that fails aborts the process.

A host with handlers of its own, such as `lli`, is foreign code, so `watch()` and `shutdown()` throw under it.

## 8. Native handler and dispatcher

```text
operating system -> handler -> pending bits and a pipe -> dispatcher thread
                                                           |-> watchers' bits, then wake waiters
                                                           |-> shutdown tokens, or end the process
```

This was chosen over a thread that waits with `sigwait`, which needs every thread to block the signals, including threads that C libraries make.

**The handler** sets a bit in a lock-free atomic, writes a byte to a non-blocking pipe, and restores `errno`.  It does not allocate, lock, or touch subscriptions.  It is installed with `sigaction` and `SA_RESTART`: the library's `read`, `write` and `fread` do not retry on `EINTR`.

**The pipe** is only to wake the dispatcher.  The bits say what arrived, so a full pipe loses nothing.

**The dispatcher** reads the pipe, then takes all the bits at once.  Under the registry's lock it gives them to each subscription.  Outside it, it cancels tokens, which it holds references to, and wakes waiters.

**Lifetime:** the pipe, the thread and the bits are made by the first subscription and last as long as the process, as a handler can still be running when its signal is unsubscribed.  The descriptors are close-on-exec.  Using signals in a child of `fork` that does not call `exec` is not supported, as the child has no dispatcher.

## 9. Sending

`send_self(signal)` uses `kill(getpid(), number)`, not `raise()`, which targets one thread.  It does not wait for the signal to be dispatched.  With no subscriber, the signal does what it did before, which can end the process.  Signalling other processes belongs to a future process API.

## 10. Errors

| Error | When |
|---|---|
| `std.signal.SignalConflictError` | The signal has a handler of other code |
| `std.signal.SignalError` | Registering or sending fails |
| `std.task.CancelledError` | A wait's token is cancelled |
| Compile error or precondition violation | The target does not have the signal ([section 2.1](#21-targets)) |
| Precondition violation | An empty list |

A blocking read or C call is not interrupted by a signal, and SIGPIPE is not changed.

## 11. Testing

`tests/programs/signal_*.bas` and `error_signal_*.bas` cover broadcast, merging, several kinds, cancellation, timeouts, the shutdown reason and escalation, ignored and foreign dispositions, restoring, waiting tasks, and unsupported signals.  Those that run build executables, marked `' NATIVE ONLY`.

## 12. Future work

- **Windows console backend:** `interrupt` and `console_break` from one console handler that records and wakes, installed while there are subscribers.  `shutdown()` would use both.  Console close, logoff and shutdown would be left out, as Windows limits their time.  Until then, registering or sending on Windows throws `SignalError`
- **More testing:** macOS, ARM64, ThreadSanitizer, the handler's machine code, a signal that arrives during unsubscribing, a failed registration or restore, a full pipe, `exec`, and stress
- **`wait` and `poll` as changes to the `Watcher`,** so that they cannot be called on a read-only one
- **`wait_until(deadline)`,** and `poll_all()` and `wait_all()`, which need a type for a set of signals
- **Signalling other processes,** with a process API
- **Waiting for signals together with tasks, timers and channels,** with a general way to wait for several things
- **More signals,** such as for child processes, continuation and alarms, when something uses them

## References

- Linux signal semantics: https://man7.org/linux/man-pages/man7/signal.7.html
- `sigaction`: https://man7.org/linux/man-pages/man2/sigaction.2.html
- Async-signal-safe functions: https://man7.org/linux/man-pages/man7/signal-safety.7.html
- `raise`: https://man7.org/linux/man-pages/man3/raise.3.html
- Windows console handlers: https://learn.microsoft.com/en-us/windows/console/setconsolectrlhandler
