# Tasks and Concurrency

[← Back to README](../readme.md)

## Contents

- [Tasks](#tasks)
  - [Sendable Classes](#sendable-classes)
  - [Cancelling and Time Limits](#cancelling-and-time-limits)
  - [Combining Tasks](#combining-tasks)
  - [Working on an Array](#working-on-an-array)
- [Channels](#channels)
  - [Closing](#closing)
  - [Waiting with a Limit](#waiting-with-a-limit)
  - [Deadlocks](#deadlocks)

---

## Tasks

A task is work that another thread does. After `import std.task`, `std.task.run( work )` starts one and gives a `std.Task( of T )`, where `T` is what `work` gives.  `std.task.wait( task )` gives the result

```basic
import std.task

function Length( path as String ) as Int64
	return std.io.read_text( path ).size( )
endfunction

function Main( args as String[] ) as Int32
	var lengths as std.Task( of Int64 )[]
	for i = 1 to args.size( )
		var path = args[i]
		lengths.append( std.task.run( function( ) Length( path ) ) )
	next
	while lengths.size( ) > 0
		std.io.println( std.task.wait( lengths.pop( ) ) )
	wend
	return 0
endfunction
```

* Tasks share nothing.  `work` is a callable with no parameters, and it has its own copies of the variables it captures, or they are moved into it (see [Lambdas](functions-and-operators.md#lambdas)).  Changing a variable in a task does not change it anywhere else; what a task makes is its result.  So there are no data races, and no locks.  [Channels](#channels) pass values between tasks while they run
* What goes in and out of a task must be sendable, which `std.refl.is_sendable( T )` tells. That goes for the errors it can throw too. Anything else is a compile error
* An error that leaves `work` is thrown by `std.task.wait`. As the compiler does not follow which task is waited for, `std.task.wait` of a `std.Task( of T )` can throw what any task with a `T` result can
* A `Task` can only be moved, and `std.task.wait` takes it, so waiting for one twice is a compile error
* A `Task` that is destroyed without being waited for is not wanted: if it has not started it never does, and otherwise it is cancelled and waited for.  Its result or error is destroyed.  So no work outlives the scope that started it, also when an error leaves
* `std.task.detach( task )` lets it run on its own instead.  Its result or error is not kept, and it ends when the program does, finished or not
* When `work` has no result, the task is a `std.Task( of std.task.Done )`
* There are as many threads as the computer can run at once, made when they are needed.  `std.task.wait` runs a task that no thread has started yet itself, so tasks can start and wait for others, to any depth, without running out of threads
* A constant cannot use a task

### Sendable Classes
The compiler does not send a class with a copy constructor to another thread, as its copies can refer to the same C object.  When the C library allows that object to be used by several threads at once, e.g. with an atomic reference count, `unsafe sendable` on the class says so:

```basic
declare function image_retain lib "image" ( image as Handle ) as Handle

class Image unsafe sendable
	private var h as Handle

	unsafe function Image( other as Image )
		h = image_retain( other.h )
	endfunction
endclass
```

* It is `unsafe` as the compiler cannot check it.  When it is wrong, there is a data race
* It speaks for the class's own `Handle`s only.  Its other members still have to be sendable, so a `Box( of T ) unsafe sendable` is sendable when its `T` is
* A class that can only be moved, such as `std.io.File`, does not need it

### Cancelling and Time Limits
Work that can be stopped early takes a `std.task.Token`.  It is cancelled when the result is not wanted any more, and the work looks at it where it can stop:

```basic
import std.task
import std.time

function Count( token as std.task.Token ) as Int64
	var n = 0
	while n < 1000000000
		token.check( )     ' throws a std.task.CancelledError when it is cancelled
		n = n + 1
	wend
	return n
endfunction

function Main( ) as Int32
	var count = std.task.timeout( std.task.run( Count ), std.time.milliseconds( 50 ) )
	try
		std.io.println( std.task.wait( count ) )
	catch( e as std.task.TimeoutError )
		std.io.println( e.message( ) )
	endtry
	return 0
endfunction
```

| Function | What it does |
|----------|--------------|
| `std.task.cancel( task )` | Cancels the task's token.  The task can still be waited for, which gives its result, or the `CancelledError` when the work threw it |
| `std.task.wait_for( task, time )` | Waits for at most `time`, and gives a `Boolean`: whether the task is done.  The task goes on either way |
| `std.task.timeout( task, time )` | A `Task` with the same result, but waiting for it throws a `std.task.TimeoutError` if the task is not done `time` after this call |
| `std.task.run( work, token )` | The task's own token is then a child of `token` |
| `token.check( )`, `token.is_cancelled( )` | Throws a `CancelledError`, or gives `true`, when it is cancelled |
| `token.sleep( time )` | Sleeps, but throws a `CancelledError` as soon as it is cancelled |
| `token.cancel( )` | Cancels it and its children |
| `token.child( )`, `token.child( time )` | A new token that is cancelled when `token` is.  With a `time`, it is also cancelled after that |

* Nothing stops work that does not look at its token, such as a C function that waits.  Destroying its `Task` waits until it ends.  A `timeout` gives up on time, and leaves the work to end on its own as if it was detached
* A token is explicit: a task that starts others passes on its token, `std.task.run( work, token )`, to have them cancelled with it.  Destroying their `Task`s, as when an error leaves, cancels them too
* `std.task.Token( )` makes a token of one's own, e.g. to cancel several tasks at once.  Copies are the same token, and it can be sent to other threads
* A time is any [`std.time.BasicDuration( of R, P )`](time.md#units-of-time), such as a `std.time.Duration` (`std.time.milliseconds( 20 )`) or `std.time.Seconds( 1 )`, which needs `import std.time` too

### Combining Tasks
Each of these takes tasks and gives a new `Task`, so they can be put together in any way, also with `std.task.timeout`:

```basic
import std.task

function Main( args as String[] ) as Int32
	var pages as std.Task( of String )[]
	for i = 1 to args.size( )
		var path = args[i]
		var text = std.task.run( function( ) std.io.read_text( path ) )
		pages.append( std.task.recover( text, std.fs.FileSystemError, function( e ) "(" + e.message( ) + ")" ) )
	next
	var total = std.task.and_then( std.task.all( pages ), function( texts )
		var size = 0
		foreach text in texts
			size = size + text.size( )
		next
		return size
	endfunction )
	std.io.println( std.task.wait( total ) )
	return 0
endfunction
```

| Function | The new task |
|----------|--------------|
| `std.task.and_then( task, work )` | Calls `work` with the result when `task` is done, and gives what `work` gives.  When `task` throws, `work` is not called and the error is the new task's.  `work` can take a token as a second parameter |
| `std.task.recover( task, E, work )` | The result of `task`, but when it throws an `E`, what `work` gives for the error, which must be the same type.  `work` can take a token as a second parameter |
| `std.task.recover( task, work )` | The same for any error, and `work` takes nothing |
| `std.task.all( tasks )` | The results of an array of tasks, as an array in the same order.  When one throws, the others are cancelled and waited for, and the error is the new task's |
| `std.task.race( tasks )` | The result, or the error, of the first that is done.  The others are cancelled, and end on their own |

* They take the tasks they are given.  Cancelling or dropping the new task cancels those, and `work`.  `std.task.recover( task, work )` does not call `work` when it is the new task that was cancelled
* `work` starts as soon as the task before it is done, whether or not anything waits.  `all` and `race` cancel the other tasks when something waits for the new task, or for one that comes after it
* As many tasks run at once as there are threads, and others have their turn when one is done, waits, or sleeps.  A task that is busy until it is cancelled keeps its thread until then

### Working on an Array
`std.task.parallel_map( values, work )` calls `work` with each element, using every thread, and gives an array of the results in the same order.  It returns when all are done:

```basic
import std.task

function Length( path as String ) as Int64
	return std.io.read_text( path ).size( )
endfunction

function Main( args as String[] ) as Int32
	foreach length in std.task.parallel_map( args.slice( 1, args.size( ) - 1 ), Length )
		std.io.println( length )
	next
	return 0
endfunction
```

* The array is split into parts, about four for each thread, and a task calls `work` for the elements of a part in order
* `work` can take a token as a second parameter.  The first error cancels the parts that are not done and is thrown when they have ended.  `std.task.parallel_map( values, work, token )` is also cancelled when `token` is, and then throws a `CancelledError`.  A part looks at its token before each element
* Each task has its own copy of `work` and the variables it captures, so they must be copyable, and a large one is copied for each part.  What `work` changes in them is lost
* Elements that own memory are moved to `work` when `values` is not used again, so they need not be copyable
* For little work on each element, such as adding 1, a loop can be faster, as the array is copied to the tasks and the results back
* For in-place parallel writes without copying the array back, `std.task.parallel_for_chunks( target, chunk_size, work [, token] )` runs `work` over disjoint chunks of a 1D `mutable` array `target`, passing `( start_index, MutableView( of T[] ) [, token] )`, and `std.task.parallel_for_rows( target, work [, token] )` runs `work` over disjoint rows of a 2D `mutable` array `target`, passing `( row_index, MutableView( of T[,] ) [, token] )` (see [Views](arrays.md#views)).  Both require `T` and `work` to be sendable and `work` to be copyable, wait for all tasks to finish, and cancel remaining work on the first error

## Channels
A channel is a queue that passes values from one task to another while both run.  After `import std.channel`, `std.channel.open( sender, receiver, capacity )` makes one and gives its two ends: a `std.channel.Sender( of T )`, which puts values in, and a `std.channel.Receiver( of T )`, which takes them out:

```basic
import std.channel
import std.task

function Total( readonly lines as std.channel.Receiver( of String ) ) as Int64
	var total = 0
	while true
		var line = lines.receive( )
		if not line.has_value( ) then
			return total
		endif
		total = total + line.take( ).size( )
	wend
endfunction

function Main( ) as Int32
	var sender as std.channel.Sender( of String )
	var receiver as std.channel.Receiver( of String )
	std.channel.open( sender, receiver, 16 )

	var total = std.task.run( function( ) Total( receiver ) )
	sender.send( "hello" )
	sender.send( "world" )
	sender.close( )
	std.io.println( std.task.wait( total ) )    ' 10
	return 0
endfunction
```

* A value is copied into the channel, or moved when the variable is not used after, and moved out, so tasks still share nothing.  `T` must be [sendable](#sendable-classes), and can be a type that can only be moved
* `capacity` is how many values the channel holds, at least 1.  `send( value )` waits while it is full, and `receive( )` waits while it is empty
* `receive( )` gives an `Optional( of T )`, which is nothing when the channel is closed and empty
* Both ends can be copied, which gives several producers and several consumers. Each value is received once, in the order they were added. No fairness between those that wait is promised
* The two ends given to `open` must not already be open. The capacity bounds the number of values, not the memory that they or waiting sends use
* Views, and values that hold one, are not sendable, so they cannot be put in a channel
* A constant cannot use a channel
* A wait for a channel in a task ends with a `std.task.CancelledError` when the task is cancelled, as when its `Task` is destroyed. It needs no token for that.  `send( value, token )` and `receive( token )` also stop when `token` is cancelled, which is how `Main` can be. This is unlike other waits on a token, and without it an error could leave a program waiting for a task that waits for a `Sender` that is not yet destroyed
* Cancelling does not close the channel. A call that is already cancelled throws even if it could have succeeded, and one that has sent or received a value is not undone
* A `send` that fails, as it is cancelled or no `Receiver` is left, destroys the value. Use `try_send_for` to get it back

### Closing
An end is given up with `close( )`, or when it is destroyed.  After `close( )` it cannot be used.

* Using an end that was never opened, was moved from or was closed is a precondition violation. Closing one copy does not close the others
* A channel closes when its last `Sender` goes.  Receivers get what is left, then nothing.  A `Sender` that is kept, also one whose copy a task has, keeps the channel open
* When the last `Receiver` goes, what is left is destroyed, and `send` throws a `std.channel.ClosedError`
* A channel that holds one of its own ends is never freed

### Waiting with a Limit

| Call | Gives |
|---|---|
| `sender.try_send_for( value, time )` | Nothing when the value was sent.  The value when there was no room in time, or no `Receiver` is left, so that it is not lost |
| `receiver.try_receive_for( time )` | A value, or nothing when none came in time, or the channel is closed and empty |
| `sender.is_closed( )` | Whether no `Receiver` is left |
| `receiver.is_closed( )` | Whether no `Sender` is left and the channel is empty |

Both calls can take a token too.  A time of zero does not wait.

### Deadlocks
Tasks and channels can wait for each other so that nothing can go on.  A program stops when `Main` and every task that runs wait, without a time limit, and nothing is left that could end a wait.  It says who waits for what:

```text
Fatal error: task/channel deadlock detected
Task #1, run by Main: waiting to receive on channel #1
Channel #1: 0/16 queued; 1 sender, 1 receiver
No runnable tasks or independent wake sources remain.
```

Here `Main` waits for a task that receives until the channel closes, while `Main` still has the `Sender`.  No thread had started the task, so `std.task.wait` ran it in the thread of `Main`.

* It does not find tasks that are stuck while others still run.  A time limit is the way out of that
* A thread that sleeps, waits for a signal or a process or is in a C call is not stuck, nor is a wait with a time limit or a token that a signal can cancel
* A library built with `--shared` or `--static` does not check, as C can call it from threads it does not know of
* A waiting task holds a thread, so many tasks that wait at once take many threads

### How Channels Work

* A value of at most 256 bytes, aligned to at most 16, that holds no lambda captures, is kept in the queue. Others are kept in a box on the heap. So sending a `String` or array moves its few words, however much it owns
* The queue is a lock-free ring. A mutex is taken only to sleep or to wake a thread that sleeps, each channel has its own, and no code of the program runs while one is held
* On an 8 core x86-64, one producer and one consumer pass about 51 million `Int64`s a second, and a value kept in the queue is 2 to 14 times as fast as a boxed one up to 256 bytes.

### Not Yet

* Waiting for several channels, tasks and timers at once
* `foreach` over a `Receiver`
* `try_send` and `try_receive` that do not wait and say why they failed
* Channels with no capacity or no limit, and weak ends

See [`examples/channels.bas`](../examples/channels.bas) for a pipeline of tasks.

