# Signals

[← Back to README](../readme.md)

After `import std.signal`, a program can wait for the signals that the operating system sends it, such as the one Ctrl+C sends.  A signal never interrupts the program's code: it is a notification that the program waits for, or that cancels a [`std.task.Token`](tasks.md#cancelling-and-time-limits).  Linux and macOS are supported.  Windows is not yet.

## Stopping Cleanly

```basic
import std.signal
import std.task

function DoOneJob( )
endfunction

function Main( ) as Int32
	var shutdown = std.signal.shutdown( )
	var stop = shutdown.token( )
	while not stop.is_cancelled( )
		DoOneJob( )
	wend
	return 0
endfunction
```

`std.signal.shutdown( )` subscribes to interrupt (Ctrl+C) and terminate.  The first of them cancels its token, which works as any other does: `check( )`, `sleep( )`, `child( )` and `std.task.run( work, stop )`.

| Member | What it gives |
|--------|---------------|
| `token( )` | The token |
| `is_cancelled( )` | Whether the token is cancelled |
| `reason( )` | An `Optional( of std.signal.Signal )`: the first signal, when one cancelled it |

A policy says what later signals do: `std.signal.shutdown( std.signal.ShutdownPolicy.cooperative )`.

| `std.signal.ShutdownPolicy` | After the first signal |
|-----------------------------|------------------------|
| `terminate_on_interrupt` (the default) | An interrupt ends the process |
| `terminate_on_repeat` | Any of its signals ends the process |
| `cooperative` | Nothing more happens |

* `shutdown( )` leaves ignored signals ignored, so when all of them are, no signal cancels the token
* `token( )` gives the shutdown's own token. Cancelling it in code cancels everything that has it, gives no `reason( )` and does not count as a first signal

Ending the process this way runs no destructors, and the exit status is 128 plus the signal's number.  Signals that come close together can count as one.

`std.signal.shutdown( signals, policy )` chooses the signals.

## Waiting for Signals

```basic
import std.signal
import std.task

function Reload( )
endfunction

function Main( ) as Int32
	var shutdown = std.signal.shutdown( )
	var stop = shutdown.token( )
	var signals = std.signal.watch( std.signal.Signal.hangup )
	try
		while true
			_ = signals.wait( stop )
			Reload( )
		wend
	catch( _ as std.task.CancelledError )
		std.io.println( "stopping" )
	endtry
	return 0
endfunction
```

`std.signal.watch( signal )`, or `std.signal.watch( { a, b } )`, gives a `Watcher`.

| Member | What it does |
|--------|--------------|
| `wait( )` | Waits for a signal, and takes it |
| `wait( token )` | The same, but throws a `std.task.CancelledError` when the token is cancelled |
| `wait_for( time )`, `wait_for( time, token )` | An `Optional( of std.signal.Signal )`, with nothing when the time passes first |
| `poll( )` | The same, without waiting |

* A `switch` on the signal needs a case for every `std.signal.Signal`, or a `default`
* Each watcher of a signal gets its own notification
* A signal that arrives again before it is taken counts once, and signals of different kinds have no order
* When the token is cancelled and a signal is waiting, the cancellation is what `wait` gives, and the signal stays
* A new watcher is not given signals that came before it. A signal that arrives while a subscription is made or ended can be lost
* A time that is not positive does not wait. A list of signals must not be empty

## Waiting in a Task

A task can do the waiting, so that the program can get on with other work.  When the work is a single expression, the short form of a lambda does:

```basic
import std.signal
import std.task

function DoOtherWork( )
endfunction

function Main( ) as Int32
	var shutdown = std.signal.shutdown( )
	var signals = std.signal.watch( std.signal.Signal.hangup )
	var hangup = std.task.run( |token| signals.wait( token ), shutdown.token( ) )
	DoOtherWork( )
	try
		_ = std.task.wait( hangup )
		std.io.println( "reload" )
	catch( _ as std.task.CancelledError )
		std.io.println( "stopping" )
	endtry
	return 0
endfunction
```

The watcher is made first, so no signal is missed before the task starts.  `signals` is moved into the lambda, as nothing else uses it.  The task's token is a child of the one given to `std.task.run`, and a `CancelledError` comes out of `std.task.wait`.

## The Signals

`std.signal.Signal` is `interrupt`, `terminate`, `hangup`, `quit`, `user1`, `user2`, `window_change` and `console_break`.  Every target has all of them, and `std.signal.is_supported( signal )` says whether it can use one.  `console_break` is only for Windows, and the others, except `interrupt`, are not.

Using one that the target does not have is a compile error when it is a constant, and a precondition violation otherwise.  Code for one target goes in a `when`, as both branches of an `if` are checked:

```basic
import std.signal

function Main( ) as Int32
	when std.signal.is_supported( std.signal.Signal.hangup ) then
		var reloads = std.signal.watch( std.signal.Signal.hangup )
		_ = reloads
	endwhen
	return 0
endfunction
```

## Rules

* A `Watcher` or `Shutdown` can be moved but not copied.  Its subscription ends when it does, and when the last one for a signal ends, what the signal did before is restored
* A signal that is already ignored, such as hangup under `nohup`, stays ignored and is never delivered.  `std.signal.watch( signals, true )` and `std.signal.shutdown( signals, policy, true )` replace that
* A signal that other code, such as a C library, has a handler for is left alone, and subscribing to it throws a `std.signal.SignalConflictError`.  `lli` is such code
* `std.signal.send_self( signal )` sends a signal to this process.  It does not wait for it to arrive.  With no subscriber, the signal does what it did before, which can end the program
* A signal does not interrupt a read or a C call that waits, and `SIGPIPE` is not changed
* Subscribing to several signals takes all of them or none
* `SIGKILL`, `SIGSTOP`, `SIGPIPE` and fault signals such as `SIGSEGV` cannot be subscribed to
* A `std.signal.SignalError` means that the system refused to register or send
* The child of a `fork` that does not call `exec` cannot use signals

## How It Works

No Basically code runs in a signal handler. The handler sets a bit, writes a byte to a pipe and restores `errno`. A dispatcher thread reads the pipe, gives the bits to each subscription, cancels tokens and wakes waiters. The first subscription makes the thread and the pipe, which last as long as the process, and a program that does not subscribe has neither. This was chosen over a thread that uses `sigwait`, which needs every thread to block the signals, including those that C libraries make.

## Not Yet

* Windows: `interrupt` and `console_break`. Registering or sending there throws `std.signal.SignalError`
* Testing on macOS and ARM64
* `wait_until( deadline )`, and taking all pending signals at once
* Waiting for signals together with tasks, timers and channels
* More signals, such as for child processes and alarms
