# Error Handling

[← Back to README](../readme.md)

## Contents

- [Errors](#errors)
  - [Rules](#rules)
  - [ErrorType](#errortype)
  - [FileSystemError](#filesystemerror)
  - [Stack Traces](#stack-traces)
  - [Implementation](#implementation)

---

## Errors
A function that cannot do what it was asked throws an error, and a `try` around the call catches it:
```basic
class ParseError
	var line = 0

	function ParseError( at as Int64 )
		line = at
	endfunction

	function message( ) as String
		return std.format( "bad line {}", line )
	endfunction
endclass

function Parse( line as Int64 ) as Int64
	if line = 2 then
		throw ParseError( line )
	endif
	if line = 3 then
		throw "unexpected end"
	endif
	return line * 10
endfunction

' Has nothing about errors.  They pass through it
function Load( line as Int64 ) as Int64
	return Parse( line ) + 1
endfunction

function Main( ) as Int32
	for line = 1 to 4
		try
			std.io.println( "{}", Load( line ) )
		catch( e as ParseError )
			std.io.println( "caught {}", e.message( ) )
		catch( e )
			std.io.println( "something else, a String: {}", e is String )
		finally
			std.io.println( "done with {}", line )
		endtry
	next
	return 0
endfunction
```
This prints
```
11
done with 1
caught bad line 2
done with 2
something else, a String: true
done with 3
```
When an error is thrown, in order:
1. The value is made, and put where the `catch` will find it
2. Each function it leaves destroys its variables, the last made first, and returns to its caller
3. In the function with the `try`, the variables of the `try` are destroyed, and the first `catch` for the error's type runs.  With none, the error goes on
4. The `finally` runs, after the `catch`, or before the error goes on

### Rules
* Errors are communicated via exceptions that are thrown via `throw value`.  Any type can be thrown
* The error is caught via `try`...BLOCK...`catch{( error_variable {as Type} )}`...`finally`...BLOCK...`endtry`
  * There can be multiple `catch` clauses; the first whose type matches the thrown value handles it, so a `catch` for a type before a `catch` for anything handles that type
  * A `catch` without a type, or with `as std.Any`, catches anything and must be the last. The error variable then has the type `Any`, which holds the error with its type.  `Any` can only be used as the type of a `catch` error variable
  * An `Any` can be thrown again, tested with `e is Type`, or be the value of a `switch` whose `case`s are types (see [Flow Control](language.md#flow-control)).  Nothing else can be done with it, such as giving it to a variable or a function
  * Throwing an `Any`, e.g. `throw e`, is the same as throwing the original value with its original type
* `throw` with no value inside a `catch` rethrows the caught value
* The error propagates up the stack until it is caught.  Destructors are run as it leaves each scope
* An error that escapes `Main` prints the name of its type, and the result of its `message()` function if it has one, to standard error, e.g. `Error: std.fs.FileSystemError: Cannot open notes.txt: No such file or directory`. A [stack trace](#stack-traces) follows if the type has one. The program exits with code 1, after the destructors have run
* A `finally` runs however its `try` is left: at its end, by an error, or by `return`, `break` or `continue`.  The objects of the `try` are destroyed before it runs.  It cannot itself throw, `return`, or `break` or `continue` out of it, as it also runs while an error leaves
* What runs while an error leaves, or what the compiler calls on its own, cannot throw: destructors and copy constructors.  An error in them must be caught inside them.  So far the same goes for default constructors and the values of member variables, which arrays and classes use to make objects
* A constructor that throws has not made its object: its destructor does not run, but its member variables are destroyed
* A thrown value is an ordinary value.  A small one is put, when it is thrown, in the frame furthest up the stack that it can reach (see [Where an error is put](#where-an-error-is-put)).  A [large one](#large-errors) is kept on the heap.  Throwing a `mutable` parameter throws a copy
* Bugs and precondition violations, such as an out of range index, `pop()` on an empty array, or running out of memory, are not exceptions.  They stop the program where they happen, with a trap instruction, so no `catch`, `finally` or destructor runs.  What it was and where is printed to standard error first, e.g. `orders.bas:4: Int32 overflow in Total`:
  * One about a range has the numbers, e.g. `orders.bas:7: index 10 out of range for size 3 in Main`.  In a compile error, when it is reached while working out a constant, it does not
  * One in the library, such as `value( )` of an `Optional` with nothing, names the line of the program that called the library: `orders.bas:9: no value in Optional( of Int64 ).value`
  * `precondition_violation( message )` stops the program for a bug that a program finds itself, with a `String` that says what is wrong, e.g. `precondition_violation( std.format( "{} is more than {}", n, limit ) )`.  The message can be left out.  When it is reached while working out a constant, it is a compile error with the message
  * `std.assert( cond )` and `std.assert( cond, message )` check a `Boolean` condition in debug builds (`-O0` by default, or `--check-std-post`) and stop the program with an `assert failure` precondition violation if it is `false`.  In non-debug builds, neither `cond` nor `message` is evaluated.  `std.ensure( cond )` and `std.ensure( cond, message )` have the same signature, always check `cond`, and report an `ensure failure` precondition violation if it is `false`
  * One in a destructor, a copy constructor or what the compiler makes, such as the copy of an array when there is no memory, may only say what it was
  * It needs neither `-g` nor `-O0`.  `--no-trap-messages` leaves the messages, and the program's file names, out of the program
* A `return` in a `try` works out its value before the `finally` runs, so changing a variable there does not change what is returned
* A function does not say what it throws.  The compiler works it out, and one whose `catch`es are for everything that can reach them cannot throw
* An error passes through a lambda or any other callable, as through a function.  One that leaves a task is thrown where the task is [waited for](tasks.md#tasks)

### ErrorType

`std.ErrorType` is a class in the prelude for simple errors. It is not special to the language

```basic
class std.ErrorType
	var code = -1 as Int32
	private var text = ""

	function std.ErrorType( )
	endfunction

	function std.ErrorType( message as String, code as Int32 )
		self.code = code
		text = message
	endfunction

	function std.ErrorType( message as String )
		text = message
	endfunction

	function std.ErrorType( code as Int32 )
		self.code = code
	endfunction

	function message( ) as String
		return text
	endfunction
endclass
```

### FileSystemError

The prelude's file functions throw `std.fs.FileSystemError`. It is not an `std.ErrorType`, so a `catch` for that does not catch it.

| Member          | What it is                                                                                                                                                                                                                                                                                          |
|-----------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kind`          | A `std.fs.FileSystemErrorKind`, the same on every system, such as `not_found`, `permission_denied` or `no_space`.  `io_error` is any failure that has no kind of its own                                                                                                                            |
| `operation`     | A `std.fs.FileSystemOperation`: `open`, `close`, `read`, `write`, `map`, `remove`, `parse` (a [path](stdlib.md#paths)), `seek`, `resize`, `sync`, `get_info`, `list`, `create`, `rename`, `replace`, `current_directory`, `set_current_directory`, `link`, `read_link`, `resolve`, `copy` or `move` |
| `source`        | The path as text to show, which need not be the exact path.  `standard output` or `standard error` for those                                                                                                                                                                                        |
| `destination`   | Empty.  It is for operations with two paths                                                                                                                                                                                                                                                         |
| `native_code`   | The system's number for the failure                                                                                                                                                                                                                                                                 |
| `native_domain` | What `native_code` is a number of: `errno`, `win32` or `ntstatus`                                                                                                                                                                                                                                   |
| `message( )`    | What failed and why                                                                                                                                                                                                                                                                                 |

```basic
function Main( ) as Int32
	try
		std.io.println( std.io.read_text( "settings.txt" ) )
	catch( e as std.fs.FileSystemError )
		if e.kind <> std.fs.FileSystemErrorKind.not_found then
			throw
		endif
		std.io.println( "no settings" )
	endtry
	return 0
endfunction
```

### Stack Traces
An error type chooses to have a stack trace, by having a `std.StackTrace` as a member variable.  `std.TracedError` is one that does:

```basic
function Load( path as String ) as Int64
	throw std.TracedError( "Cannot load " + path )
endfunction

function Main( ) as Int32
	return Load( "orders.txt" ) as Int32
endfunction
```
Nothing catches the error, so it prints
```
Error: std.TracedError: Cannot load orders.txt
  orders.bas:2 in Load
  orders.bas:6 in Main
```

| Name | Description |
|------|-------------|
| `std.refl.stack_trace( calls )` | An empty trace, which keeps up to `calls` places, 128 when it is left out |
| `trace as String` | A line for each place, as above |
| `trace.size( )`, `trace.is_empty( )` | How many places it has |
| `std.TracedError( message, code, calls )` | An error with `message( )`, `code` and `stack_trace( )`, its trace as a `String`.  `code` is -1 and `calls` 128 when they are left out |

* The trace is filled in as the error returns: the place of the `throw`, and then that of each call it leaves.  In a `catch` it goes from the `throw` to the call in that `try`, and has nothing of what called the function with the `catch`.  Throwing the same error again goes on with its trace
* A class of your own has one with `var trace = std.refl.stack_trace( )`.  A `std.StackTrace` that is not made with `std.refl.stack_trace` stays empty.  An uncaught error prints the result of its `stack_trace( ) as String`, when it has that function, after its `message( )`
* `calls` can be a `const` of the program, such as `std.TracedError( "Cannot load", 2, trace_calls )`, to choose for all of it.  With 0 there is no trace, and with 1 only the place of the `throw`
* It has the program's own functions, however the program is optimized, and needs no `-g`.  The library's are left out.  That of an error that leaves a [task](tasks.md#tasks) goes on where the task is waited for
* Only errors with a trace pay for one. Each call that the error leaves adds a place, a pointer to a constant. A function that can pass on such an error also keeps the error's address during the call, which is about a nanosecond for each call even when nothing fails, and its code is larger, so LLVM may not inline a small one that it otherwise would. Errors without a trace, such as `std.ErrorType`, cost the same as if there were no traces

### Implementation
Errors are returned, as results are.  Nothing unwinds the stack, and there are no tables that say how to.

The compiler sees the whole program, so it knows the types that each function can throw.  One that can throw differs from others in two ways:
* It returns a flag, whether it failed, next to its result
* It has a hidden last parameter, a pointer to the error slot, which is where it puts an error

`Load` above becomes this LLVM IR, a little shortened:
```llvm
define internal { i64, i1 } @"Load(Int64)"(i64 %line, ptr noalias %error) {
  %0 = call { i64, i1 } @"Parse(Int64)"(i64 %line, ptr %error)
  %1 = extractvalue { i64, i1 } %0, 0
  %failed = extractvalue { i64, i1 } %0, 1
  br i1 %failed, label %failed3, label %ok

failed3:                          ; destroys its variables, if it has any
  ret { i64, i1 } { i64 poison, i1 true }

ok:
  %2 = add i64 %1, 1
  ...                             ; returns { %2, false }
}
```
* **The flag** is the only thing a caller looks at.  It is an `i1`, usually in a register next to the result, so a call that does not throw reads and writes no memory for errors.  A function without a result, or whose result is an object, which is returned through a pointer, returns just the flag
* When the flag is set the result means nothing.  The caller destroys its variables, then goes to its `catch`, or returns with its own flag set
* **The error slot** holds the error and a number for its type, its tag.  It is only as big as the largest error that can be put in it, so a large type that is thrown in one part of a program does not make frames larger in others
* The slot is only written by a `throw`, and only read where an error is caught.  It is not cleared, so it can still have an error that was caught before.  The flag says whether there is one, not the tag
* The functions between the `throw` and the `catch` pass the pointer on.  They never move or look at the error
* A `catch` compares the tag with its type's, and moves the error out of the slot into its variable.  An `Any` is a copy of the whole slot, with the tag, which is what `is` and `switch` test
* The branch on the flag is marked as unlikely, so the code for errors is out of the way of the rest
* A `catch` for a type that nothing in its `try` throws makes no code

#### Where an error is put
**An error is put at the furthest place it can reach, when it is thrown**, so it is not copied on the way there.  The slot is in the frame of the last `try` that it can get to, or in `main` for one that can escape `Main`.

* A `try` that nothing can leave has a slot of its own: its `catch`es are for everything that can reach them, and none of them throws its error out of the `try` again
* Any other `try` uses the slot outside it, its function's or that of an enclosing `try`.  An error that it does not catch is already where it is going, and one that it rethrows goes back there
* A slot has to hold everything that is put in it, including errors that a `try` using it catches. A function that catches a 240 byte error, and lets an `std.ErrorType` leave, is given a slot with room for 240 bytes, and so is every function whose own slot is passed on to it
* A `catch` for a class moves the error out of the slot into its variable.  A large error is not moved: the `catch` takes its block

#### Large errors
An error of more than 256 bytes, or one that needs more than 16 byte alignment, is not kept in a slot.  The `throw` allocates a block on the heap for it, and the slot holds the address of the block.  So no slot has more than 256 bytes for an error.

* The value is made in the block, so it is not on the stack on the way there
* A `catch` for a class takes the block: the error is not copied, and `throw` with no value hands the same block on.  The block is freed with the `catch`
* A large value that is not of a class, such as a wide SIMD vector, is copied into the `catch`'s variable, so throwing it again allocates again
* When there is no memory for the block, the program stops and says what it was for, e.g. `orders.bas:4: out of memory allocating Huge (1024 bytes) in Parse`

Only throwing allocates.  Code that does not fail never does.

What it costs:
* A function that cannot throw has no flag, no hidden parameter and no checks.  A program that never throws has none of this
* A call that can throw has one test and branch after it, whether or not it does
* Throwing costs about what returning does, for each function the error leaves, plus an allocation for a large error.  A C++ exception costs nothing until it is thrown, then a microsecond or more, so errors here can be used for what happens often
* The state of a [task](tasks.md#tasks) is kept after its function has returned, so its tag is what says whether it failed.  A C function has no flag to return, so a function given to C cannot throw
