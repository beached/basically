# Compile-Time Evaluation, Generics, and Reflection

[← Back to README](../readme.md)

## Contents

- [Compile-Time Evaluation](#compile-time-evaluation)
  - [When](#when)
  - [Embedding Files](#embedding-files)
  - [Type Parameters](#type-parameters)
  - [Where](#where)
  - [Generic Classes](#generic-classes)
  - [Types Worked Out From Arguments](#types-worked-out-from-arguments)
- [Static Reflection](#static-reflection)
  - [Annotations](#annotations)
- [Customization Points](#customization-points)
  - [Required and Default Members](#required-and-default-members)
  - [`where` on a Point's Function](#where-on-a-points-function)
  - [Which Block Is Used](#which-block-is-used)
  - [Alternative Blocks](#alternative-blocks)
  - [Member Lines and Annotations](#member-lines-and-annotations)

---

## Compile-Time Evaluation
A constant whose value is not a literal is worked out while compiling, by running the code it calls.  Any function can run, recursive or not, with the same rules as when the program runs:
```basic
function Fib( n as Int64 ) as Int64
	if n < 2 then
		return n
	endif
	return Fib( n - 1 ) + Fib( n - 2 )
endfunction

const fib = Fib( 30 )            ' 832040, with no call left when the program runs

class Board
	var cells as Int64[const fib % 7]   ' a fixed array of 6
endclass
```
* A constant can use other constants and call functions, but not variables or parameters
* Its value can be a number, `Boolean`, `Char8`, `Byte`, `CodePoint`, `enum`, `String`, a captureless lambda, an array of them, or an object of a class made of them, including its `private` members.  A `Handle`, an `Any`, a vector, a lambda with captures, a `layout union` class, and a class with a destructor or copy constructor cannot be a constant
  * An array of numbers, `Boolean`s, `Char8`s or `Byte`s is a fixed array in read-only data, as an array literal constant is.  An array of `String`s or objects is made where it is used
  * An object is made from the values its members had, without running a constructor.  Each use is its own copy
* It works out like a literal: an `if` on it is decided when compiling, and it can be a fixed array's size
* What cannot be done while compiling is a compile error that says what and where: writing to standard output or a file, reading, a `lib` function, a system call, `asm`, and an error nothing catches.  A constant cannot depend on where or when the program is compiled, so this includes the time, time zones and leap seconds: `std.time_zone`'s zones, `std.time.leap_seconds( )`, and conversions to and from `UtcClock`, `TaiClock` and `GpsClock`
* A precondition violation while compiling is a compile error, with its check and line, e.g. `it reached a precondition violation (index.range) in Pick at line 5`.  So `const bad = 10 / 0` does not compile
* `std.compile_error( message )` makes its message a compile error when it runs while compiling.  When the program runs it is a precondition violation
* Working out one constant can take at most 10 seconds; `--const-eval-limit=seconds` changes that
* How: the program checked so far is compiled for the compiler's own machine, and run with LLVM's JIT in a separate process, so a crash or an endless loop cannot stop the compiler.  Constants that nothing needs while checking are worked out together, at the end of checking, in one run

`name as Type const` is a parameter that is a constant when the caller has one.  A call whose argument for it is a constant, or can be worked out while compiling, calls a version of the function made for that value, where the parameter is a `const`.  Other calls share the function itself.  `std.refl.can_evaluate( name )` tells which version this is, and the branch an `if` on it does not take is not checked:
```basic
function Scale( factor as Int64 const, value as Int64 ) as Int64
	if std.refl.can_evaluate( factor ) then
		const doubled = factor * 2     ' worked out while compiling
		return value * doubled
	endif
	return value * factor * 2
endfunction

function Main( args as String[] ) as Int32
	var n = args.size( )
	std.io.println( Scale( 5, 3 ) )        ' 30, from the version for 5
	std.io.println( Scale( n, 3 ) )        ' the shared version, for a variable n
	return 0
endfunction
```
* `const` parameters must have a type, and cannot be `mutable` or a pack.  Member functions, constructors and `operator ()` can have them too.  Other operators always use the shared version
* `std.refl.evaluate( expression )` works out an expression's value while compiling, where it is used; it is an error when it cannot be.  `std.refl.can_evaluate( expression )` is `true` when it can: it uses no variables, and does nothing that cannot be done while compiling. A precondition violation or `std.compile_error` in it is still a compile error
* This is how `std.format`, `std.io.print` and `std.io.println`, and a `File`'s `print` and `println`, check a constant format: the prelude parses it while compiling, checks it against the arguments' types, and the program uses the parsed format without parsing it again

### When
`when condition then` ... `endwhen` is decided while compiling.  Only the statements or members of the branch taken are part of the program, and it makes no scope, so what it declares is used after `endwhen`:
```basic
class Buffer( of T, N as Int64 const )
	when N <= 4 then
		var items as T[const N]
	else
		var items as T[]
	endwhen
endclass

function Describe( value ) as String
	when std.refl.is_class( std.refl.typeof( value ) ) then
		var kind = "class"
	elsewhen std.refl.typeof( value ) is Int64 then
		var kind = "int"
	else
		var kind = "other"
	endwhen
	return kind
endfunction
```
* The condition is any `Boolean` that can be worked out while compiling.  It can use constants, types, `std.target`, `std.refl` and calls of functions, but not variables
* The other branches have to parse, but their names and types are not checked
* It can be in a function, a lambda or a `class`.  It cannot be at the top level or in a `namespace` yet, or in a `variant` or `enum`
* In a generic function or class it is decided for each set of types and numbers it is made for
* In a `class` it can hold `var`s, `function`s and `operator`s, but not yet `const`s, `alias`es or an `invariant`. Members keep their places among the others, which matters for `layout c`
* A condition in a class cannot need the class's own members, such as with `std.refl.sizeof`
* A class that is not generic and is used by a signature or a `const` before functions can be run cannot call one in its conditions
* Statements after a `return`, `break` or `continue` that a `when` put there are checked, and then left out
* `when` is only a keyword at the start of a line that ends with `then`, so it can also be a name

### Embedding Files
`std.compile.read_file( T, path )` reads a file while compiling and places its bytes directly in read-only data, returning a value of type `T` without parsing array elements:
```basic
const logo  = std.compile.read_file( Byte[], "assets/logo.png" )
const text  = std.compile.read_file( String, "messages/welcome.txt" )
const units = std.compile.read_file( Char8[], "shaders/vert.glsl" )
const table = std.compile.read_file( Int64[], "tables/lut.bin", std.Endian.little )
```
* Works in both `const` and `var` declarations and in any expression, borrowing read-only data just like string and constant array literals (copy-on-write on mutation)
* Supported types: `String`, `Char8[]`, `Byte[]`, and 1-D arrays of integers (`Int8[]`..`Int128[]`, `UInt8[]`..`UInt128[]`) and floats (`Float32[]`, `Float64[]`)
* `String` and `Char8[]` are validated as UTF-8 while compiling; use `Byte[]` for arbitrary binary data.  `Char8[]` includes the hidden trailing 0 byte
* Multi-byte numeric arrays require a third `std.Endian` argument (`std.Endian.little`, `std.Endian.big`, or `std.Endian.native`) and a file size that is a multiple of the element size; bytes are converted to the target's byte order at compile time
* `path` must be a compile-time `String` constant.  Relative paths are searched beside the source file first, then in each directory given with `--embed-dir`.  Absolute paths are allowed unless `--embed-no-absolute` is passed

### Type Parameters
`T as Type const` is a parameter that is a type.  The function is made for each type it is called with, and `T` stands for that type in the later parameters, the result and the body, as an `alias` does:
```basic
function Read( T as Type const, text as String ) as T
	var value as T
	if not std.numeric.from_chars( text, value ).ok( ) then
		throw std.ErrorType( "Not a " + std.refl.typename( T ), 1 )
	endif
	return value
endfunction

function Main( ) as Int32
	var n = Read( Int32, "42" )
	std.io.println( "{} {}", n, std.refl.typename( n ) )     ' 42 Int32
	return 0
endfunction
```
* The argument is any type: `Int32`, `String[]`, `Int32[const 4]`, an `alias` or `std.refl.typeof( x )`.  Unlike other `const` parameters, it is always known when compiling, so there is no shared version
* It must be `const`, and cannot be `mutable`, a pack, or have a default value.  Functions, member functions, constructors, lambdas and `operator ()` can have them; other operators and `declare` cannot
* `Type` cannot be the name of a class
* A function that takes only types and returns a `Boolean` is a predicate, a question about types.  When types alone decide its answer, through `std.refl` queries, `is`, `not`, `and`, `or`, `if` and other predicates, an `if` on a call of it is decided when compiling too, and the branch not taken is not checked.  Otherwise it runs like any other function
```basic
function IsOrdered( T as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction
```

### Where
`where condition` at the end of a function's declaration says what has to be true of a call's types for the function to be chosen.  The condition is any `Boolean` that can be worked out while compiling, usually a predicate:
```basic
function IsOrdered( T as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction

function Largest( T as Type const, a as T, b as T ) as T where IsOrdered( T )
	if a < b then
		return b
	endif
	return a
endfunction

function Describe( value ) as String
	return "something"
endfunction

function Describe( value ) as String where IsOrdered( std.refl.typeof( value ) )
	return "something with an order"
endfunction

function Main( ) as Int32
	std.io.println( Largest( Int64, 3, 7 ) )     ' 7
	std.io.println( Describe( 1.5 ) )            ' something with an order
	std.io.println( Describe( { 1, 2 } ) )       ' something
	return 0
endfunction
```

* A function whose condition is `false` is not one the call can choose. When no function is left, it is a compile error that says which part of the condition is false, and why when that is a `std.refl.is_valid`
* When two functions match the arguments equally well, one with a `where` is chosen over one without.  Two with a `where` are ambiguous, however their conditions are related; add `and not` to one of them
* Functions, member functions, constructors and operators can have one.  `Main`, destructors, copy constructors, constructors that take no arguments, `operator as`, `operator []`, `operator []=`, lambdas and `declare` cannot
* The condition can use the parameters only in `std.refl.typeof`, `std.refl.is_valid` and `is`, as they have no values yet
* It is about the call only.  What the function's body needs beyond it is an error in the body, as in any generic function
* A condition that depends on itself, such as one that asks whether the function can be called with the same types, is a compile error, even in `std.refl.is_valid`
* A function without type parameters or untyped parameters whose condition is `false`, e.g. `where std.target.os = "linux"` on another system, is not checked
* A signature can need something of a type without a `where`.  When a parameter's type or the result's uses `T.Name`, such as `function Zero( T as Type const ) as T.Element`, the function is only one the call can choose when `T` has a `Name`, an [`alias`](classes-and-modules.md#aliases-in-classes) or a type it was given.  When no function is left, the error says what `T` does not have
  * Only that takes the function out.  Anything else wrong in a signature, such as a misspelled type, is an error, and so is a `T.Name` that only the body uses
  * It does not make the function a better match, as a `where` does.  A function without it matches a `T` that has a `Name` equally well, so one of the two needs a `where`
  * It does not apply to `operator as`, `operator []` and `operator []=`, which cannot have a `where` either
* `where` is only a keyword there, so it can also be a name

### Generic Classes
`class Name( of T, U )` declares a class for types that are given when it is used.  `T` and `U` are names for them inside the class:
```basic
class Stack( of T )
	private var items as T[]

	function Push( value as T )
		items.append( value )
	endfunction

	function Pop( ) as T
		return items.pop( )
	endfunction
endclass

alias Words = Stack( of String )

function Main( ) as Int32
	var numbers as Stack( of Int64 )
	numbers.Push( 5 )
	var names = Stack( of String )( )
	var words as Words                     ' the same type as names
	std.io.println( numbers.Pop( ) )       ' 5
	return 0
endfunction
```
* `Stack( of Int64 )` is a type like any other: for variables, parameters, arrays, `is` and `std.refl`.  `Stack( of Int64 )( args )` constructs one and `Stack( of Int64 )[3]` makes an array of them.  The types are always written; they are not worked out from the constructor's arguments
* Each set of types makes its own class, with no conversions between them
* Constructors and the destructor use the name alone, `function Stack( )` and `function ~Stack( )`.  Everywhere else in the class its own type needs its types too, e.g. `var children as Node( of T )[]`
* A member function is only checked when it is used, so a class can have ones that only work for some types.  Errors in one say which types the class was made for, and where that was first used.  A generic class that is never used is only parsed
* `class Sorted( of T ) where IsOrdered( T )` says what has to be true of the types. Unlike a function's, a `false` one is a compile error, except in `std.refl.is_valid`, as there is no other class to choose. Its member functions can have a `where` about `T` as well, and then exist only for the types it is `true` for
* A class can also be given numbers, which are always `Int64`:
  ```basic
  class Matrix( of T, Rows as Int64 const, Columns as Int64 const )
      var items as T[const Rows * Columns]
  endclass

  var m as Matrix( of Float64, 2, 3 )
  ```
  * The number is a constant that the compiler can work out, such as `2 * Count` or a call of a function.  Each number makes its own class, up to 1000 for one generic class.  Nested generic class instantiations are limited to a depth of 16
  * Inside the class `Rows` is a constant.  Where `M` is a name for the type `Matrix( of Float64, 2, 3 )`, `M.Rows` is its number and `M.T` its type
  * For a type parameter `T`, `T.name` is also a `const` or an [`alias`](classes-and-modules.md#aliases-in-classes) that its class has.  An `alias` of the class does not reach its `const`s; use the class's own name
  * A function can work them out from its arguments: `function Cells( of T, R as Int64 const, C as Int64 const )( m as Matrix( of T, R, C ) )`
* A `const` of the class is the same for all of its types, so it cannot use `T`.  It is named without the types: `Stack.Limit`
* The member functions of a class made for a `Handle` are `unsafe`, so they can use it.  Safe code can call the ones that do not take or return a `Handle`
* `of` is only a keyword there, so it can also be a name

### Types Worked Out From Arguments
`function Name( of T, U )( ... )` has types that each call's arguments decide:
```basic
class Pair( of A, B )
	var first as A
	var second as B
endclass

function Total( of T )( values as T[] ) as T
	var total as T
	foreach value in values
		total = total + value
	next
	return total
endfunction

function MakePair( of A, B )( a as A, b as B ) as Pair( of A, B )
	var result as Pair( of A, B )
	result.first = a
	result.second = b
	return result
endfunction

function Main( ) as Int32
	var p = MakePair( "a", 2 )
	std.io.println( Total( { 1.5, 2.0 } ) )         ' 3.5: T is Float64
	std.io.println( std.refl.typename( p ) )        ' Pair( of String, Int64 )
	return 0
endfunction
```
* Each type is found by matching the parameters' types with the arguments', so every one has to be used in a parameter's type.  A type that cannot be, such as one only the result uses, is a [type parameter](#type-parameters) that the call gives: `T as Type const`.  A function can have both
* The types are never written in the call
* Arguments that use the same type have to agree: `Int32` and `Int64` variables for two `T`s are a compile error.  A number's literal takes the type the other arguments give, and `1` and `2.5` alone do not agree, as in `1 + 2.5`
* Functions, member functions, constructors, `operator ()` and operators other than `[]`, `[]=` and `as` can have them, e.g. `operator =( of T )( a as Stack( of T ), b as Stack( of T ) ) as Boolean`.  They can have a `where`
* When several functions match, a parameter declared with the argument's own type is the best match, then one it converts to, then `T[]` or `Stack( of T )`, then `T`, then an untyped parameter

## Static Reflection
* Reflection is done at compile time and has no runtime cost.  [`std.refl.stack_trace`](errors.md#stack-traces) is the exception, as it makes an object.  There is no explicit compile time code; the compiler works out what can be evaluated at compile time
* When type information alone decides an `if` condition, the branch not taken is discarded and is not type checked.  This allows generic code to use members that only some types have.  The condition can mix `is` with run time tests: in a generic function called with an integer `x`, `x is Float64 and x < 0.5` is `false` without checking `x < 0.5`
  * The short circuiting `and` and `or` do not check an operand they never reach.  `and_nss` and `or_nss` evaluate both operands, so both are checked
  * The parts of a condition that type information does not decide still run: in `Count( ) and x is Float64`, `Count( )` is called
* The reflection queries are in `std.refl`.  `alias refl = std.refl` shortens them to `refl.typeof( x )`
* A query about a type takes a type, such as `Int32[]` or `std.refl.typeof( x )`.  `typename` and `has_member` take a value or a type

| Query                                                                               | Description                                                                                                                                                                                                                                                                                                                                                                                                                                                                                |
|-------------------------------------------------------------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `std.refl.typeof( x )`                                                              | The type of `x`, used where a type is written: `var y as std.refl.typeof( x )`, `alias T = std.refl.typeof( x )`, `std.refl.typeof( x )[]` or a `case`.  `x` is not evaluated                                                                                                                                                                                                                                                                                                              |
| `std.refl.typename( x )`                                                            | The name of the type of `x`, as a `String` constant, such as `"Int32[]"` or `"std.simd.Float32x4"`                                                                                                                                                                                                                                                                                                                                                                                         |
| `std.refl.has_member( x, "name" )`                                                  | A `Boolean` constant: `true` if the type of `x` has a member variable or member function called `name`, or is a dynamic array, integer, or integer vector with that method (does not match fixed-array methods)                                                                                                                                                                                                                                                                            |
| `std.refl.members( T )`                                                             | The member variables of a class `T`, in declaration order, for use in `foreach` (`private` members only inside `T`)                                                                                                                                                                                                                                                                                                                                                                        |
| `std.refl.all_members( T )`                                                         | All member variables of a class `T` (including `private` members), in declaration order, for use in `foreach`.  `std.refl.member( value, m )` on an item from `all_members` can read and write `private` members                                                                                                                                                                                                                                                                           |
| `std.refl.member_functions( T )`                                                    | The names of the member functions of a class `T`, each once, for use in `foreach` (`private` functions only inside `T`)                                                                                                                                                                                                                                                                                                                                                                    |
| `std.refl.all_member_functions( T )`                                                | The names of all member functions of a class `T` (including `private` functions), each once, for use in `foreach`                                                                                                                                                                                                                                                                                                                                                                          |
| `std.refl.constructors( T )`                                                        | The constructors a class `T` declares, in declaration order, for use in `foreach` (`private` ones only inside `T`).  `std.refl.all_constructors( T )` has the `private` ones too                                                                                                                                                                                                                                                                                                           |
| `std.refl.overloads( f )`                                                           | Each `function` named `f`, such as `Parse` or `app.Area`, or each member function of an item `m` from `std.refl.member_functions`, or each `operator ()` of a callable type, such as `std.refl.typeof( work )` for a lambda or an object, for use in `foreach`                                                                                                                                                                                                                             |
| `std.refl.parameters( c )`                                                          | The parameters of a function `c` from `std.refl.constructors` or `std.refl.overloads`, in order, for use in `foreach`.  `std.refl.parameter_count( c )` is how many there are                                                                                                                                                                                                                                                                                                              |
| `std.refl.has_result( c )`, `std.refl.result_type( c )`                             | Whether the function `c` has a result, and its type, used where a type is written                                                                                                                                                                                                                                                                                                                                                                                                          |
| `std.refl.has_type( p )`, `std.refl.is_mutable( p )`, `std.refl.has_default( p )`   | `Boolean` constants about a parameter `p`: whether it has a type, which a generic one does not, is `mutable`, and has a default value                                                                                                                                                                                                                                                                                                                                                      |
| `std.refl.member( value, m )`                                                       | In a `foreach` over `std.refl.members` or `std.refl.all_members`, the member of `value` that `m` stands for.  It can be read, assigned to and passed as `mutable`.  When `m` is from `std.refl.member_functions`, `std.refl.member( value, m )( args )` calls that function of `value`                                                                                                                                                                                                     |
| `std.refl.member_count( T )`                                                        | The number of visible member variables of a class or `layout union` `T`, as an `Int64` constant (respecting `private` visibility like `std.refl.members`)                                                                                                                                                                                                                                                                                                                                  |
| `std.refl.all_member_count( T )`                                                    | The total number of member variables of a class or `layout union` `T` (including `private` members), as an `Int64` constant                                                                                                                                                                                                                                                                                                                                                                |
| `std.refl.member_line_count( M )`                                                   | The number of member lines of the block `M`, as an `Int64` constant.  It is 0 for a class that has none                                                                                                                                                                                                                                                                                                                                                                                    |
| `std.refl.enumerators( E )`                                                         | The values of an `enum` `E`, in declaration order, for use in `foreach`.  In each copy, `e.name` is the enumerator's name as a `String` constant, `e.value` is its `E` constant value, and `e.index` is its 0-based `Int64` constant index                                                                                                                                                                                                                                                 |
| `std.refl.underlying_type( E )`                                                     | The underlying integer type of an `enum` `E`, used where a type is written                                                                                                                                                                                                                                                                                                                                                                                                                 |
| `std.refl.annotations( target )`, `std.refl.annotations( target, T )`               | The `@` annotations on a class, enum, reflected member, reflected member function, or reflected enumerator, in declaration order, for use in `foreach`.  With a second type argument `T`, yields only annotations of type `T`                                                                                                                                                                                                                                                              |
| `std.refl.has_annotation( target, T )`                                              | A `Boolean` constant: `true` if `target` has at least one annotation of type `T`.  When `T` is a generic class named without its types, such as `Range`, any class made from it counts                                                                                                                                                                                                                                                                                                     |
| `std.refl.annotation( target, T )`                                                  | The single annotation value of type `T` on `target` (compile error if absent or if more than one exists)                                                                                                                                                                                                                                                                                                                                                                                   |
| `std.refl.elementtype( T )`                                                         | The element type of an array type, used where a type is written                                                                                                                                                                                                                                                                                                                                                                                                                            |
| `std.refl.rank( T )`                                                                | The number of dimensions of an array type, as an `Int64` constant                                                                                                                                                                                                                                                                                                                                                                                                                          |
| `std.refl.extent( T )`, `std.refl.extent( T, dim )`                                 | The compile-time size of dimension `dim` (default `0`) of a fixed array type `T`, as an `Int64` constant                                                                                                                                                                                                                                                                                                                                                                                   |
| `std.refl.is_fixed_array( T )`                                                      | A `Boolean` constant: `true` if `T` is a fixed array type                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| `std.refl.bits( T )`                                                                | How many bits a number, `Boolean`, `Byte`, `Char8`, `CodePoint`, `Handle`, or `enum` type has, as an `Int64` constant                                                                                                                                                                                                                                                                                                                                                                      |
| `std.refl.sizeof( T )`, `std.refl.sizeof( x )`                                      | The target ABI allocation size of `T` (or of `x`'s type) in bytes, as an `Int64` constant                                                                                                                                                                                                                                                                                                                                                                                                  |
| `std.refl.alignof( T )`, `std.refl.alignof( x )`                                    | The guaranteed alignment in bytes as an `Int64`. For a type, this is its target ABI alignment. For a local with `align(N)`, it is the local's declared alignment. A dynamic array type gives its element type's ABI alignment, and a dynamic array value queries its buffer at runtime.                                                                                                                                                                                                    |
| `std.refl.is_class( T )`                                                            | A `Boolean` constant: `true` if `T` is a non-union class                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| `std.refl.is_union( T )`                                                            | A `Boolean` constant: `true` if `T` is a `layout union` class                                                                                                                                                                                                                                                                                                                                                                                                                              |
| `std.refl.has_invariant( T )`                                                       | A `Boolean` constant: `true` if `T` is a class with an `invariant`                                                                                                                                                                                                                                                                                                                                                                                                                         |
| `std.refl.is_enum( T )`                                                             | A `Boolean` constant: `true` if `T` is an `enum`                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| `std.refl.is_variant( T )`                                                          | A `Boolean` constant: `true` if `T` is a [`variant`](language.md#variants), for which `is_class` is `false`                                                                                                                                                                                                                                                                                                                                                                                |
| `std.refl.alternative_count( V )`                                                   | The number of alternatives of a `variant` `V`                                                                                                                                                                                                                                                                                                                                                                                                                                              |
| `std.refl.alternatives( V )`                                                        | The alternatives of a `variant` `V`, in declaration order, for use in `foreach`.  In each copy, `alt.name` and `alt.index` are constants, `std.refl.typeof( alt )` and `std.refl.typename( alt )` are of its payload's type, and `std.refl.annotations( alt )` are its annotations                                                                                                                                                                                                         |
| `std.refl.has_payload( alt )`                                                       | A `Boolean` constant: whether the alternative has a payload.  Guard what needs one with `if std.refl.has_payload( alt ) then`                                                                                                                                                                                                                                                                                                                                                              |
| `std.refl.is_alternative( v, alt )`                                                 | Whether `v` holds that alternative                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| `std.refl.payload( v, alt )`                                                        | The payload, to read or change.  It is a precondition violation when `v` holds another alternative                                                                                                                                                                                                                                                                                                                                                                                         |
| `std.refl.make_alternative( V, alt )`, `std.refl.make_alternative( V, alt, value )` | A `V` holding that alternative                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| `std.refl.is_instantiation_of( T, Generic )`                                        | A `Boolean` constant: `true` if `T` is an instantiation of the generic class `Generic` (e.g. `Optional`, `std.HashMap`)                                                                                                                                                                                                                                                                                                                                                                    |
| `std.refl.is_readonly( x )`                                                         | A `Boolean` constant: `true` if `x` (a variable, member, constant, expression, `Main`'s `args`, or a reflected member `m` from `std.refl.members` / `std.refl.all_members`) is read-only.  `x` is not evaluated                                                                                                                                                                                                                                                                            |
| `std.refl.is_private( m )`                                                          | A `Boolean` constant: `true` if a reflected member `m` (from `std.refl.members` or `std.refl.all_members`) is `private`                                                                                                                                                                                                                                                                                                                                                                    |
| `std.refl.is_copyable( T )`                                                         | A `Boolean` constant: `true` if a `T` can be copied, and not only moved.  `std.refl.is_valid` does not know this, as whether a use is a copy or a move is decided later                                                                                                                                                                                                                                                                                                                    |
| `std.refl.is_sendable( T )`                                                         | A `Boolean` constant: `true` if a `T` can be given to another thread, as nothing it holds can be shared with what stays.  A `Handle` cannot, nor a class with a copy constructor, whose copies can refer to the same thing, nor anything that holds one.  A class that holds a `Handle` and can only be moved is its only owner, so it can.  A class with a copy constructor can say that its copies are safe to use in several threads, see [Sendable Classes](tasks.md#sendable-classes) |
| `std.refl.is_valid( expression )`                                                   | A `Boolean` constant: `true` if the expression checks, including the generic functions it calls, for these types.  It is not evaluated                                                                                                                                                                                                                                                                                                                                                     |
| `std.refl.value( T )`                                                               | Stands for a value of type `T`, without making one, so `T` does not need a constructor that takes no arguments.  It can only be used in what `std.refl.is_valid` or `std.refl.typeof` asks about, e.g. `std.refl.is_valid( std.refl.value( T ).Length( ) )`                                                                                                                                                                                                                                |
| `std.refl.evaluate( expression )`                                                   | The expression's value, worked out while compiling (see [Compile-Time Evaluation](#compile-time-evaluation))                                                                                                                                                                                                                                                                                                                                                                               |
| `std.refl.can_evaluate( expression )`                                               | A `Boolean` constant: `true` if the expression's value can be worked out while compiling                                                                                                                                                                                                                                                                                                                                                                                                   |
| `x is T`                                                                            | `true` if `x` is of type `T`.  `x` can also be a type, such as a `Type` parameter.  When `x` is an `Any`, inside the `if` branch `x` has type `T`                                                                                                                                                                                                                                                                                                                                          |

* `foreach m in std.refl.members( T )` copies its body for each member when compiling, as a `foreach` over a pack does.  In each copy, `m.name` is the member's name, `m.index` is its 0-based `Int64` constant index, `std.refl.typeof( m )` its type and `std.refl.typename( m )` its type's name.  `break` and `continue` work as in any loop.  `std.refl.member_functions` gives `.name` and `.index`
* In a `foreach` over `std.refl.constructors`, `std.refl.overloads` or `std.refl.parameters`, the item has `.name` and `.index`.  `std.refl.typeof( p )` and `std.refl.typename( p )` are a parameter's type, `std.refl.is_readonly( p )` is whether it is `readonly`, and `std.refl.is_private( c )` and `std.refl.annotations( c )` work on a function. A class that declares no constructors has none to loop over
* A name that is both a function and a type gives the function's overloads. The type of a function's name used as a value gives the same. A `std.Function` has one, whose parameters have no names of their own

```basic
foreach c in std.refl.constructors( Shape )
	foreach p in std.refl.parameters( c )
		std.io.println( "{}: {}", p.name, std.refl.typename( p ) )
	next
next
```

* `std.refl.is_valid( a + b )` asks whether an operator, call, conversion or member exists for the types at hand, e.g. `is_valid( x.Length( ) )` or `is_valid( Describe( x ) )`. An error anywhere in checking it, including in the body of a generic function it calls, makes it `false`, and calling that function for real still reports the error
* `typename`, `has_member`, `rank`, `is_class`, `is_valid` and `m.name` are answered when compiling, so an `if` on them, or on a comparison of them with a constant, is decided by types: the branch not taken is not checked
* For a dynamic array value, `alignof` reports the allocation alignment of an owned buffer. An empty array reports the alignment it will use for allocation. A borrowed buffer, such as a slice, reports the element type's ABI alignment.
* Reflection sees classes, their member variables and their member functions.  `members` and `member_functions` give the `private` ones only inside the class itself.  `all_members` and `all_member_functions` give them anywhere, for any class, including those of `std`: asking for them is deliberate, and what they break is on the caller

```basic
alias refl = std.refl

function Describe( value ) as String
	var text = refl.typename( value ) + " {"
	foreach m in refl.members( refl.typeof( value ) )
		text = text + " " + m.name + " = " + refl.member( value, m ) as String
	next
	return text + " }"
endfunction

function Length( value ) as Int64
	if refl.has_member( value, "Length" ) then
		return value.Length( )
	endif
	return 0
endfunction
```

### Annotations
Compile-time metadata can be attached to `class` declarations, class members (`var`, `function`, `operator`), `enum` declarations, and enumerators using `@expression`:
* Every annotation expression is checked and evaluated at compile time using the same rules as `const` (supporting numbers, `Boolean`, `String`, `enum`, arrays, and user-defined `class` values).  Zero-argument tag annotations are written as `@Tag( )` or via a `const` (e.g. `const Hide = HideTag( )`, then `@Hide`)
* Multiple annotations can appear on the same line (`@Rename( "id" ) @AltName( "uid" ) var id = 1`), across lines with `\`, or stacked on preceding lines.  Declaration order is preserved, and the same annotation type may appear multiple times
* Inspect annotations at compile time via `std.refl.annotations( target )`, `std.refl.annotations( target, T )`, `std.refl.has_annotation( target, T )`, and `std.refl.annotation( target, T )`, where `target` is a class, enum, or a loop variable from `std.refl.members`, `std.refl.member_functions`, or `std.refl.enumerators`

```basic
class Rename
	var name as String
	function Rename( name as String )
		self.name = name
	endfunction
endclass

class HideTag
endclass
const Hide = HideTag( )

class User
	@Rename( "user_id" )
	var id = 42
	@Hide
	var secret = "token"
endclass
```

## Customization Points

A library uses a customization point to ask how it should treat a type, and anyone can answer, including for a type they do not own. The answer is written once. Nothing is registered or passed at the call

It is part of the language because a library sees only itself, what it imports and the prelude. Its generic code calls its own `describe( x )`, not a better one that the program has, so overloading cannot do this, and a generic class cannot be specialized

A library declares a generic class as `customizable`, and a `customize` block takes the place of its body for some types

```basic
customizable class Describe( of T )
	function name( ) as String                      ' required: no body

	function text( _ as T ) as String               ' a default: has a body
		return std.format( "a {}", name( ) )
	endfunction
endclass

class Point
	var x = 0
endclass

customize Describe( of Point )
	function name( ) as String
		return "point"
	endfunction
endcustomize

function show( of T )( value as T )
	std.io.println( Describe( of T )( ).text( value ) )      ' show( Point( ) ) prints a point
endfunction
```

* `Describe( of T )` is otherwise an ordinary class. With no block it is the point's own body, so a point with a required member does not exist for that type, and using it is a compile error
* There are no static members, so a library calls a block's function on an object of it
* A block can be empty, and a point can have an empty body. Having a block can mean something by itself, such as opting a type in

### Required and Default Members

| In the point                              | In a block                       |
|-------------------------------------------|----------------------------------|
| A function with no body                   | required                         |
| A function with a body                    | replaces it, or gets the point's |
| A `var`, `const` or `alias` with no value | required                         |
| A `var`, `const` or `alias` with a value  | replaces it, or gets the point's |

```basic
customizable class Codec( of T )
	alias Data                                      ' required: each block names a type
	alias Source = T                                ' default
	const version as Int64                          ' required, with its type
	const limit = 100                               ' default
	private var count = 0                           ' default

	function encode( value as Source ) as Data
endclass

customize Codec( of Point )
	alias Data = String
	const version = 2

	function encode( value as Point ) as String
		return std.format( "{}", value.x )
	endfunction
endcustomize
```

* A block's member with the name of one in the point has to match it: the same kind, the same visibility, the same `readonly`, and for a function the same parameters and result. A block is what the library calls, so it cannot narrow or widen what the point promises, and a different function is an error rather than a second overload
* The exception is an `alias`, which a block can set to any type, as choosing one is what it is for
* A block can have members of its own, such as helpers. A library that looks for optional functions should reject public ones that it does not know, so that a misspelled one is found
* A `macro` follows the rules of a function. Neither can take the place of the other
* A default is a member of each block that takes it, so it calls that block's functions. Its other names are looked for where the point is written, so a block cannot change what a library's own function means to its defaults

### `where` on a Point's Function

A `where` in a point is part of the declaration. A block leaves it out, and it still applies. Writing it again, changing it or narrowing the types is an error

```basic
function is_whole( T as Type const ) as Boolean
	return T is Int64 or T is Int32
endfunction

customizable class Doubler( of T )
	function twice( of U )( v as U ) as U where is_whole( U )
endclass

customize Doubler( of Int32 )
	function twice( of U )( v as U ) as U           ' where is_whole( U ) is added
		return v + v
	endfunction
endcustomize
```

A block can add a `where` to a function that has none in the point. It limits only that block

### Which Block Is Used

* A block belongs to its point and its types. No namespaces are searched, so where it is written does not matter
* There is one block for a point and types, in the program and all the libraries it imports. A second is an error that names both. Nothing overrides another, so that what a type means does not depend on what else was imported
* Only blocks in the program and the libraries it imports exist

A block for many types declares their names, as a generic function does

```basic
class Box( of T )
	var item as T
endclass

customize( of E ) Describe( of Box( of E ) )
	function name( ) as String
		return "box"
	endfunction
endcustomize
```

A block for exact types wins over a generic one. Two generic blocks that both match, with no exact one, is an error. A generic block can have a `where`, and is checked where it is used

### Alternative Blocks

A block named with `as` is used only where it is asked for. It has the point's defaults and what it says, and nothing from the unnamed block

```basic
customize Describe( of Point ) as Terse
	function name( ) as String
		return "pt"
	endfunction
endcustomize

function name_of( M as Type const ) as String
	return M( ).name( )
endfunction

std.io.println( name_of( Terse ) )      ' pt
```

A generic block cannot be named yet

### Member Lines and Annotations

A **member line**, `member x`, names the member `x` of the point's first type and carries annotations. It declares no variable and adds no storage; a `var` in a block declares a field of the block itself. `member` is only a keyword at the start of such a line, so it can still be a name. This is how a library is told about a type that cannot be changed

```basic
class note
	var value as String
endclass

customizable class Names( of T )
endclass

class Size
	private var width = 3
	var height = 4
endclass

customize Names( of Size )
	@note( "w" ) member width
endcustomize

function print_lines( of T )( value as T )
	foreach line in std.refl.member_lines( Names( of T ) )
		foreach a in std.refl.annotations( line, note )
			std.io.println( "{} is {}", line.name, a.value )      ' width is w
		next
		std.io.println( std.refl.member( value, line ) )          ' 3, though width is private
	next
endfunction
```

* Naming a member that the type does not have is an error
* `std.refl.member_lines( M )` has only the lines.  `std.refl.block_items( M )` has the lines and the block's functions, in the order written, for use in `foreach`:

```basic
foreach item in std.refl.block_items( Names( of T ) )
	when std.refl.is_member_line( item ) then
		std.io.println( std.refl.member( value, item ) )
	else
		std.io.println( std.refl.member( block, item )( value ) )      ' block is a Names( of T )
	endwhen
next
```

* After the block, `block_items` takes any number of `std.refl.Items`, which are `lines` and `functions`, for only those kinds. With none it gives both.  `std.refl.block_items( M, std.refl.Items.functions )` has only the functions, without the point's defaults that `member_functions` gives
* An item that is a line works as one from `member_lines`, and a function as one from `member_functions`: its overloads are one item, where the first is written, and `private` ones are given only inside the block. The point's defaults that the block does not write are not items
* The body is copied for every item, and what suits a line is often an error for a function. When a `when` condition is `std.refl.is_member_line( item )`, or `not` of it, only the branch taken is copied. An `if`, or a condition that joins it with `and` or `or`, copies both
* A line reaches a private member, and only the one it names
* A block and its members can have annotations. A `customizable class` and its members cannot, so what a library reads always came from the user

A library can also ask `std.refl.is_customized( Describe( of T ) )` whether there is a block, which an alternative does not count towards, and `std.refl.customized_type( M )` which type an alternative is for

`pre`, `post`, `invariant`, `when`, constructors and destructors cannot be used in a point or block
