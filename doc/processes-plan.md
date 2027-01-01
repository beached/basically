# Processes and Pipes Plan

[← Back to README](../readme.md)

Status: proposed 2027-01-01.  [Step](#steps) 1 is built: `__WaitForDescriptors`, `__ReadDescriptor`, `__WriteDescriptor` and `__OpenPipe` in `lib/std/task_runtime`, and files are opened close-on-exec. Step 2 is built: `std.process` has `Command`, `ExitStatus`, `Child` and `start`. Step 3 is built: `PipeReader`, `PipeWriter`, `open_pipe`, `Stdio.pipe` and `run`. Step 4 is built: `Pipeline`, `RunningPipeline` and `PipelineResult`. Step 5 is built: passed pipes. Step 6 is built: `std.binary`, described in [the library guide](stdlib.md#binary-serialization). Step 7 is built: [typed messages](#typed-messages). Step 8 is written: [the guide](processes.md). Step 9 is built: [isolated tasks](#isolated-tasks). Tested on Linux only; that macOS's `fopen` takes `e` is not checked.

## Goal

Run other programs, give them input, read their output, and join them with pipes, from `import std.process`. Linux and macOS first.

Later steps add `std.binary`, to send values through pipes, and process-isolated tasks. The binary library is useful on its own.

## Principles

* **No shell.**  A program and its arguments are given apart and passed as they are, so there is no shell quoting or shell injection. A program can still interpret an argument as an option or as code. A shell is run by naming it: `std.process.Command( "sh", { "-c", text } )`
* **Owned, as tasks are.**  A `Child` and the ends of a pipe can be moved but not copied, and no owned direct child outlives its `Child` unless it is detached; descendants are not owned
* **Data is given back.**  Output is `Byte`s and the exit status is a value. The program decides what is an error and what to print
* **Waits on a process are like other waits.**  `run` and `wait` take a token, stop when the task is cancelled, and let other tasks run. Pipe reads and writes use the same cancellable descriptor wait; they do not leave a detached task blocked when cancelled
* **No new syntax**

## Running to the End

```basic
import std.process

function Main( ) as Int32
	var result = std.process.run( std.process.Command( "git", { "status", "--short" } ) )
	result.check( )     ' throws a std.process.ExitError when it did not succeed
	std.io.print( result.output_text( ) )
	return 0
endfunction
```

| Call                                                    | What it does                                                                                          |
|---------------------------------------------------------|-------------------------------------------------------------------------------------------------------|
| `run( command )`                                        | Starts it, collects its output and errors, and waits.  Its input is empty                             |
| `run( command, input )`                                 | The same, with a `String` or `Byte[]` as its input                                                    |
| `run( command, token )`, `run( command, input, token )` | Also stops when the token is cancelled, which ends the program run                                    |
| `run( program, arguments )`                             | The same as `run( std.process.Command( program, arguments ) )`, for when there is nothing else to set |

* `run` returns a `std.process.Result`: `status` as an `ExitStatus`, `output` and `errors` as `Byte[]`, `output_text( )` and `errors_text( )` (bytes that are not UTF-8 become U+FFFD), `check( )` and `checked( )`, which is `check( )` that gives the result back:

```basic
var text = std.process.run( "git", { "status" } ).checked( ).output_text( )
```

* `run` writes the input and reads both outputs at the same time, so neither side waits for the other just because a pipe is full. This does not prevent a deadlock in the program's own protocol
* `capture_limit`, a member of `Command` and of `Pipeline`, bounds the captured output and errors together. There is no limit by default, as `std.io.read_text` has none. Exceeding it cancels the I/O, ends the child and throws a process error
* If the child closes its input early, `run` stops writing, continues collecting and returns its status. A direct pipe write still throws for a broken pipe. An input-taking overload rejects a conflicting input redirection
* Cancelling `run` ends and reaps its direct child (or the owned stages of a pipeline), cancels its I/O and reports cancellation through the usual task mechanism
* A reported failure to start a program, such as one that is not found, throws a `std.process.ProcessError` with the OS error number (see the spawn-error caveat in [Implementation](#implementation)). One that runs and fails is not an error until `check( )` or `checked( )`
* `ExitError` contains the exit status (and the collected result where available), so the caller can inspect the failure
* A time limit is a token: `std.process.run( command, token.child( std.time.seconds( 5 ) ) )` or `std.task.timeout`

## Command

A copyable value that says what to run, and holds no resources.

| Member                                                                                                        | Default                                         |
|---------------------------------------------------------------------------------------------------------------|-------------------------------------------------|
| `Command( program )`, `Command( program, arguments )`                                                         | A `program` with no `/` is looked for in `PATH` |
| `arguments as String[]`                                                                                       |                                                 |
| `directory as String`                                                                                         | This process's                                  |
| `set_environment( name, value )`, `remove_environment( name )`, `clear_environment( )`                        | This process's environment                      |
| `input`, `output`, `errors` as `std.process.Stdio`                                                            | `automatic`                                     |
| `input_from_file( path )`, `output_to_file( path )`, `append_output_to_file( path )`, and the same for errors |                                                 |
| `capture_limit as Int64`, the most that `run` collects                                                        | -1, no limit                                    |

* A command's environment is a set of changes to the inherited environment, applied at `start` or `run`.  `clear_environment` uses an empty environment as its base. The executable search uses the resulting `PATH` (a documented system default if absent), and relative paths are relative to the requested child's directory. Redirection files, such as `output_to_file`, are relative to this program's directory. Implement this explicitly if the platform's spawn search differs
* Embedded NULs in the program, arguments, directory, paths or environment are rejected, as are invalid environment names. Empty arguments are valid. Redirection setup failures report a process launch error

`Stdio` is an enum:

| Value               | `start`                        | `run`                                                                     |
|---------------------|--------------------------------|---------------------------------------------------------------------------|
| `automatic`         | Inherits                       | Collects output and errors, and gives the input it was passed, or nothing |
| `inherit`           | This process's                 | This process's                                                            |
| `pipe`              | A pipe, taken from the `Child` | The same as `automatic`                                                   |
| `discard`           | Nowhere, and input is empty    | The same                                                                  |
| `merge`, for errors | The same place as output       | The same                                                                  |

## A Running Child

`std.process.start( command )` gives a `std.process.Child`.

```basic
import std.process
import std.task

function Main( ) as Int32
	var command = std.process.Command( "grep", { "TODO" } )
	command.input = std.process.Stdio.pipe
	command.output = std.process.Stdio.pipe
	var child = std.process.start( command )

	var input = child.take_input( )
	var writer = std.task.run( function( )
		input.write_line( "TODO: pipes" )
		input.write_line( "done: plan" )
		input.close( )
	endfunction )

	var output = child.take_output( )
	while not output.at_end( )
		std.io.println( output.read_line( ) )
	wend
	std.task.wait( writer )
	std.io.println( child.wait( ).code( ) )
	return 0
endfunction
```

| `Child` member                                           | What it does                                                       |
|----------------------------------------------------------|--------------------------------------------------------------------|
| `take_input( )`, `take_output( )`, `take_errors( )`      | The pipe's end, once.  Only for a `pipe` setting                   |
| `wait( )`, `wait( token )`                               | The `ExitStatus`.  Closes an input that was not taken              |
| `wait_for( time )`, `wait_for( time, token )`, `poll( )` | `Optional( of ExitStatus )`                                        |
| `take_writer( n )`, `take_reader( n )`                   | The end of a [passed pipe](#passing-pipes-to-a-child), once        |
| `send( signal )`                                         | A `std.signal.Signal`                                              |
| `terminate( )`, `kill( )`                                | Asks it to end; ends it                                            |
| `detach( )`                                              | Lets it run on and transfers reaping responsibility to the runtime |
| `id( )`                                                  | The process's number                                               |

* Destroying a live `Child` that was not detached closes its remaining owned pipe ends, asks the child to terminate, gives it a short grace period, kills it if necessary, and reaps it. The destructor does not throw. This applies even when leaving a scope because of an error; the grace period must not extend indefinitely. OS failures or a child stuck in an uninterruptible kernel operation may prevent prompt cleanup
* Once an exit status has been collected it is cached: subsequent `wait`, `poll` and `wait_for` return the same status. Sending a signal to an already-collected or detached child is rejected, never sent to a reused PID. A moved-from child is empty
* Cancelling `child.wait( token )` cancels the wait, not the process; ownership stays with the caller. A timeout from `wait_for` gives nothing. In contrast, `run` owns the child and ends it on cancellation
* Detaching relinquishes process lifetime management, not reaping; the runtime arranges to collect the child without keeping the application alive. Pipe ends already taken from a child remain with their owners
* Only the child itself is ended, not processes that it started
* `ExitStatus` has `success( )`, `code( )`, an `Optional( of Int32 )`, and `signal_number( )`, an `Optional( of Int32 )` for one that a signal ended. It is a number, as `std.signal.Signal` does not have all of them

## Pipes

`std.process.PipeReader` and `std.process.PipeWriter` are the two ends.  `std.process.open_pipe( reader, writer )` makes one without a process, as `std.channel.open` does.

* They have the functions of a `std.io.File`: `read_line`, `at_end`, `read_text`, `read_bytes`, `write`, `write_line`, `write_bytes`, `print`, `println`, `close`, so code that takes either is generic in the usual way
* `std.process.adopt_reader( fd )` and `adopt_writer( fd )` are `unsafe` and take over a descriptor from elsewhere, such as a C library or a shell's `3<file`. It is closed by the reader or writer, made non-blocking (which holds for every copy of it) and not inherited. This is the one place a raw descriptor number is given. On Windows it would be a `Handle`
* A `PipeWriter` is a `std.Sink`. A `PipeReader` is not yet a `std.Source`: `read` is given a `readonly` source, and reading a pipe changes it
* Each has one owner and can be moved to a task
* Writes are not buffered by the library, so there is no `flush` to forget when the other side is waiting
* Writing when the reader has gone throws a `ProcessError` (`EPIPE`). It does not end the program, and what `SIGPIPE` does to standard output is not changed
* Reads and writes wait for readiness using the cancellable descriptor wait. They stop when the current task is cancelled, as channel waits do, without being passed its token, and each can also be given a token. They do not busy-wait or keep a task alive after cancellation. A read can reach EOF only after every write end is closed
* Beyond a `File`'s functions, `read_some( count )` gives up to `count` bytes as soon as there are any, empty only at the end, and `read_exact( count )` gives exactly `count`, throwing if the end comes first.  `read_bytes( count )` waits for all `count` or the end, as a `File`'s does. Every read and write takes an optional token. What a cancelled or failed read had received stays for the next read.  `write_bytes` writes all bytes or throws, and a cancelled write can have written part
* `at_end` reports EOF and may wait for data or EOF; a pipe with no data available is not necessarily at its end. Any byte read while checking is retained for subsequent reads. Closing an end twice is harmless
* Pipe ends taken before a child is destroyed remain owned by their takers; destruction does not close their descriptors

Pipes carry bytes between processes, and [typed messages](#typed-messages) are built on them. Values between tasks go through [channels](tasks.md#channels).

## Pipelines

`std.process.Pipeline( commands )` joins the output of each command to the input of the next, with the system's pipes, so the bytes do not pass through this process.

```basic
var list = std.process.Command( "ps", { "ax" } )
var find = std.process.Command( "grep", { "basically" } )
var result = std.process.run( std.process.Pipeline( { list, find } ) )
```

* `run` and `start` take a `Pipeline` as they take a `Command`. The first command's input and the last one's output are the pipeline's
* It succeeds when every command does, except that `check( )`, `checked( )` and `success( )` do not count a stage before the last that `SIGPIPE` ended, as a consumer can stop before its producer is done (`yes | head -1`). The result still has the status of each, in pipeline order
* An empty pipeline is invalid. Interior input/output redirections that conflict with the connections are rejected rather than silently overridden. Standard error is collected separately for each stage by default; an explicit merge follows that stage's output. The pipeline's `capture_limit` covers all captured streams, and those of its commands are not used
* `run` and `wait` give a `std.process.PipelineResult`: `statuses` and `errors` with one for each command, `output`, `success( )`, `output_text( )`, `errors_text( stage )`, `check( )` and `checked( )`. The `ExitError` from `check( )` has the `stage`
* Starting a pipeline gives a move-only `std.process.RunningPipeline`, distinct from the copyable description. It owns every stage and exposes the first input and final output. Waiting and cancellation use the same rules as a child
* If starting one stage fails, close the unused pipe ends, end and reap any stages already started, and report the launch error. The parent closes every unused end immediately so that it cannot prevent EOF
* It is a library class and not an operator.  `a | b` could be added later

## Binary Serialization

A step before typed messages and isolated tasks, which send values with it.  `import std.binary` is useful without processes too.

```basic
var bytes = std.binary.encode( document )
var copy = std.binary.decode( Document, bytes )
```

Values have no identity, so there are no shared references or cycles to keep track of: each part is written in order, and read back the same way.

* **Generic:** the types [handled automatically](#what-is-handled-automatically)
* **Same build only:** no versions or names in the bytes, and the machine's own scalar byte order and sizes. Values are encoded member by member, without class padding, addresses or uninitialized bytes. For compatible scalar arrays the implementation can copy their encoded representation in bulk. That is all isolated tasks need. A format for files or networks has to cope with changed classes and other machines, and is a separate design
* **Failure:** bytes that are not a value of the type throw a `std.binary.DecodeError`

### Handles and the Like

What stands for something outside the value does have identity, and its bytes mean nothing elsewhere. Encoding or decoding a type that has one anywhere in it, however deeply, is a compile error that names the member.

| Not generic                                            | Why                                                                       |
|--------------------------------------------------------|---------------------------------------------------------------------------|
| `Handle`, and any class with one                       | An address, or a C object                                                 |
| A class with a destructor or copy constructor          | It can own something that it keeps as a number, such as a file descriptor |
| `View`, `MutableView`, `std.CStringView`               | Borrowed memory, which decoding has nowhere to put                        |
| `std.io.File`, `std.io.MappedFile`, `Child`, pipe ends | Open in this process                                                      |
| Channel ends, `std.Task`, `std.task.Token`             | Shared with other threads                                                 |
| `std.Function`, lambdas with captures, `std.Any`       | What they hold is not known from the type                                 |
| `layout union` classes                                 | Nothing says which member is in use                                       |

* A destructor is detected by the class not being something that can be made while compiling, as reflection does not list destructors. A class that cannot be for another reason is rejected too
* An address kept as an integer, from `std.sys.address`, cannot be detected

### What Is Handled Automatically

* Numbers, `Boolean`, `Char8`, `Byte`, `CodePoint`, `enum`s, `String`s, arrays, `Optional` and variants
* A class with no destructor and either no constructor, or an `invariant` and a constructor that takes no arguments, all of whose members are public or allowed by `allow_private`, with nothing in it, however deeply, that is listed under [Handles and the Like](#handles-and-the-like)
* A class with `private` members opts in with `const allow_private = true` in its block. The other rules still apply

```basic
customize std.Binary( of Point )
	const allow_private = true
endcustomize
```

Anything else lists the members that go to its constructor, or has `write` and `read`.

Assigning members does not check an `invariant`, so `decode` asks [`std.refl.check_class_invariants( value )`](functions-and-operators.md#class-invariants) and throws `std.binary.DecodeError` with the failed clause.

### Customizing

`std.Binary( of T )` is a [customization point](compile-time-and-generics.md#customization-points). With no block, a type is handled generically.

* **An empty block opts out,** for a class that must not be sent, such as one whose members only make sense in this process. Encoding or decoding anything that holds one is then a compile error
* **A block with `write` and `read`** replaces the generic walk, also for a class with a `Handle`.  `read` gives back the object and can use a constructor, so the class needs no default constructor and keeps its own rules

The library reads the block: member lines are given to a constructor, `write` and `read` are called, `allow_private` walks every member, and a block with none of these opts out. A block with only one of `write` and `read` can go one way only.

```basic
' Not to be sent
customize std.Binary( of Session )
endcustomize

' Written and read its own way
customize std.Binary( of Samples )
	function write( out as std.binary.Writer mutable, readonly value as Samples )
		out.write( value.to_array( ) )
	endfunction

	function read( from as std.binary.Reader mutable ) as Samples
		return Samples( from.read( Float64[] ) )
	endfunction
endcustomize
```

The `std` types are covered by the library:

| Type                                         | How                                                                         |
|----------------------------------------------|-----------------------------------------------------------------------------|
| `Optional`, `std.Box`, variants, `std.Tuple` | In `std.binary`                                                             |
| `std.HashMap`, `std.HashSet`                 | Their elements, not the internal table                                      |
| `std.BigInt`                                 | `import std.binary_bigint`                                                  |
| `std.Bitset`, `std.DynamicBitset`            | `import std.binary_bitset`                                                  |
| Durations and time points                    | `import std.binary_time`                                                    |
| `std.io.StandardStream`                      | An empty block, as its descriptor number is checked only by its constructor |
| Open, borrowed or shared things              | Rejected                                                                    |

Arrays of more than one dimension and calendar values are not done yet.

### Bytes Are Not Trusted

An isolated child that parses hostile input, and is taken over through a bug in C code, can send back anything.

* Every length, `enum` value, `Boolean`, `CodePoint` and `String`'s UTF-8 is checked. Arrays are built an element at a time, and a `String`'s length is checked against the bytes left, so a forged length allocates nothing
* `std.binary.Limits` bounds the total bytes, each length, the lengths added together and the nesting depth. Custom readers use the same budget
* For a complete value, decoding rejects unexpected trailing bytes. A reader used inside another value consumes exactly its own representation
* A decoded object must satisfy its class's `invariant`. Writing members through reflection does not check it, so decoding checks it with `std.refl.check_class_invariants`. A constructor that member lines give values to, or that `read` calls, checks it as usual, and a failure there stops the program
* Generic decoding default-constructs the object and assigns its members. A class with constructors has an `invariant`, and the one that takes no arguments runs first
* Invalid input, including a failed invariant, is a `DecodeError`

## Isolated Tasks

Built 2027-01-01, tested on Linux only. Work that runs in its own process and gives a `std.Task( of T )`, so `wait`, `timeout`, `all`, `race`, `and_then` and `recover` work with it.

```basic
var parsed = std.process.isolate( Parse, untrusted_bytes )    ' std.Task( of Document )
var document = std.task.wait( std.task.timeout( parsed, std.time.seconds( 2 ) ) )
```

* A crash ends only the child, and `wait` throws an error for it
* Cancelling kills and reaps the child, so it also stops work that never looks at a token
* A program that ends does not wait for the work that `std.task.timeout` gave up on. On Linux the child asks to be killed when its parent dies (`PR_SET_PDEATHSIG`); on macOS nothing does that yet, so such a child can outlive the program
* Process isolation contains crashes and allows forced cancellation. It is not a sandbox: the child keeps the program's permissions

### How It Runs

The child is this program started again with `posix_spawn`, not a `fork`, so it has a fresh runtime and no locks held by threads that are not there.

1. The parent starts its own executable with the arguments sent on descriptor 3 and the reply read from descriptor 4, both as [`std.binary`](#binary-serialization) messages
2. An entry that the compiler generates runs before `Main`, decodes the arguments, calls the function, sends back what it gave or threw, and exits.  `Main` does not run
3. The task reads the reply. A crash, a reply that does not decode, and cancellation are different errors

What `Main` set up, such as signal handling or open files, is not there. The environment and current directory are the same.

### Descriptors

| Descriptor | What the child gets                                             |
|------------|-----------------------------------------------------------------|
| 0          | `/dev/null`, so that it cannot consume the parent's input       |
| 1 and 2    | The parent's, or `/dev/null` for one that the parent has closed |
| 3          | The reading end of a pipe, for the arguments                    |
| 4          | The writing end of a pipe, for the reply                        |
| 5 and up   | Closed, apart from those listed to be passed                    |

The entry checks that 3 and 4 are pipes in the right direction before it runs anything, and marks them so that programs the target starts do not get them. 0 to 2 are always filled, as a file that the child opens would otherwise take the number and receive stray output.

A list of descriptors can be passed explicitly:

```basic
var options = std.process.Isolation( )
options.pass_descriptor( socket, 5 )                     ' the number here, then in the child
var reply = std.process.isolate( options, Serve, request )

' in Serve
var connection = std.process.adopt_reader( 5 as Int32 )
```

* The child's numbers are from 5 up, each used once
* `isolate` duplicates a listed descriptor when it is called, as the child can start later, so the caller can close its own straight away
* The two processes share what the descriptor refers to, including its position and whether it blocks

### What Can Be Isolated

* A named function, or a lambda that captures nothing, so that all that is sent is in the call
* A parameter cannot be `mutable`: it borrows the caller's variable, and what the child changed would not come back
* Arguments, the result and everything that can be thrown must be something `std.binary` can encode. Borrowed things, open files, pipe ends, children, channel ends, tasks and tokens are compile errors
* A descriptor held as a plain number, such as an `Int32` from C, cannot be detected. It is closed in the child, so the documentation must say to list it instead of sending the number

### Compiler Work

* A numbered entry for each function and set of argument types given to `isolate`, and the code before `Main` that calls it
* The checks above, with the reply's error alternatives built from what the function can throw
* A compile error in `--shared` and `--static` builds, which have no executable of their own to start

**Errors** come back as their own types and are thrown again in the parent. The compiler knows every type that the target can throw once it has worked out the throw sets, which is after checking. Then, for each entry and each such type, it makes the library's functions that send one and that receive and throw it.  `isolate` counts as throwing what its target throws, as a call of the target would, and also the errors of a crash or a bad reply. A thrown type that cannot be encoded is a compile error

A set-uid program refuses to run an entry, as anyone can give it the two pipes and call a target without `Main`'s checks.

## Passing Pipes to a Child

A child can have pipes besides its three standard streams, named by their descriptor numbers, from 3 up.

```basic
var command = std.process.Command( "worker" )
command.pipe_to_child( 3 )
command.pipe_from_child( 4 )
var child = std.process.start( command )
var jobs = child.take_writer( 3 )
var results = child.take_reader( 4 )
```

A child that is a Basically program takes its ends with `std.process.inherited_reader( 3 )` and `std.process.inherited_writer( 4 )`.

* The `Command` only says which pipes it wants, so it still holds no resources and can be copied.  `start` makes them
* Numbers, rather than names, also work with other programs that are told a descriptor, such as `gpg --status-fd`
* An inherited end can be taken once, and is then close-on-exec, so ordinary subsequently spawned programs do not inherit it. Inherited ends that have not yet been claimed must not leak into subsequent Basically-spawned programs. A number that is not a pipe open in that direction throws a `ProcessError`
* `run` does not take such a command, as nothing would be at the other end
* A number is from 3 to 1023. The commands of a pipeline can have them too, and `RunningPipeline` gives the ends with `take_writer( stage, n )` and `take_reader( stage, n )`

## Typed Messages

Values are sent through a pipe, as through a channel, using [`std.binary`](#binary-serialization).

```basic
' In the parent
jobs.send( Job( "a.txt" ) )
jobs.close( )
var result = results.receive( Report )    ' an Optional( of Report )

' In the child
var jobs = std.process.inherited_reader( 3 )
var job = jobs.receive( Job )             ' nothing when the parent has closed its end
```

* `send( value )` on a `PipeWriter` writes one message, and `receive( T )` on a `PipeReader` gives an `Optional( of T )`, which is nothing at the end. Both also take a token
* Both programs must be the same build, as `std.binary` needs: a program that starts itself, or forks. Anything else needs an agreed format, such as JSON
* A message is a fixed mark, a number for its type, its length and its bytes. The number is a hash of the names and types of all that the type holds, so a different type, or the same name declared differently, is a `std.binary.DecodeError`. There is no identifier of the build, which would need the compiler, so a change to what a custom `write` does is not noticed
* The length is not trusted: `set_message_limit` bounds it, 16 MiB unless set, and memory grows with what arrives
* A `receive` takes nothing until the whole message is there, so one that is cancelled can be made again. A `send` that is cancelled or fails with part written closes the writer
* A message that is refused, or a pipe that ends inside one, closes the reader, as where the next one starts is not known
* One writer and one reader, which ownership gives, so messages do not mix

## Implementation

* **Starting:** `posix_spawn` or `posix_spawnp`, not arbitrary code after a threaded `fork` (but see [Isolated Tasks](#isolated-tasks)). Resolve the program using the specified environment and directory semantics. A startup error reported directly uses the error number returned by spawn, not necessarily ambient `errno`. POSIX also permits startup errors to appear as exit status 127; test platform behaviour and document any case that cannot be distinguished from an actual exit 127. Signals that this process handles or ignores for its own use are set back to default in the child, and its signal mask is empty
* **Descriptors:** pipes are made close-on-exec. Files are not today: `std.io.File` opens with `fopen` modes without `e`, so a child inherits every open file. Add `e` (check that macOS has it; otherwise use an atomic close-on-exec open with the appropriate stream wrapper), and close all other descriptors when spawning, except passed pipes (`posix_spawn_file_actions_addclosefrom_np` on Linux, glibc 2.34; `POSIX_SPAWN_CLOEXEC_DEFAULT` on macOS)
* **Descriptor mapping:** perform remapping without clobbering sources (including descriptors 0, 1, 2 and sparse destinations above them). Duplicate sources to temporary safe descriptors when needed, then apply the ordered actions and close every unused end. A close-from action alone cannot exempt arbitrary descriptor numbers; explicitly handle gaps and ordering. Use atomic close-on-exec creation when supported and avoid races with concurrent spawn
* **`SIGPIPE`:** on Linux, block it in the writing thread around the `write` and consume only a newly generated pending signal (do not remove one already pending on entry), restoring the original mask; on macOS, `F_SETNOSIGPIPE` on the descriptor
* **Waiting:** see [Blocking and Cancelling](#blocking-and-cancelling)
* **Deadlock detection:** a thread that reads, writes or waits for a process counts as running, as something outside can wake it
* **Constants:** starting a process while compiling must be an error, as for tasks. The compiler runs code to work out constants, and opening a file must not run a program
* **The compiler:** needs internal additions. The one new syntax is `declare var`, for a C library's variables
  * Reading C's `environ`, which is built as `declare var` (`_NSGetEnviron` on macOS needs none)
  * For `std.binary`: `std.refl.check_class_invariants` (done)
  * For isolated tasks: [the entries and checks](#compiler-work)

## Blocking and Cancelling

Introduce the descriptor wait early, before `run` relies on cancellation. A child can start descendants that keep a pipe open even after the child is killed. Killing it alone is therefore not sufficient to wake a task blocked reading the pipe, and detaching that task can retain a thread indefinitely.

The wait uses `poll` on Linux and macOS. Each waiting thread watches only a few descriptors, so `epoll` and `kqueue` would gain nothing, and `io_uring` is often not allowed, as in Docker by default. The wait is internal, so a shared event loop can replace it if sockets need one.

* An internal wait for descriptor readiness takes a deadline and a token. The thread polls the data descriptor together with a pipe made for the wait, when it has to wait (notified by `__WakeAll`), and the pool is told that it is blocked. Check cancellation before and after registering/waiting to avoid a lost wake-up. Use an absolute monotonic deadline and retry interrupted waits as appropriate
* Parent-side pipe endpoints are nonblocking; perform the actual I/O after readiness, handling partial transfers and retrying would-block. Do not make the child's standard streams nonblocking accidentally. The public interface remains synchronous-looking. Sockets and cancellable standard input can use the same internal facility later
* `run` writes the input and reads both outputs in one `poll` loop in the calling thread, with the child's exit and the wake descriptor. It needs no tasks or channel. On cancellation or collection failure it closes its ends, ends the owned child or pipeline and reaps it. Cleanup must work when the caller's token is already cancelled
* Without a time limit, `run` may still wait for a descendant holding a pipe end open. That is the defined EOF behaviour, not an internal deadlock
* Waiting for a process uses a descriptor that the same `poll` watches: `pidfd_open` on Linux (5.3) and a `kqueue` with `EVFILT_PROC` on macOS. Handle the case where the child exits before registration. It only says that the process has exited; the owner obtains the status and reaps it. Cancelling a wait loses neither
* Detached children are collected by a runtime reaper, made when the first is detached, which polls their descriptors
* A blocking call tells the pool, so that other tasks still run. A process or descriptor wait can be woken externally and does not imply a task deadlock
* Destroying a running pipeline ends all its owned stages and reaps them, even if some have already finished

Destroying a `Task` cancels it, which wakes its reads and writes. So a task that uses a child's pipe needs no care about the order in which it and the `Child` are destroyed.

## Steps

1. The internal cancellable descriptor wait on `poll`, nonblocking pipe I/O primitives and descriptor inheritance fixes. Test blocking, cancellation, partial transfers and time limits, including lost wake-ups
2. `Command`, `ExitStatus`, `Child`, process launching, waiting, reaping and detaching
3. `PipeReader`, `PipeWriter`, `open_pipe` and collected-output `run`
4. `Pipeline` and its running owner
5. [Passing pipes to a child](#passing-pipes-to-a-child)
6. [`std.binary`](#binary-serialization), which can be developed independently of processes; eventually give it a plan of its own because its construction and validation rules also apply to other serializers
7. [Typed messages](#typed-messages), with bounded framing and failure tests
8. The guide, `doc/processes.md`, and examples
9. Later: [isolated tasks](#isolated-tasks). Test crashes, hard cancellation, failed decoding, the descriptors the child has, and error-type validation

### Tests Across the Steps

* Large simultaneous stdin, stdout and stderr transfers; partial reads/writes; early stdin closure; empty input; invalid UTF-8
* A child that exits before polling, waiting or registering a notification; repeated waits; concurrent exit/cancellation; detach and reaping; cleanup after launch failure
* Cancellation when a descendant holds a pipe open; cancellation and timeout of a pipe without a process; no leaked tasks, descriptors or zombies
* Descriptor mappings including 0–2 initially closed, sparse inherited descriptors, remapping collisions, close-on-exec, and concurrent spawns; explicit environment, executable lookup and directory changes
* Empty pipelines, failures to start midway, separate stderr and early successful consumers that cause upstream `SIGPIPE`
* Binary round trips, malformed and truncated values, overflow, excessive nesting/allocations, zero-sized collections, customization opt-out, and partial construction/invariant failure
* Typed frame mismatch, truncated headers and payloads, oversized messages and cancellation in the middle of a frame

## Not Now

* Windows (`CreateProcess`). The core interface need not expose POSIX descriptors; numbered inherited pipes, `send( signal )` and direct `fork` are POSIX-specific and would need platform-specific handling or be unavailable
* A cancellable, unbuffered standard input of this process, which the [language server](lsp-plan.md) also needs for reading exactly N bytes
* Terminals (ptys), process groups and sessions, users, `umask`, limits and priorities. Those that apply to a child would be `Command` members
* Running code in the child between `fork` and `exec`, which is not safe with threads
* Named parameters. Options are `Command` members, so the design does not depend on them
* `foreach line in output.lines( )` through `std.Iterable`
* Named pipes and Unix domain sockets, whose ends could be the same `PipeReader` and `PipeWriter`, and shared memory
* A public general-purpose wait for several things at once: pipes, children, channels and timers

## Decisions and Recommendations

* A failed exit does not throw from `run`. The status is data for the caller; `check( )` and `checked( )` turn it into an error, such as for `std.task.recover`. A reported launch failure does throw (subject to the spawn-error caveat)
* Processes and pipes are both in `std.process`
* Destroying a `Child` ends it: it is asked to terminate, given a short time, then killed
* Descriptor waits and cancellable pipe I/O are part of the first version, on `poll`. This replaces the earlier choice of tasks and killing first
* Binary encoding is member-wise, uses the build's scalar representations, and validates construction and invariants before exposing an object
* `run` uses one `poll` loop rather than tasks
* The collection limit is a member of `Command` and `Pipeline`, with no limit by default
* `check( )` on a pipeline does not count `SIGPIPE` before the last stage
* `wait` cancellation leaves the child owned by its caller; `run` cancellation ends the processes it owns
* These are design recommendations; the detailed readiness API remains open
