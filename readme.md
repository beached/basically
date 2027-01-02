# Basically

Basically is a statically typed, compiled language designed for **ease of development without giving up native performance**. It keeps the clean, readable feel of BASIC—one statement per line, no curly braces or semicolons, and standalone native executables—while delivering whole-program LLVM optimization, value semantics, deterministic lifetimes, SIMD, and direct C interoperability.

## Quick Start

```basic
function Main( ) as Int32
	std.io.println( "Hello, World!" )
	return 0
endfunction
```

Compile and run a standalone native executable (no VM or runtime to install):

```bash
basically hello.bas
./hello
```

Compile with optimizations, debug info, or as a C-callable shared library:

```bash
basically -O2 -g hello.bas
basically --shared --emit-header math.bas
```

See [Compiling and Installing](doc/compiling.md) for all compiler flags, debugger support, [building from source](doc/compiling.md#building-from-source) (CMake 4.4+, a C++26 compiler, LLVM — developed with LLVM 22 — and `cc`), and installation details.

## Why Basically?

### Familiar and approachable (especially if you know BASIC)

* **Reads like BASIC** — Line-oriented statements, lower case keywords (`if`/`then`/`endif`, `for`/`to`/`next`, `while`/`wend`, `function`/`endfunction`), and `' ` or `rem` comments, with no line numbers, `GOTO`, or global variables.
* **Simple to start, batteries included** — Type inference with `var`, UTF-8 `String`s, dynamic arrays, `HashMap`/`HashSet`, `Optional`, `std.time`/`std.calendar`/`std.time_zone`, compile-time checked `std.format` and `$"..."` string interpolation, and file/memory-mapped I/O out of the box.
* **Grows with you** — Write straightforward scripts and tools using just `var`, functions, and arrays, and reach for generics, concurrency, SIMD, or C FFI only when you need them.

### Fast and safe without the ceremony (if you're coming from C++ or Rust)
* **No UB in safe code** — No uninitialized reads, no dangling references, bounds-checked arrays, no implicit narrowing or sign changes, exhaustive `enum` `switch`es, and defined integer overflow (traps at `-O0` / `-ftrapv`, wraps at `-O1+` / `-fwrapv`, plus explicit `add_checked`/`add_wrapped`/`add_saturated`/`try_add`).
* **Memory safety without `'a` lifetime annotations or GC** — Every object is a value with deterministic destructors (RAII), automatic last-use moves and copy elision (no `std::move` or `T&&` overload sets), and non-escaping `mutable` parameters and `View`/`MutableView` borrows.
* **Uncolored compile-time evaluation & static reflection** — Run ordinary functions at compile time without marking everything `constexpr`, embed files directly into read-only data (`std.compile.read_file`), and inspect types and annotations via built-in reflection.
* **Native LLVM performance & C/C++ interop** — Whole-program optimization across your code and the standard library (`-O2`/`-O3`, `-march=native`), fixed stack arrays with `align(N)`, portable SIMD vectors, inline assembly, LLVM intrinsics, lock-free `std.task` concurrency with compile-time `sendable` checks, direct `declare ... lib` FFI, and `--emit-header` for C/C++ consumers.

## Examples

### Everyday BASIC, Modernized

Clean, readable code with value classes, `foreach`, `pre` contracts, and compile-time checked formatting—no header files or manual memory management:

```basic
class Item
	var name as String
	var price as Float64

	function Item( name as String, price as Float64 )
		pre( price >= 0.0 )
		self.name = name
		self.price = price
	endfunction
endclass

function Main( ) as Int32
	var cart = { Item( "Coffee", 4.50 ), Item( "Muffin", 3.25 ) }
	var total = 0.0
	foreach item in cart
		std.io.println( $"{item.name:<10} ${item.price:.2}" )
		total = total + item.price
	next
	std.io.println( $"Total:     ${total:.2}" )
	return 0
endfunction
```

### Compile-Time Evaluation & Generics

Ordinary functions run at compile time for `const` values and fixed array sizes, and type parameters (`T as Type const`) let you write generic functions with static reflection:

```basic
function Fib( n as Int64 ) as Int64
	if n < 2 then
		return n
	endif
	return Fib( n - 1 ) + Fib( n - 2 )
endfunction

const fib = Fib( 30 )                   ' 832040, computed at compile time

function Read( T as Type const, text as String ) as T
	var value as T
	if not std.numeric.from_chars( text, value ).ok( ) then
		throw std.ErrorType( "Not a " + std.refl.typename( T ), 1 )
	endif
	return value
endfunction

function Main( ) as Int32
	var n = Read( Int32, "42" )
	std.io.println( "fib(30) = {}, parsed {} ({})", fib, n, std.refl.typename( n ) )
	return 0
endfunction
```

### Structured Concurrency

Tasks share no mutable state (values are copied or moved in, and sendability is checked at compile time), and unawaited tasks are automatically cancelled and joined when their scope ends:

```basic
import std.task

function Length( path as String ) as Int64
	return std.io.read_text( path ).size( )
endfunction

function Main( args as String[] ) as Int32
	var lengths as std.Task( of Int64 )[]
	for i = 1 to args.size( )
		var path = args[i]
		lengths.append( std.task.run( || Length( path ) ) )
	next
	while lengths.size( ) > 0
		std.io.println( std.task.wait( lengths.pop( ) ) )
	wend
	return 0
endfunction
```

### Portable SIMD & Parallel Data Processing

Write readable vector and multi-core code without intrinsics boilerplate, manual threads, or locks. `std.simd` lowers to native SSE/AVX/AVX-512/NEON instructions, and `std.task.parallel_for_chunks` splits an array into zero-copy `MutableView`s across CPU cores:

```basic
import std.task

alias simd = std.simd

function Main( ) as Int32
	' Portable SIMD: discount every lane over 3.0 in a single vector operation
	var prices = { 1.0, 2.5, 4.0, 8.0 } as Float32[]
	var v = simd.Float32x4( prices, 0 )
	var discounted = simd.select( v > 3.0, v * 0.5, v )
	std.io.println( "discounted: {} (total: {:.2})", discounted, simd.sum( discounted ) )

	' Parallel array work: skip zero-init when overwriting, then fill chunks across threads
	var data = Float64[1000000]
	std.optimization.will_write_promise( data, 0, data.size( ) )
	std.task.parallel_for_chunks( data, 65536, function( start, chunk )
		for i = 0 to chunk.size( )
			chunk[i] = ( start + i ) as Float64 * 0.5
		next
	endfunction )
	std.io.println( "data[100] = {}", data[100] )
	return 0
endfunction
```

For a full benchmark combining `simd.Float64x8`, fused multiply-add (`alg_mul` / `alg_add`), and `parallel_for_chunks`, see [examples/mandelbrot_tasks_fma.bas](examples/mandelbrot_tasks_fma.bas).

### Exporting to C

Export C-compatible structs and functions directly to a shared or static library with an auto-generated C/C++ header (`basically --shared --emit-header math.bas`):

```basic
namespace math
	export class Vec2 layout c
		var x as Float64
		var y as Float64
	endclass

	export function add_vec2 alias "vec2_add" ( a as Vec2 byvalue, b as Vec2 byvalue ) as Vec2
		var result as Vec2
		result.x = a.x + b.x
		result.y = a.y + b.y
		return result
	endfunction
endnamespace
```

More complete programs (including parallel SIMD/FMA Mandelbrot renderers) live in [examples/](examples/).

## Documentation

### Language Guide
* **[Language Basics](doc/language.md)** — [Lexical rules](doc/language.md#a-new-take-on-basic), [Program entry (`Main`)](doc/language.md#program-entry), [Statements](doc/language.md#statements), [Constants](doc/language.md#constants), [Enums](doc/language.md#enums), [Loops](doc/language.md#loops), [Flow control](doc/language.md#flow-control), [Comments](doc/language.md#comments), and [Value and lifetime model](doc/language.md#value-and-lifetime-model)
* **[Fundamental Types](doc/types.md)** — [Numeric types](doc/types.md#numeric-types), [Conversions](doc/types.md#conversions), [Arithmetic](doc/types.md#arithmetic), [Other types](doc/types.md#other-types), [Values as bits](doc/types.md#values-as-bits), [Vectors (SIMD)](doc/types.md#vectors), and [Literals](doc/types.md#literals)
* **[Arrays, Slices, and Views](doc/arrays.md)** — [Arrays](doc/arrays.md#arrays), [Multidimensional arrays](doc/arrays.md#multidimensional-arrays), [Array methods](doc/arrays.md#array-methods), [Slices](doc/arrays.md#slices), [Views](doc/arrays.md#views), and [Fixed arrays](doc/arrays.md#fixed-arrays)
* **[Functions, Operators, and Callables](doc/functions-and-operators.md)** — [Functions](doc/functions-and-operators.md#functions), [Operators & precedence](doc/functions-and-operators.md#operators), [Parameters, contracts & packs](doc/functions-and-operators.md#parameters), [Indexing](doc/functions-and-operators.md#indexing), [Callable objects](doc/functions-and-operators.md#callable-objects), [Lambdas](doc/functions-and-operators.md#lambdas), and [std.Function](doc/functions-and-operators.md#stdfunction)
* **[Classes, Namespaces, and Libraries](doc/classes-and-modules.md)** — [Classes](doc/classes-and-modules.md#classes), [Identifier aliases](doc/classes-and-modules.md#identifier-aliases), [Namespaces](doc/classes-and-modules.md#namespaces), and [Libraries & Standard Library](doc/classes-and-modules.md#libraries)
* **[Compile-Time Evaluation, Generics, and Reflection](doc/compile-time-and-generics.md)** — [Compile-time evaluation](doc/compile-time-and-generics.md#compile-time-evaluation), [Embedding files](doc/compile-time-and-generics.md#embedding-files), [Type parameters & `where`](doc/compile-time-and-generics.md#type-parameters), [Generic classes](doc/compile-time-and-generics.md#generic-classes), [Static reflection & annotations](doc/compile-time-and-generics.md#static-reflection), and [Customization points](doc/compile-time-and-generics.md#customization-points)
* **[JSON](doc/json.md)** — [Reading and writing](doc/json.md#reading-and-writing), [Classes](doc/json.md#classes), [Member annotations](doc/json.md#member-annotations), [Variants](doc/json.md#variants), and [Your own mappings](doc/json.md#your-own-mappings)
* **[Error Handling](doc/errors.md)** — [Errors](doc/errors.md#errors), [Rules](doc/errors.md#rules), [`std.ErrorType`](doc/errors.md#errortype), [Stack traces](doc/errors.md#stack-traces), and [Implementation](doc/errors.md#implementation)

### Standard Library & Concurrency
* **[Core and Standard Library](doc/stdlib.md)** — [Prelude & core overview](doc/stdlib.md#core-and-standard-library), [Formatting](doc/stdlib.md#formatting), [Optional values](doc/stdlib.md#optional-values), [Boxes](doc/stdlib.md#boxes), [Bitsets](doc/stdlib.md#bitsets), [Hash maps & sets](doc/stdlib.md#hash-maps), [Number parsing & formatting](doc/stdlib.md#numbers-from-text), and [Files & I/O](doc/stdlib.md#files)
* **[Time, Calendar, and Time Zones](doc/time.md)** — [Units of time & clocks](doc/time.md#time), [Calendar](doc/time.md#calendar), [Date & time patterns](doc/time.md#patterns-for-dates-and-times), and [Time zones](doc/time.md#time-zones)
* **[Tasks and Concurrency](doc/tasks.md)** — [Tasks](doc/tasks.md#tasks), [Sendable classes](doc/tasks.md#sendable-classes), [Cancelling & time limits](doc/tasks.md#cancelling-and-time-limits), [Combining tasks](doc/tasks.md#combining-tasks), and [Parallel array work](doc/tasks.md#working-on-an-array)
* **[Processes and Pipes](doc/processes.md)** — [Running a program](doc/processes.md#running-a-program), [Pipes](doc/processes.md#pipes), [Pipelines](doc/processes.md#pipelines), and [Typed messages](doc/processes.md#typed-messages)
* **[Signals](doc/signals.md)** — [Stopping cleanly](doc/signals.md#stopping-cleanly), [Waiting for signals](doc/signals.md#waiting-for-signals), and [The signals](doc/signals.md#the-signals)

### Systems, FFI & Tooling
* **[Unsafe, Intrinsics, and Foreign Function Interface](doc/ffi-and-unsafe.md)** — [`unsafe`](doc/ffi-and-unsafe.md#unsafe), [Intrinsics & LLVM intrinsics](doc/ffi-and-unsafe.md#intrinsics), [FFI (`declare ... lib`)](doc/ffi-and-unsafe.md#foreign-function-interface), [Unions](doc/ffi-and-unsafe.md#unions), [Raw memory & pointers](doc/ffi-and-unsafe.md#raw-memory-and-views), [C strings](doc/ffi-and-unsafe.md#strings), [System calls](doc/ffi-and-unsafe.md#system-calls), [Inline assembly](doc/ffi-and-unsafe.md#assembly), and [Exporting to C](doc/ffi-and-unsafe.md#exporting-to-c)
* **[Compiling and Installing](doc/compiling.md)** — [Compiler CLI options, diagnostics & debugging](doc/compiling.md#compiling), [Building from source](doc/compiling.md#building-from-source), and [Installing](doc/compiling.md#installing)
* **[Packaging Guide](packaging.md)** — Building redistributable, relocatable packages with CMake and CPack
