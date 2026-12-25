# Tasks and Concurrency

[← Back to README](../readme.md)

## Contents

- [Tasks](#tasks)
  - [Sendable Classes](#sendable-classes)
  - [Cancelling and Time Limits](#cancelling-and-time-limits)
  - [Combining Tasks](#combining-tasks)
  - [Working on an Array](#working-on-an-array)

---

## Tasks
A task is work that another thread does.  After `import std.task`, `std.task.run( work )` starts one and gives a `Task( of T )`, where `T` is what `work` gives.  `std.task.wait( task )` gives the result

```basic
import std.task

function Length( path as String ) as Int64
	return std.io.read_text( path ).size( )
endfunction

function Main( args as String[] ) as Int32
	var lengths as Task( of Int64 )[]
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

* Tasks share nothing.  `work` is a callable with no parameters, and it has its own copies of the variables it captures, or they are moved into it (see [Lambdas](functions-and-operators.md#lambdas)).  Changing a variable in a task does not change it anywhere else; what a task makes is its result.  So there are no data races, and no locks
* What goes in and out of a task must be sendable, which `std.refl.sendable( T )` tells.  That goes for the errors it can throw too.  Anything else is a compile error
* An error that leaves `work` is thrown by `std.task.wait`.  As the compiler does not follow which task is waited for, `std.task.wait` of a `Task( of T )` can throw what any task with a `T` result can
* A `Task` can only be moved, and `std.task.wait` takes it, so waiting for one twice is a compile error
* A `Task` that is destroyed without being waited for is not wanted: if it has not started it never does, and otherwise it is cancelled and waited for.  Its result or error is destroyed.  So no work outlives the scope that started it, also when an error leaves
* `std.task.detach( task )` lets it run on its own instead.  Its result or error is not kept, and it ends when the program does, finished or not
* When `work` has no result, the task is a `Task( of std.task.Done )`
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
	var pages as Task( of String )[]
	for i = 1 to args.size( )
		var path = args[i]
		var text = std.task.run( function( ) std.io.read_text( path ) )
		pages.append( std.task.recover( text, ErrorType, function( e ) "(" + e.message( ) + ")" ) )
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
