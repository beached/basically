# Processes and Pipes

[← Back to README](../readme.md)

`import std.process` runs other programs and talks to them through pipes. It works on Linux and macOS, and has only been tested on Linux.

## Contents

- [Running a Program](#running-a-program)
- [Commands](#commands)
- [A Running Child](#a-running-child)
- [Pipes](#pipes)
- [Pipelines](#pipelines)
- [More Pipes to a Child](#more-pipes-to-a-child)
- [Typed Messages](#typed-messages)
- [Isolated Tasks](#isolated-tasks)
- [Cancelling and Time Limits](#cancelling-and-time-limits)
- [Errors](#errors)
- [How It Works](#how-it-works)
- [Not Yet](#not-yet)

## Running a Program

`run` starts a program, waits for it to end and collects what it wrote.

```basic
import std.process

function Main( ) as Int32
	var result = std.process.run( "git", { "--version" } )
	result.check( )
	std.io.print( result.output_text( ) )
	return 0
endfunction
```

* There is no shell. The arguments reach the program as they are, so a space, quote or `*` in one needs no care. To use a shell, run `sh` with `-c`
* A program that fails does not throw. Its status is in `result.status`, and `result.success( )` tells whether it exited with 0
* `check( )` throws `std.process.ExitError` when it did not succeed, and `checked( )` does the same and gives the result back
* A program that cannot be started throws `std.process.ProcessError`
* `result.output` and `result.errors` are bytes.  `output_text( )` and `errors_text( )` give them as `String`s, with U+FFFD for bytes that are not UTF-8
* The input is written while both outputs are read, so a full pipe does not stop either side. A program that closes its input early is not an error

A second argument, a `String` or `Byte[]`, is given to the program as its input:

```basic
var sorted = std.process.run( std.process.Command( "sort" ), "pear\napple\n" )
```

Without one, the input of a program that `run` starts is empty. Giving an input to a command that also says where its input comes from throws `std.process.ProcessError`.

`std.process.run( program, arguments )` is for when there is nothing else to set. A token is the last argument, and cancelling it ends the program that was run.

## Commands

A `Command` says what to run. It is a value, so it can be kept, copied and changed.

```basic
var command = std.process.Command( "make", { "-j8" } )
command.directory = "build"
command.set_environment( "CC", "clang" )
command.errors = std.process.Stdio.merge
var result = std.process.run( command )
```

| Member or function                                           | What it does                                                                            |
|--------------------------------------------------------------|-----------------------------------------------------------------------------------------|
| `program`, `arguments`                                       | What to run.  A name without a `/` is looked for in `PATH`                              |
| `directory`                                                  | Where it starts.  Empty is this program's directory                                     |
| `set_environment`, `remove_environment`, `clear_environment` | Changes to the environment, which is otherwise this program's                           |
| `input`, `output`, `errors`                                  | What each standard stream is                                                            |
| `input_from_file`, `output_to_file`, `errors_to_file`        | A file as a stream                                                                      |
| `append_output_to_file`, `append_errors_to_file`             | The same, adding to the file                                                            |
| `capture_limit`                                              | The most bytes of output and errors that `run` collects.  -1, as it starts, is no limit |

* The changes to the environment are made when the program is started.  `clear_environment` starts from an empty one, and `PATH` is searched as the program will have it
* A relative program path is relative to `directory`. A file for a stream is relative to this program's directory
* A name or value of the environment that cannot be one throws `std.process.ProcessError`
* Going over `capture_limit` ends the program and throws `std.process.ProcessError`

| `std.process.Stdio` | The stream                                         |
|---------------------|----------------------------------------------------|
| `automatic`         | What `run` or `start` does when nothing is said    |
| `inherit`           | This program's own                                 |
| `pipe`              | A pipe to this program                             |
| `discard`           | Nothing: input is empty, and output is thrown away |
| `merge`             | For `errors`: the same place as `output`           |

## A Running Child

`start` does not wait. It gives a `Child`, and the streams are this program's own unless the command says otherwise.

```basic
var command = std.process.Command( "cat" )
command.input = std.process.Stdio.pipe
command.output = std.process.Stdio.pipe
var child = std.process.start( command )
var to_child = child.take_input( )
var from_child = child.take_output( )
to_child.write_line( "hello" )
to_child.close( )
std.io.println( from_child.read_line( ) )
var status = child.wait( )
```

| Function                                            | What it does                                              |
|-----------------------------------------------------|-----------------------------------------------------------|
| `take_input( )`, `take_output( )`, `take_errors( )` | The end of a stream that is a pipe.  Each is given once   |
| `wait( )`                                           | Waits for the end, and gives the `std.process.ExitStatus` |
| `wait_for( time )`, `poll( )`                       | Nothing when it has not ended, within the time or now     |
| `terminate( )`, `kill( )`, `send( signal )`         | Asks it to end, ends it, or sends a [signal](signals.md)  |
| `detach( )`                                         | Lets it run on without this program                       |
| `id( )`                                             | The process number                                        |

* A `Child` can be moved, such as into a task, but not copied
* A `Child` that is destroyed while its program runs asks it to end, waits 2 seconds and then ends it. Use `detach( )` for one that should stay
* The status is kept once collected, so `wait( )` can be called again. A signal is never sent to a child that has been collected or detached, as its number may be another process's
* Only the child is ended, not the processes that it started. One of those can hold a pipe open, and a read then waits for it
* `detach( )` does not leave a zombie: the runtime still collects the child
* `wait( )` closes an input that was not taken
* `ExitStatus` has `success( )`, `code( )`, which is nothing when a signal ended the program, and `signal_number( )`
* **Take the output before waiting.**  A child that writes much to a pipe that nothing reads waits, and so `wait( )` would not return.  `run` does not have this problem

## Pipes

`take_input( )` gives a `PipeWriter` and the others a `PipeReader`.  `std.process.open_pipe( reader, writer )` makes a pipe within this program, such as between two tasks.

| `PipeReader`                    | Gives                                               | Waits until               |
|---------------------------------|-----------------------------------------------------|---------------------------|
| `read_line( )`                  | The next line without its ending.  Empty at the end | The line is complete      |
| `read_text( )`, `read_bytes( )` | All that is left                                    | The end                   |
| `read_bytes( count )`           | `count` bytes, fewer only at the end                | It has them               |
| `read_some( count )`            | Up to `count` bytes, empty only at the end          | Anything has arrived      |
| `read_exact( count )`           | `count` bytes, and throws when the end comes first  | It has them               |
| `at_end( )`                     | Whether nothing more will come                      | There is data, or the end |

Use `read_some` to talk with a program that sends a question and waits for the answer.

A `PipeWriter` has `write`, `write_line`, `write_bytes`, `print`, `println`, `dump` and `dumpln`. Nothing is kept in a buffer. It is a `std.Sink`, and `close( )` lets the reader come to the end. Writing to a pipe that nothing reads throws `std.process.ProcessError`.

* Both ends can be moved but not copied, and closing one twice is harmless
* Every read and write can take a token.  `write_bytes` writes everything or throws, and one that is cancelled can have written part
* `at_end( )` can wait, as a pipe with nothing in it may not be at its end. What it reads to find out is kept
* A `PipeReader` is not a `std.Source`

`std.process.adopt_reader( fd )` and `adopt_writer( fd )` take over a descriptor from elsewhere, such as a socket from a C library. The result closes it, and it is made not to block, which also holds for every other copy of it.

## Pipelines

A `Pipeline` connects commands directly, as `|` does in a shell.

```basic
var list = std.process.Command( "ls", { "/" } )
var count = std.process.Command( "wc", { "-l" } )
var result = std.process.run( std.process.Pipeline( { list, count } ) ).checked( )
```

* `run` takes input and a token as it does for one command, and `start` gives a `RunningPipeline`
* The result has a `statuses` and an `errors` for each command.  `check( )` throws for the first that failed, and `ExitError.stage` says which
* A command before the last that `SIGPIPE` ends did not fail, as in `yes | head -1`
* `capture_limit` is the pipeline's, not the commands'
* The bytes pass between the commands without going through this program
* A pipeline with no commands, or a command that redirects a stream the pipeline connects, throws `std.process.ProcessError`
* When one command cannot be started, those already started are ended

## More Pipes to a Child

A child can have pipes besides its standard streams, known by their descriptor numbers from 3 to 1023.

```basic
var command = std.process.Command( "sh", { "-c", "read line <&3; echo \"got $line\" >&4" } )
command.pipe_to_child( 3 )
command.pipe_from_child( 4 )
var child = std.process.start( command )
var jobs = child.take_writer( 3 )
var results = child.take_reader( 4 )
jobs.write_line( "work" )
jobs.close( )
std.io.println( results.read_line( ) )
```

A Basically program that is started this way takes its ends with `std.process.inherited_reader( 3 )` and `inherited_writer( 4 )`, each once.

* The `Command` only says which pipes it wants, and `start` makes them, so it can still be copied
* `run` does not take such a command, as nothing would be at the other end
* The commands of a pipeline can have them too, and `RunningPipeline` has `take_writer( stage, n )` and `take_reader( stage, n )`
* Programs that a child starts do not get its inherited pipes

## Typed Messages

`send` writes a value as one message, and `receive` reads it, using [`std.binary`](stdlib.md#binary-serialization). Here a program starts itself to do the work:

```basic
import std.process

class Job
	var name = ""
	var size = 0
endclass

function Worker( )
	var jobs = std.process.inherited_reader( 3 )
	var results = std.process.inherited_writer( 4 )
	loop
		var message = jobs.receive( Job )
		if not message.has_value( ) then
			break
		endif
		var job = message.value( )
		job.size = job.name.size( )
		results.send( job )
	endloop
endfunction

function Main( args as String[] ) as Int32
	if args.size( ) > 1 then
		Worker( )
		return 0
	endif
	' The path of this program, on Linux
	var command = std.process.Command( "/proc/self/exe", { "worker" } )
	command.pipe_to_child( 3 )
	command.pipe_from_child( 4 )
	var child = std.process.start( command )
	var jobs = child.take_writer( 3 )
	var results = child.take_reader( 4 )

	var job as Job
	job.name = "report.txt"
	jobs.send( job )
	jobs.close( )
	var done = results.receive( Job ).value( )
	std.io.println( "{} {}", done.name, done.size )
	_ = child.wait( )
	return 0
endfunction
```

* A message is a mark, a number made from the names and types that the value holds, its length and its bytes. The number does not show a change to what a custom `write` does
* One pipe has one writer and one reader, so messages do not mix
* Both sides must be the same build. To talk to any other program, use a format such as [JSON](json.md)
* `receive( T )` gives an `Optional( of T )`, which is nothing once the writer has closed
* A message that is not a `T`, is over the limit or is cut short throws `std.binary.DecodeError`, and closes the reader.  `set_message_limit` changes the limit of 16 MiB
* A `receive` that is cancelled takes nothing, and can be made again. A `send` that is cancelled with part written closes the writer
* What can be sent is what [`std.binary`](stdlib.md#binary-serialization) can encode
* **Do not send a descriptor number,** such as an `Int32` from a C library. It is a number like any other, so nothing can refuse it, and in the other program it names nothing, or something else. Give a child a descriptor with [`pipe_to_child`](#more-pipes-to-a-child)

## Isolated Tasks

`std.process.isolate( function, arguments... )` calls a function in this program started again, and gives a `std.Task` for its result. A crash there, or a hang, cannot harm the program that waits.

```basic
import std.process
import std.task
import std.time

function Length( readonly text as String ) as Int64
	return text.size( )
endfunction

unsafe function Main( ) as Int32
	var length = std.process.isolate( Length, "untrusted text" )
	try
		std.io.println( std.task.wait( std.task.timeout( length, std.time.seconds( 5 ) ) ) )
	catch( error as std.process.IsolatedError )
		std.io.println( "it crashed: {}", error.text )
	catch( _ as std.task.TimeoutError )
		std.io.println( "it took too long" )
	endtry
	return 0
endfunction
```

* The function is named, or is a lambda that captures nothing. It has a result and no `mutable` parameter
* The arguments, the result and whatever the function can throw are sent with [`std.binary`](stdlib.md#binary-serialization), so each has to be something it can encode. A class with a constructor, which an error often has, needs `write` and `read` in a `customize std.Binary` block
* An error is thrown again in the program that waits, as the type it was thrown as.  `std.process.IsolatedError` says that the child ended without an answer
* Arguments keep the types they have at the call, and the function has to take those
* `Main` does not run in the child, so what it set up is not there. The environment, directory, standard output and standard error are the same, and standard input is empty
* Time limits and cancelling end the child
* It is not a sandbox: the child can do all that the program can
* A shared or static library cannot use it
* Descriptors 3 and 4 carry the arguments and the reply, and others that are not passed are closed
* On Linux the child is killed when its parent ends. On macOS it can outlive the program
* A set-uid program exits instead of running a task, as anyone could start it this way

To give the task a file or socket, list its descriptor with the number it is to have there, from 5 up:

```basic
var options = std.process.Isolation( )
options.pass_descriptor( socket, 5 )
var reply = std.process.isolate( options, Serve, request )

' in Serve
var connection = std.process.adopt_reader( 5 as Int32 )
```

Sending a descriptor's number as an argument does not work, as the child does not have that descriptor.

## Cancelling and Time Limits

Every wait stops when the current [task](tasks.md#cancelling-and-time-limits) is cancelled, and most take a token as their last argument. A token can have a time limit:

```basic
import std.process
import std.task
import std.time

function Main( ) as Int32
	var limit = std.task.Token( ).child( std.time.seconds( 5 ) )
	var result = std.process.run( std.process.Command( "sleep", { "1" } ), limit )
	result.check( )
	return 0
endfunction
```

* A cancelled wait throws `std.task.CancelledError`
* A cancelled `run` ends the program it started
* A cancelled `child.wait( )` stops waiting, and leaves the program running
* A cancelled read keeps what had arrived for the next one

## Errors

| Error                      | When                                                                                                                                     |
|----------------------------|------------------------------------------------------------------------------------------------------------------------------------------|
| `std.process.ProcessError` | The system would not do what was asked, such as starting a program that is not there.  `message( )` says what, and `code` is C's `errno` |
| `std.process.ExitError`    | `check( )` or `checked( )` on a result that did not succeed.  It has the `status`, `output` and `errors`                                 |
| `std.task.CancelledError`  | A wait was cancelled                                                                                                                     |
| `std.binary.DecodeError`   | A message was not what was asked for                                                                                                     |

A program that cannot be started is reported by `posix_spawn`. POSIX also allows that to show as exit status 127, which cannot be told from a program that exits with 127.

## How It Works

* A program is started with `posix_spawn`, not `fork`, as a `fork` of a program with threads can leave locks held by threads that are not there. Pipes and files are close-on-exec, and descriptors that are not passed are closed in the child
* A wait on a pipe or a process is a `poll` that also watches for cancellation, and the thread pool is told that the thread is blocked. A process is watched with `pidfd_open` on Linux (5.3) and `kqueue` on macOS. `epoll` and `io_uring` would gain nothing for so few descriptors, and `io_uring` is often not allowed
* `run` uses one such loop in the calling thread, without tasks or channels
* A thread that waits for a process or a pipe counts as running for [deadlock detection](tasks.md#deadlocks), as something outside can wake it
* `SIGPIPE` is blocked around a write (`F_SETNOSIGPIPE` on macOS), so what the signal does to the rest of the program is not changed
* An isolated task is this program started again, which runs an entry that the compiler made for the function, before `Main`. A constant cannot start a process

## Not Yet

* Windows
* A standard input of this program that can be cancelled and is not buffered
* Terminals, process groups and sessions, users, `umask`, limits and priorities
* `foreach` over the lines of a pipe
* Named pipes, Unix domain sockets and shared memory
* Waiting for pipes, children, channels and timers at once
