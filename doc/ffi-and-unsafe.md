# Unsafe, Intrinsics, and Foreign Function Interface

[← Back to README](../readme.md)

## Contents

- [unsafe](#unsafe)
- [Writing unsafe code](#writing-unsafe-code)
  - [What needs an unsafe function](#what-needs-an-unsafe-function)
  - [The promise](#the-promise)
  - [Lambdas](#lambdas)
  - [Tasks](#tasks)
- [Intrinsics](#intrinsics)
  - [LLVM intrinsics](#llvm-intrinsics)
- [Foreign Function Interface](#foreign-function-interface)
  - [Unions](#unions)
  - [Raw Memory and Views](#raw-memory-and-views)
  - [C Function Pointers](#c-function-pointers)
  - [Pointers](#pointers)
  - [Strings](#strings)
  - [System Calls](#system-calls)
  - [Assembly](#assembly)
  - [Reflection and FFI](#reflection-and-ffi)
  - [Exporting to C](#exporting-to-c)
  - [Later](#later)

---

## unsafe
* A function marked `unsafe` may use unsafe operations: raw memory, foreign (`lib`) calls, and values of unsafe types such as `Handle`
* An `unsafe` function guarantees that its parameters cannot be wrong without an error.  Whatever arguments it is given, it either works correctly, throws, or terminates the program as a precondition violation.  It is therefore safe to call from any code
* Unsafe operations can only be used inside `unsafe` functions.  A function with a parameter or result of an unsafe type can only be called from an `unsafe` function, as its arguments cannot be checked
* `unsafe` is available to any code, not just the prelude, so that uses not yet thought of are possible.  It marks the places where the lifetime guarantees are the programmer's responsibility
* A class that holds a value of an unsafe type, such as a `Handle`, must keep it from safe code by making that member `private`
* A generic function's instance for a `Handle` is `unsafe`, as only code that can use a `Handle` can call it

## Writing unsafe code
`unsafe` does not turn checking off.  It lets a function use what the compiler cannot check, and makes the function answer for it.  The aim is to keep that small: a few `unsafe` functions, usually the methods of one class, that the rest of a program can use without care.

### What needs an unsafe function
| Operation                                                                                          | See                                                       |
|----------------------------------------------------------------------------------------------------|-----------------------------------------------------------|
| Calling a `lib` function                                                                           | [Foreign Function Interface](#foreign-function-interface) |
| Using a `Handle`, or calling a function with a parameter or result of an unsafe type               | [unsafe](#unsafe)                                         |
| Reading a member of a union, or anything else with one except assigning to a member                | [Unions](#unions)                                         |
| `std.sys.store`, `std.copy_to_handle`, `std.copy_from_handle`, `std.sys.handle_of` and `handle_to` | [Raw Memory and Views](#raw-memory-and-views)             |
| Making a view with `std.sys.view`, `mutable_view` or `readonly_view`.  Reading one does not        | [Raw Memory and Views](#raw-memory-and-views)             |
| `std.sys.syscall`, and `std.sys.address( values )`                                                 | [System Calls](#system-calls)                             |
| `asm`                                                                                              | [Assembly](#assembly)                                     |
| Calling an LLVM intrinsic                                                                          | [LLVM intrinsics](#llvm-intrinsics)                       |

### The promise
Safe code can call an `unsafe function` with any arguments at any time, so it must not be possible to break memory safety by doing so.  Each way it could go wrong has to end in correct work, a `throw`, or a precondition violation.  Writing `unsafe` on a function is saying that you have checked this.

```basic
declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Handle
declare function free lib "c" ( memory as Handle )

' Zeroed bytes in C's memory
class Buffer
	private var memory as Handle
	private var count = 0

	unsafe function Buffer( count as Int64 )
		pre( count >= 0, "a Buffer of {} bytes", count )
		' At least one byte, so that null only means that there is no memory
		var bytes = count
		if bytes = 0 then
			bytes = 1
		endif
		memory = calloc( bytes as UInt64, 1 )
		if std.is_null( memory ) then
			throw std.ErrorType( "Out of memory" )
		endif
		self.count = count
	endfunction

	unsafe function ~Buffer( )
		free( memory )
	endfunction

	function size( ) as Int64
		return count
	endfunction

	unsafe function set( index as Int64, value as Byte )
		pre( index >= 0 and index < count, "index {} of {} bytes", index, count )
		std.sys.store( std.sys.offset( memory, index ), value )
	endfunction

	' work is given an array that refers to the bytes
	unsafe function read( of F )( work as F )
		work( std.sys.view( Byte, memory, count ) )
	endfunction
endclass

function Main( ) as Int32
	var buffer = Buffer( 4 )
	buffer.set( 1, ( 7 as UInt8 ) as Byte )
	buffer.read( function( bytes ) std.io.println( "{} {}", bytes.size( ), bytes[1] as UInt8 ) )     ' 4 7
	return 0
endfunction
```

`Buffer` shows what to check:

* **Arguments:** `pre` stops the program on a size or index that would reach outside the memory. Check before computing an offset, and remember that a product such as `count * 8` can overflow
* **What C gives back:** a `Handle` can be null, and error codes have to be looked at.  Turn a failure into a `throw`
* **Keeping the `Handle`:** it is `private`, so no other code can free it, keep it or use it after the object is gone
* **One owner:** the destructor frees the memory once.  A class with a `Handle` cannot be copied, only moved, so there is no second object to free it again.  To allow copies, write a copy constructor that copies or counts what the `Handle` refers to
* **State between calls:** every method must be safe after any sequence of the others, including after one that threw. An [`invariant`](functions-and-operators.md#class-invariants) can check what has to hold
* **Lifetimes:** nothing checks how long memory lives.  Hand out elements through a view in a callback, as `read` does, and not as a `Handle`.  A method that can move or free the memory makes earlier addresses wrong

### Lambdas
A lambda is a function of its own.  One inside an `unsafe function` is not unsafe: write `unsafe function( ... )` for a lambda that uses unsafe operations.  The short form `|parameters| expression` cannot be unsafe.

```basic
unsafe function Release( handle as Handle )
	var release = unsafe function( )
		free( handle )
	endfunction
	release( )
endfunction
```

### Tasks
Tasks share nothing, so a class that can only be moved, such as `Buffer`, can be moved into one without more work: only one thread has it at a time.  A class with a copy constructor is not sent to another thread unless it says `unsafe sendable`, which promises that the copies can be used on several threads at once.  See [Sendable Classes](tasks.md#sendable-classes).

A C library can have rules of its own, such as a handle that only the thread that made it can use.  The compiler does not know them.

## Intrinsics
* Primitive operations are bound in the prelude via `declare function name intrinsic "intrinsic_name" ( parameters ) {as Type}`.  `intrinsic` says where the body comes from, like `lib`; it is not a restriction
* An untyped parameter of an intrinsic is generic, as in a `function`
* Intrinsics with no preconditions, such as arithmetic and conversions, can be called from any code.  Intrinsics that can break the lifetime guarantees, such as raw memory, are unsafe operations
* The compiler rejects unknown intrinsic names and signatures that do not match.  The compiler's own intrinsic names are tied to it and are not stable, so only the prelude and standard library (or code compiled with `--allow-reserved`) can declare them; user code uses the prelude's wrappers
* Names starting with `__` are reserved for the prelude, and user code cannot use them.  The prelude's Unicode support uses them for utf8proc's functions, e.g. `__utf8proc_iterate`, so that `String` can be written before FFI exists, as FFI itself needs strings.  They take and give arrays and are bounds checked, so they are safe

### LLVM intrinsics
A program can declare LLVM's intrinsics, whose names start with `llvm.`: target independent ones such as `llvm.ctpop`, and a CPU's own instructions such as `llvm.x86.avx2.permd`.  See [LLVM's list](https://llvm.org/docs/LangRef.html#intrinsic-functions) and the `Intrinsics*.td` files of each target

* Calling one is an unsafe operation, so it can only be done in an `unsafe` function.  Some read or write memory through a pointer, and a CPU's instruction stops a program run on a CPU without it.  Wrap one in an `unsafe` function to call it from safe code
* The parameters and result are numbers, `Boolean`s, vectors and `Handle`s, which are pointers.  Parameters cannot be `mutable`
* LLVM checks the name and signature, and a mismatch is a compile error showing LLVM's types, e.g. `<8 x i32> (<8 x i32>, <8 x i32>)` for 8 lanes of `Int32`
* An overloaded intrinsic, which exists for many types, takes its types from the declaration: `llvm.ctpop` with a `UInt64` is `llvm.ctpop.i64`.  The name can also be written with LLVM's suffix, which must then match
* The call is made where it is used, not through a function, as some arguments must be constants that LLVM uses when compiling, such as the flag of `llvm.ctlz`.  An argument that is not a constant there is a compile error
* An intrinsic of another CPU, such as an x86 one when compiling for AArch64, is a compile error unless the code calling it is not compiled, e.g. a branch of an `if` on a constant that is not taken
* `std.target.has( "avx2" )` is a constant: whether the CPU being compiled for has a feature, which by default is this machine's CPU (see [Compiling](compiling.md#compiling)).  The name is LLVM's, as for `-mattr`.  A feature of another target's CPUs, such as `"neon"` when compiling for x86, is `false`, and a name no CPU has is a compile error.  An instruction the CPU being compiled for does not have cannot be compiled, and LLVM's reason is the error

```basic
alias simd = std.simd

declare function PopCount intrinsic "llvm.ctpop" ( value as UInt64 ) as UInt64
declare function Permute intrinsic "llvm.x86.avx2.permd" ( values as simd.Int32x8, order as simd.Int32x8 ) as simd.Int32x8

unsafe function Bits( value as UInt64 ) as UInt64
	return PopCount( value )
endfunction

unsafe function Reversed( values as simd.Int32x8 ) as simd.Int32x8
	if std.target.has( "avx2" ) then
		return Permute( values, simd.Int32x8( 7, 6, 5, 4, 3, 2, 1, 0 ) )
	endif
	return simd.shuffle( values, 7, 6, 5, 4, 3, 2, 1, 0 )
endfunction

function Main( ) as Int32
	std.io.println( Bits( &HFF ) )                                                      ' 8
	std.io.println( Reversed( simd.Int32x8( 0, 1, 2, 3, 4, 5, 6, 7 ) ) )              ' (7, 6, 5, 4, 3, 2, 1, 0)
	return 0
endfunction
```

## Foreign Function Interface
* Only the C calling convention is supported.  C++ is reached via `extern "C"` wrappers
* Foreign functions are declared with `declare function name lib "library" {alias "c_name"} ( parameters ) {as Type}`.  The library is linked at build time
* A C library's global variable is declared with `declare var name lib "library" {alias "c_name"} as Type`, such as `declare var optind lib "c" as Int32`. It is a number, `Boolean` or `Handle`, and can only be read: each use reads its value then, in an `unsafe` function. A constant cannot use it
* Foreign code is opaque, so a declaration states what the compiler would otherwise work out:
  * Numeric types up to 64 bits, `Boolean`, `Char8`, `Byte`, and read-only `enum`s are passed by value.  A `CodePoint` cannot be passed or returned, as foreign code could give a number that is not one; use `UInt32`.  Read-only arrays of `enum`s are also allowed
  * Arrays and classes are passed as a read-only pointer. Text is passed as a `std.CString` (see [Strings](#strings))
  * `mutable` passes a pointer the foreign code may write through
  * Foreign code must not keep a pointer after the call returns.  The compiler cannot check this
  * A parameter can have a value for calls that leave it out, `name as Type = value`, as a function's can
* Foreign code must not throw or unwind into Basically code, e.g. with a C++ exception or `longjmp`.  Basically errors do not unwind, so every function is `nounwind`, and a foreign exception that reaches Basically code stops the program, as `noexcept` does in C++.  Functions keep unwind tables, for debuggers, profilers and stack traces
* Foreign functions never throw into Basically.  Error codes are turned into `throw` by a wrapper written in Basically.  A C++ exception or crash crossing back is a bug and terminates the program
* Calling a foreign function is an unsafe operation, so it can only be done inside an `unsafe` function (see [unsafe](#unsafe))
* `Handle` is an unsafe, opaque pointer type for foreign objects, such as `sqlite3*` or `FILE*`: a `void*` in C. It can only be stored, passed, and tested with `std.is_null( h )`. A `var` of it starts as null. A `mutable Handle` parameter is a `void**`, for C functions that give a handle through a parameter
  * Using a `Handle` in any way outside an `unsafe` function is a compile error
  * Wrap it in a `private` member of a class whose `unsafe` methods and destructor use and release it.  The class can then only be moved, so the handle is released once
* Arrays are passed as a pointer to the first element; the length is passed as a separate parameter.  A fixed array is passed as a pointer to its first element too, and C cannot give one as a result.  `values as Int32[] length count` names the parameter that has it, which the compiler then fills in, so callers do not pass it.  It must be an integer that the number of elements fits in.  After a call with a `mutable` `Char8[]`, the 0 that follows its units is put back, as foreign code may have written over it
* A `layout c` class cannot have an `invariant`, as C code can write its members where nothing checks them
* A class can only be passed to foreign code when it is declared `layout c`.  Its member variables are then in declaration order, with the padding and alignment of the platform's C compiler
  * Its member variables can only be numeric types up to 64 bits, `Boolean` (a C `bool`), `Char8`, `Byte`, `Handle`, other `layout c` classes, and fixed arrays of them, which are C arrays: `var name as Char8[const 65]` is C's `char name[65]`.  A `String` or an array whose size can change has no C equivalent.  A pointer in a C struct is a `Handle`
  * It can still have member functions, constructors and a destructor.  The layout is only its memory
  * It is passed as a pointer to it: a read-only parameter is a `const T *` and a `mutable` one a `T *`.  An array of them is a pointer to the first of contiguous structs
  * `byvalue` after a read-only parameter's type passes the struct itself, as C's `struct T value` does.  A `lib` function whose result is one gives it by value.  The compiler follows the target's C rules for which registers, or memory, hold it.  They are done for x86-64, other than Windows, and AArch64; on other targets it is a compile error

```basic
class TimeVal layout c
  var seconds as Int64
  var microseconds as Int64
endclass

declare function gettimeofday lib "c" ( time as TimeVal mutable, zone as Handle ) as Int32

class DivResult layout c
  var quotient as Int32
  var remainder as Int32
endclass

declare function div lib "c" ( numerator as Int32, denominator as Int32 ) as DivResult

class Complex layout c
  var real as Float64
  var imaginary as Float64
endclass

declare function cabs lib "m" ( z as Complex byvalue ) as Float64
```

### Unions
`class Name layout union` puts all of a class's member variables at the same place, as a C `union` does.  It is as large as its largest one:
```basic
class Number layout union
	var real as Float32
	var bytes as Byte[const 4]
endclass

unsafe function LastByte( value as Float32 ) as Byte
	var number as Number
	number.real = value
	return number.bytes[3]
endfunction
```

* Assigning to a member is safe.  Anything else is an unsafe operation, as nothing says which member the memory was last used as.  A class that has a union, and knows which it is, can give a program safe functions
* The members can be numeric types up to 64 bits, `Boolean`, `Char8`, `Byte`, `Handle`, `layout c` and `layout union` classes with no destructor or copy constructor, in them or in what they hold, and fixed arrays of them.  They cannot be given values: a union starts as all zeros
* A union with a `Handle` cannot be copied, as with any class that has one. A union cannot be empty, cannot have an `invariant`, and cannot be a constant that is worked out while compiling
* It can be used wherever a `layout c` class can, including as a member of one.  One that has a `Float` cannot be passed or given by value yet

### Raw Memory and Views
A class can keep its elements in memory of its own, and let a program read them as an array without copying them:
```basic
declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Handle
declare function free lib "c" ( memory as Handle )

class Samples
	private var elements as Handle
	private var count = 0

	unsafe function Samples( )
		elements = calloc( 100, 8 )
	endfunction

	unsafe function ~Samples( )
		free( elements )
	endfunction

	unsafe function append( value as Float64 )
		if count = 100 then
			throw std.ErrorType( "There is no more room" )
		endif
		std.sys.store( std.sys.offset( elements, count * 8 ), value )
		count = count + 1
	endfunction

	' work is given an array that refers to the elements
	unsafe function read( of F )( work as F )
		work( std.sys.view( Float64, elements, count ) )
	endfunction
endclass

function Main( ) as Int32
	var samples as Samples
	samples.append( 1.5 )
	samples.append( 2.5 )
	samples.read( function( values ) std.io.println( "{} {}", values.size( ), values[1] ) )     ' 2 2.5
	return 0
endfunction
```

* `std.sys.view( T, from, count )` is an array of the `count` `T`s that are at the `Handle` `from`, and `std.sys.view( values, count )` of the first `count` elements of an array or fixed array.  `count` is checked against the size of an array, but nothing checks a `Handle`.  The memory need not be aligned for `T` to read a number with `[]` or to copy the view.  Everywhere else it must be, and the program stops when it is not
* Its elements are not copied when it is an argument of a read-only parameter, the group of a `foreach`, or what a member function or `[]` is used on.  Everywhere else it is copied, e.g. `var kept = std.sys.view( values, 3 )`, a `return` or a member, and so is what is kept of a parameter that was given one.  So a view never outlives the statement it is in
* It can only be read.  Changing it, or a `foreach` element of it, is a compile error
* Making one is an unsafe operation, as the memory must stay as it is while the view is used. Reading one is not, so a class can give a program safe functions such as `read`. A lambda that `read` is given cannot change the object, which includes calling a member function that uses `std.sys.store` or `std.copy_to_handle` on memory of a `Handle` in it, or gives the `Handle` to a C function with no result, such as `free`, also through a variable or another object that was given the `Handle`, or a function that returns it. C functions with a result are taken to only read it. In a `foreach`, that means that the loop must not change the size of an array it has a view of
* `std.sys.store( to, value )` writes a numeric value up to 64 bits, `Boolean`, `Char8`, `Byte`, `Handle`, numeric SIMD vector, or `layout c` object to memory, which need not be aligned, and `std.copy_to_handle( values, to )` the elements of an array of them, which can overlap.  `std.sys.mutable_view( T, from, count )` and `std.sys.readonly_view( T, from, count )` create a non-escaping `MutableView( of T[] )` or `View( of T[] )` over `count` aligned `T`s at `from` (trapping if `count < 0`, or if `count > 0` and `from` is null or misaligned for `T`).  `std.sys.offset( h, bytes )` is the memory some bytes after `h`, or before it when negative.  `std.sys.handle_of( values )` is where the elements of an array or fixed array are, such as a fixed array in the object, until the array moves, changes size or ends. It is for reading: `std.sys.handle_to( values )` is for writing, takes a `mutable`, and counts as changing the array and the object it is in. Storing, copying, creating handle views, and `handle_of`/`handle_to` are unsafe operations

### C Function Pointers
* `cfunction( parameters ) {as Type}` as a parameter's type is a C function pointer, e.g. C's `int (*compare)( void const *, void const * )`.  Its parameters and result can be numeric types up to 64 bits, `Boolean`, `Byte`, `Char8` and `Handle`; its result can also be an `enum`
* The argument is a callable that holds nothing: a function's name, a lambda that captures nothing, or an object of a class with no member variables and an `operator ()`.  The compiler writes a C function for it that calls it, and C is given a pointer to that.  The pointer is valid for as long as the program runs
* A lambda that captures variables, or an object with member variables, is a compile error, as a C function pointer cannot carry them
* A callable that can throw is a compile error, as an error cannot pass through C's functions: it must catch its own errors
* The C function is `unsafe`, as calling C is

```basic
declare function qsort lib "c" ( values as Int32[] mutable, count as UInt64, size as UInt64, compare as cfunction( a as Handle, b as Handle ) as Int32 )

unsafe function At( h as Handle ) as Int32
	var value = Int32[1]
	std.copy_from_handle( h, 1, value )
	return value[0]
endfunction

unsafe function Main( ) as Int32
	var values = { 5, 3, 8, 1, 2 } as Int32[]
	qsort( values, values.size( ) as UInt64, 4, function( a, b ) At( a ) - At( b ) )
	std.io.println( "{} {}", values[0], values[4] )     ' 1 8
	return 0
endfunction
```

### Pointers
A C pointer is never kept as a pointer on the Basically side.  What it points to is copied in or out during the call, so no Basically value refers to C memory, and foreign code must not keep a pointer it was given:

| C side                                    | Declaration                                                                       |
|-------------------------------------------|-----------------------------------------------------------------------------------|
| `int *out`, C writes one value            | `out as Int32 mutable`                                                            |
| `const int *values, size_t count`         | `values as Int32[] length count, count as UInt64`, and callers pass only `values` |
| `int *buffer`, C fills it                 | `buffer as Int32[] mutable`, sized first, e.g. with `resize`                      |
| `int *` returned, with a count            | `as Int32[] length count {free function}`                                         |
| `struct timeval *`, C fills it            | `time as TimeVal mutable`, with a `layout c` class                                |
| Anything else, e.g. a pointer in a struct | `as Handle`, then `std.copy_from_handle` in an `unsafe` function                  |

* An array result names the integer parameter that has its number of elements after the call, usually a `mutable` one that C sets.  The elements are copied into a new array.  With `free function`, the C pointer is then given to `function`, a `lib` function that takes one `Handle`, unless it is null.  A negative count, or a null pointer with elements, is a precondition violation
* The elements of an array result, and of `std.copy_from_handle`, can be numeric types up to 64 bits, `Boolean`, `Char8`, `Byte`, `Handle` or `layout c` classes. Classes copied from C memory are made without running a constructor
* `std.copy_from_handle( source as Handle, count as Int64, into as T[] mutable )` replaces the elements of `into` with `count` elements copied from `source`. Nothing checks that `source` has that many, which is why it takes a `Handle`

```basic
declare function get_values lib "x" ( count as UInt64 mutable ) as Int32[] length count free free
declare function free lib "c" ( memory as Handle )
```

### Strings
On the Basically side the value is always a `String`.  The declaration describes the C side and the compiler converts:

| C side                               | Behaviour                                                                                                                                                                                      |
|--------------------------------------|------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `std.CString` parameter              | A pointer to the `String`'s own UTF-8 units is passed, which are always followed by a 0.  Nothing is copied.  Text that holds a U+0000 would end early in C, so it is a precondition violation |
| `std.CString` return                 | Copied into a `String` immediately, so borrowed returns, such as `sqlite3_errmsg`, are safe.  A null pointer is no text                                                                        |
| `std.CString free function` return   | Copied into a `String`, then `function` is called to free the C copy, unless it is null                                                                                                        |
| `std.CString length param`           | Pointer and length; the compiler fills in the length parameter, which callers do not pass                                                                                                      |
| `std.CString mutable capacity param` | New units of the capacity, all 0, for C to write into.  The text ends at the first 0, or at the capacity, and replaces the `String`                                                            |

* Text from C that is not valid UTF-8 has U+FFFD, the replacement character, in place of each unit that is not part of valid UTF-8, as command line parameters do
* `wchar_t` text, UTF-16 on Windows and UTF-32 elsewhere, is planned as conversion functions between a `String` and a `UInt16[]` or `UInt32[]`, rather than a type in declarations

```basic
declare function sqlite3_open lib "sqlite3" ( filename as std.CString, db as Handle mutable ) as Int32
declare function sqlite3_errmsg lib "sqlite3" ( db as Handle ) as std.CString
declare function sqlite3_free lib "sqlite3" ( text as Handle )
declare function sqlite3_expanded_sql lib "sqlite3" ( stmt as Handle ) as std.CString free sqlite3_free
declare function gethostname lib "c" ( name as std.CString mutable capacity size, size as UInt64 ) as Int32
declare function write lib "c" ( fd as Int32, text as std.CString length count, count as UInt64 ) as Int64
```

```basic
declare function puts lib "c" ( text as std.CString ) as Int32

unsafe function PutLine( text as String )
  puts( text )
endfunction
```

* The compiler links an executable with the libraries a program uses (see [Compiling](compiling.md#compiling)).  Its IR and object files also name them, in LLVM's `llvm.dependent-libraries`, which `lld` links by itself.  Other linkers need them on the command line

### System Calls
* `std.sys.syscall( number, a1, …, a6 )` calls the operating system directly, without C.  The arguments a system call does not take can be left out.  It gives what the system call gives: on Linux, a negative errno for an error
* System call numbers differ by operating system and CPU.  Linux on x86-64, AArch64 and RISC-V 64 has it.  On other targets a program that uses it does not compile; one that does not is unaffected
* Calling it is an unsafe operation, as is `std.sys.address( values )`, which gives the address of an array's elements as an `Int64`, for a system call to read or write.  The array owns its elements first, so that they can be written to.  The address is valid until the array changes size or ends
* `std.sys.address( h )` gives the address a `Handle` holds, and `std.sys.to_handle( address )` a `Handle` holding an address, such as memory from `mmap`
```basic
unsafe function Main( ) as Int32
  var text = "Hello from the kernel\n".code_units( )
  ' write( 1, text, size ), which is system call 1 on x86-64 Linux
  std.sys.syscall( 1, 1, std.sys.address( text ), text.size( ) )
  return 0
endfunction
```

### Assembly
* `asm "template" {outputs( variable = "constraint", ... )} {inputs( "constraint" = expression, ... )} {clobbers( "name", ... )}` runs assembly in place
* It is an unsafe operation, so it can only be used in an `unsafe` function.  The compiler always treats it as having effects, and as reading and writing any memory
* The template is LLVM's: `$0`, `$1` and so on are the operands, outputs first, and `$$` is a `$`.  `\n` and `\t` separate instructions.  x86 uses AT&T syntax
* The constraints are LLVM's, as for clang: `"=r"` an output in any register, `"r"` an input in one, `"={eax}"` a named register, `"=&r"` an output written before the inputs are read, and `"0"` an input in the register of output 0.  Clobbers name registers the assembly changes, and `"cc"` the flags
* Operands are numeric types up to 64 bits, `Boolean`, `Char8`, `Byte` and `Handle`.  Outputs are variables.  A `Boolean` is a byte to the assembly
* The assembly differs by target, so each target's goes in its own branch of an `if` on `std.target.arch`.  Only the branch taken is compiled, even without optimizing, so the others do not need to assemble for the target
```basic
unsafe function Ticks( ) as UInt64
  if std.target.arch = "x86_64" then
    var low = 0 as UInt32
    var high = 0 as UInt32
    asm "rdtsc" outputs( low = "={eax}", high = "={edx}" )
    return ( high as UInt64 << 32 ) | low as UInt64
  elseif std.target.arch = "aarch64" then
    var ticks = 0 as UInt64
    asm "mrs $0, cntvct_el0" outputs( ticks = "=r" )
    return ticks
  endif
  return 0
endfunction
```

### Reflection and FFI

* `layout c` and `layout union` classes written in Basically work with reflection queries (`members`, `member_functions`, `member_count`, `annotations`, `sizeof`, `alignof`, etc.).  `std.refl.is_class( T )` is `true` for `layout c` and normal classes and `false` for `layout union`; `std.refl.is_union( T )` is `true` for `layout union`
* Planned: reading C headers directly via clang to generate `declare`s and matching `layout c` classes, and generating conversions between Basically classes and C structs from their members

### Exporting to C
A library can export functions and C-compatible types with the system C calling convention, so C, C++ and other languages can call into Basically:

```basic
namespace math
	export class Vec2 layout c
		var x as Float64
		var y as Float64
	endclass

	export function add( a as Int32, b as Int32 ) as Int32
		return a + b
	endfunction

	export function add_vec2 alias "vec2_add" ( a as Vec2 byvalue, b as Vec2 byvalue ) as Vec2
		var result as Vec2
		result.x = a.x + b.x
		result.y = a.y + b.y
		return result
	endfunction
endnamespace
```

* Compile to a shared library and generate a C/C++ header with `basically --shared --emit-header math.bas`, which writes `libmath.so` (or `.dylib` / `.dll`) and `math.h`, or `--static` for `libmath.a`.  `--emit-header=path.h` chooses the header path (`-` for standard output)
* By default, the exported C symbol is the qualified name with `.` replaced by `_` (e.g. `math.add` becomes `math_add`).  `alias "c_name"` sets a custom C symbol name.  Two exported functions with the same C symbol name are a compile error
* `export` applies to non-generic top-level `function`s (with optional `noinline` and `unsafe`), `layout c` / `layout union` `class`es, `enum`s, and scalar `const`s (numbers up to 64 bits, `Boolean`, `Char8`, `Byte`, `enum`).  It cannot be combined with `private` or `macro`
* Parameter and return types mirror `declare function ... lib`: numeric types up to 64 bits, `Boolean`, `Char8`, `Byte`, `Handle`, `enum`s (up to 64 bits, validated on entry), `layout c` / `layout union` classes (`const T *` by default, `T *` with `mutable`, or `T` by value with `byvalue`; returned by value), fixed arrays (`const T *` / `T *`), and `mutable` scalars (`T *`).  Non-`Handle` pointer parameters are checked for null on entry
* `std.CStringView` parameters map to `const char *` in C (zero-copy; `NULL` becomes a null view where `std.is_null( )` is `true` and `size( )` is `0`, so functions that forbid `NULL` can write `pre( not s.is_null( ) )`).  `View( of T[] )` and `MutableView( of T[] )` of C-compatible elements map to `(const T *name, int64_t name_count)` and `(T *name, int64_t name_count)` (zero-copy; negative counts and null pointers with positive counts trap on entry)
* `std.CString` (owned, non-null, NUL-terminated `Byte` sequence with no interior `0` bytes) and `std.CStringView` (non-escaping, nullable view of NUL-terminated `Byte`s) are available in the prelude for general use (`size( )`, `is_empty( )`, `std.is_null( )` on `std.CStringView`, `v[i]` as `Byte`, `foreach`, `as_bytes( )`, `try_to_string( )`, `to_string_lossy( )`, and `.c_string_view( )` on `String` and `std.CString`)
* Exported functions cannot `throw`: errors must be caught inside the function.  `pre` contracts run at the C entry point and print a diagnostic and abort if violated
* Only exported functions have external visibility; all other functions remain internal and unused code is stripped

### Later
* C callbacks that carry state: a lambda that captures variables as a C function pointer, through a thunk made when the program runs, or through a `void *` user data parameter
* `cfunction` parameters on `export function`
* Loading shared libraries at runtime
