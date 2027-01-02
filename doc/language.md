# Language Basics

[← Back to README](../readme.md)

## Contents

- [A new take on BASIC](#a-new-take-on-basic)
- [Program Entry](#program-entry)
- [Statements](#statements)
  - [Constants](#constants)
  - [Enums](#enums)
  - [Variants](#variants)
- [Loops](#loops)
- [Flow Control](#flow-control)
- [Comments](#comments)
- [Value and Lifetime Model](#value-and-lifetime-model)
  - [Local Storage Alignment](#local-storage-alignment)

---

## A new take on BASIC

* Each statement is a single line, unless the line ends in a `\`, with optional whitespace after.  Newlines are also allowed within `(...)`, `[...]` and `{...}`
* Keywords are case sensitive and lower case, e.g. `function`, `if` and `endif`, so `If` and `IF` are ordinary names. So are the word operators `and`, `or`, `xor`, `not`, `and_nss`, and `or_nss`, and `self`, and the comment word `rem`
* Identifiers are case sensitive: `count`, `Count` and `COUNT` are three different names.  This includes the names of types, functions, variables and user defined operators such as `CONCAT`
* Identifiers can have the letters, digits and combining marks of any script, and `_`, but cannot start with a digit or a mark, e.g. `café`, `имя` or `面積`.  This is C++'s rule, Unicode's `XID_Start` and `XID_Continue`
  * Symbols, emoji, spaces and invisible characters, such as a zero width joiner, are errors
  * They must be in normalization form C, so `café` with `e` and a combining accent is an error, rather than another name that looks the same.  Editors normally write that form
  * Different scripts have letters that look the same, such as Latin `a` and Cyrillic `а`.  Those are different names
* Source files are UTF-8, and can start with a byte order mark.  Bytes that are not UTF-8 are an error, and so are the characters that change the direction of text, U+202A to U+202E and U+2066 to U+2069, even in comments and strings, as they can make source look like something it is not.  A string can have one as an escape, e.g. `\u202E`

## Program Entry
* `Main` is the entry point of the program.
* A program has exactly one `Main`; more than one is a compile error.  Source without a `Main` is a [library](classes-and-modules.md#libraries), which cannot be made into an executable, only an object file, assembly or LLVM IR
* There are no global variables.  The top level of a program contains only declarations: `class`, `enum`, `function`, `macro`, `operator`, `alias`, `const`, `declare` and `namespace`, after any `import`s.
* `function Main( args as String[] )` or `function Main( args as std.CString[] )` takes the command line parameters.  `args` is implicitly read-only and cannot be mutated inside `Main`.  `std.CString[]` borrows the original OS bytes directly without copying or UTF-8 replacement
* `function Main( )` is shorthand for a program that does not look at its command line, and the array for it is not made
* `Main` may omit its return type (exiting with `0` if it returns no value, or inferring `Int32` from `return` statements) or declare any return type that implicitly converts to `Int32` (such as `Int8`, `Int16`, `Int32`, `UInt8`, `UInt16`)
* For `String[]`, a command line parameter may not be valid UTF-8, such as the name of a file; each byte that is not part of valid UTF-8 becomes U+FFFD, the replacement character. Use `std.CString[]` to keep the original bytes (and pass them directly to `std.io` file functions via implicit `std.CString` → `std.CStringView` conversion)

```basic
function Main( ) as Int32
  return 0
endfunction
```

## Statements
* A `var`, parameter, `foreach` element or `catch` variable that nothing names gives a warning.  `_` ignores a value:
  * `_ = expression` evaluates the expression and ignores its value.  `_ = a` marks `a` as used, e.g. a variable that is only there for its destructor
  * `_` as a parameter, `foreach` element, `catch` variable or `for` counter declares nothing, so there can be several: `function compare( a as Int64, _ as Int64 )`, `catch( _ as DivideByZero )`.  A `_` parameter is still passed by callers
  * `_` cannot be read, and `var _` is not allowed
* A call whose result is not used gives a warning, for every function and method that returns a value.  Write `_ = f( )` when that is meant
* `var` is used to create a variable
* `let` is reserved.  Using it is an error that suggests `var`
* `var ident = <value|Type(...)>` creates a variable from a value or a constructor call
* `var ident as Type` creates a default constructed variable of `Type`.  It is the same as `var ident = Type()`, so `Type` must have a default constructor
* `readonly var ident = <value>` (or `readonly var ident as Type`) creates a variable that cannot be mutated after initialization: assigning to it, its members or its elements, passing it as `mutable`, calling a mutating method on it, or creating a `mutable_view` of it are compile errors.  Unlike `const`, its value may be computed at runtime
* Assignment, `target = expression`, is a statement.  Inside an expression `=` is always comparison, so `a = b = c` assigns the `Boolean` result of `b = c` to `a`
* `scope` ... `endscope` introduces an explicit nested block.  Variables and [views](arrays.md#views) declared inside it end at `endscope`, running destructors and releasing borrows before the enclosing block continues

```basic
var x = UInt32(5)
var y = 5
var p = Point(1,2)
var f = Float64()
var g as Float64          ' same as var g = Float64()
var a as Int32[]          ' empty array of Int32
private var n as Int64    ' a private class member
```

### Constants
* `const name = expression` declares a constant.  The expression must be known at compile time: a literal, another constant, or anything the compiler can work out by running it while compiling (see [Compile-Time Evaluation](compile-time-and-generics.md#compile-time-evaluation))
* Constants can be declared at the top level of a program, in a namespace, in a function, or in a class; they never change, so they are not global variables
* A class's constant is `Class.name`, e.g. `geo.Point.origin_name`.  The class's functions, constants and member variable values use it by its name alone.  A `private const` can only be used by the class's own functions.  It does not belong to each object, so `p.origin_name` is an error
* A constant is a number, a `Boolean`, a `Char8`, a `Byte`, a `CodePoint`, an `enum`, a `String`, an array, or an object of a class.  A `String` constant built from literals, other `String` constants and `+` is worked out without running anything, e.g. `const title = app.name + " 1.0"`
* An array constant, `const primes = { 2, 3, 5, 7 }`, is a fixed array (see [Fixed Arrays](arrays.md#fixed-arrays)): its size never changes, so it is part of its type, `Int64[const 4]`.  `{...} as Int32[]` or `as Int32[const 4]` gives the element type
  * Its elements are numbers, `Boolean`s, `Char8`s or `Byte`s, as literals or constants.  They are stored once, in read-only data, and reading them, `foreach` and passing them to a read-only parameter copy nothing
  * It cannot be changed: assigning an element, a `foreach` that changes its element, `fill`, `reverse` and passing it as `mutable` are errors.  `var copy = primes` is a fixed array that can be changed, and `primes as Int64[]` an array whose size can change
  * An element at a constant index, and `size()`, are constants, so `if primes[0] = 2 then` is decided when compiling, and `Int32[const primes[2]]` is a fixed array of 5
* `std.target.arch` and `std.target.os` are the target's CPU and operating system, such as `"x86_64"`, `"aarch64"` or `"riscv64"`, and `"linux"`, `"macos"` or `"windows"`.  `std.target.is_debug` is a `Boolean` constant that is `true` when standard library postcondition checks are enabled (`-O0` by default, or `--check-std-post`) and `false` otherwise

### Enums
* `enum Name {as Type}`, then a line for each value, `name {= number}`, and `endenum`.  An `enum` is a type of its own whose only values are the ones it lists
* It is held as an integer, `Type`, of up to 64 bits.  Without a type, it is held as an `Int32`, like an enum in C
* A value without a number is one more than the last, and the first is 0.  A number is an integer constant: literals, `const`s, and arithmetic, binary bitwise operators (`&`, `|`, `^`) and shifts of them (unary `!` is not supported here).  Two values with the same number are a compile error; use a `const` for another name
* A value is always written with the name of its `enum`, such as `TokenKind.comma`.  That is its own name, not that of an `alias`
* Values compare, by number, with others of the same `enum`.  They have no arithmetic
* `as` converts a value to its number, and a number to a value.  A number that is not one of the values is a precondition violation, or a compile error when it is a constant.  So a variable always holds one of the listed values
* `as String` gives a value's name, which is also how it is printed and formatted
* A variable, member or array element made without a value is the first one listed
* `E.try_from( n )` converts any integer `n` to an `Optional( of E )`, holding the matching enumerator value if `n` equals one of `E`'s values, or nothing otherwise (never traps).  It also works on an `alias` of `E` and on a `Type const` parameter in a generic function
* A `switch` on an `enum` without a `default` has to have a `case` for every value, or it is a compile error that lists those that are missing.  Adding a value then shows every `switch` to change.  When each `case` returns, nothing is needed after `endswitch`
* A `lib` function can take an `enum`, or an array of one, that is not `mutable`, and can return one. What it returns is checked, as `as` is. Where C could write any number, in a `mutable` parameter or a `layout c` class, use the integer type and convert it

```basic
enum TokenKind as UInt8
  number
  plus
  comma = 44
endenum

function Describe( kind as TokenKind ) as String
  switch kind
  case TokenKind.number
    return "a number"
  case TokenKind.plus, TokenKind.comma
    return std.format( "the symbol {}", kind )
  endswitch
endfunction
```

### Variants
* `variant Name`, then a line for each alternative, `name {as Type}`, and `endvariant`.  A `variant` holds exactly one of its alternatives at a time, and knows which: a tagged union.  An alternative without a type has no payload
* The names tell alternatives apart, so two can have the same type, as in `Result( of String, String )`
* A value is made by naming its alternative, `Shape.Empty` or `Shape.Circle( 1.5 )`.  A variable, member or array element made without one is the first alternative, when that has no payload or its type has a default value.  Otherwise it needs a value
* It can be generic, `variant Result( of T, E )`, and can have functions, operators, `const`s and `alias`es, but no constructors or destructor.  It can hold more of itself in an array or a `std.Box`, not directly
* It takes the room of its largest payload, plus a tag of 1 byte when there are up to 256 alternatives, and padding.  Copying, assigning and destroying it do so for the payload it holds
* An alternative cannot be a `Handle`, or a `View` or anything that holds one
* `switch` on a `variant` has `case Name.alternative`, or `case Name.alternative( x )`, which names its payload `x`.  Without a `default`, every alternative needs a `case`
* `if v is Name.alternative then` tests which it is, and `if v is Name.alternative( x ) then` also names the payload in the true branch.  A binding has to be the whole condition
* A binding is not a copy: it is the payload, where it is.  `x mutable` changes it in place.  So while a binding is in scope the value cannot be changed any other way, and while a `mutable` one is, it cannot be used any other way
* A generic `variant` is written with its types, e.g. `case Result( of Int64, String ).Ok( n )`
* A function that takes a parameter which is not `mutable` and changes its payload changes its own copy, as with other objects

```basic
variant Json
  Null
  Text as String
  Items as Json[]
endvariant

function Count( value as Json ) as Int64
  switch value
  case Json.Null
    return 0
  case Json.Text( s )
    return 1
  case Json.Items( items )
    var total = 0
    foreach item in items
      total = total + Count( item )
    next
    return total
  endswitch
endfunction
```

## Loops
* `for {readonly} counter = start_expr to {const} last_expr {step {const} step_expr}`...`next`
  * With `readonly`, only the loop itself may advance `counter`; mutating `counter` in the loop body is a compile error
  * Like a C++ `for` loop: `var counter = start_expr`, then the loop body runs until the counter reaches `last_expr`, and each iteration ends with `counter = counter + (step_expr)`.  `step` defaults to 1
  * The counter has the type of `start_expr`.  `last_expr` and `step_expr` must be that type or implicitly convertible to it, so an unsigned counter can only count up
  * `last_expr` is exclusive in both directions: a positive `step` stops before reaching it counting up, a negative `step` stops before reaching it counting down
  * The counter is never stepped past `last_expr`, so it cannot overflow.  The loop ends when the next step would reach or pass it, `counter < last_expr <= counter + step_expr` counting up.  The checks are the prelude's `__WithinBoundary` and `__CrossesBoundary`
  * `last_expr` and `step_expr` are evaluated once per iteration.  A `step` of 0 is a precondition violation
  * `const` before `last_expr` or `step_expr` evaluates it once, before the loop, and the loop uses that value throughout, e.g. `for i = 0 to const s.size()`.  Changing what it was computed from inside the loop does not change it.  The default `step` of 1 never changes
  * The counter is declared by the loop and is not visible after `next`
  * `continue` still updates the counter by `step` before the next iteration
* `foreach {readonly} element in group`...`next`
  * With `readonly`, `element` cannot be mutated in the loop body even when `group` is mutable
  * `group` is an array, a class with `function size( ) as Int64` and `operator []( index as Int64 )` (see [Indexing](functions-and-operators.md#indexing)), or a type looped over through [`std.Iterable`](#foreach-through-stditerable), which has [rules of its own](#foreach-through-stditerable) for `element` and `group`
  * When `group` is a multidimensional array, every element is visited, with the last index changing fastest
  * When `group` is a class, changing `element` needs its matching `operator []=`.  Without one, `element` is read-only and changing it is a compile error
  * `element` acts like `group[N]`, where `N` is the index of the current element: reading it reads that element, and assigning to it, or calling methods on it that change it, changes that element in `group`
  * `element` only exists for the loop body; `var y = element` copies
  * The loop behaves as if it were an indexed loop whose condition is `N < group.size()`, with `group.size()` evaluated before every iteration.  Changing the size of `group` in the loop body is allowed: appended elements are visited, and removing an element at or before `N` means the element that moves into position `N` is skipped
  * A `group` that is not a variable, or a member or element of one, such as a function's result, is evaluated once and kept until the loop ends.  So is a `group` reached through an element of a class, as that element is a copy
* `while condition`...`wend`
* `repeat`...`until condition`
* `loop`...`endloop` loops until a `break`, `return` or `throw`
* `break` leaves the innermost loop.  `continue` starts its next iteration

### `foreach` through `std.Iterable`

A class with `has_more( )` and `pull( )` can be looped over, and so can any type that has a `customize` block for [`std.Iterable`](compile-time-and-generics.md#customization-points). The elements are made one at a time, as the loop asks for them:

```basic
class Countdown
	var n = 3

	function has_more( ) as Boolean     ' is there another?
		return n > 0
	endfunction

	function pull( ) as Int64           ' the next one
		pre( n > 0, "no more" )
		n = n - 1
		return n + 1
	endfunction
endclass

foreach x in Countdown( )               ' 3, 2, 1
	std.io.println( "{}", x )
next
```

`std.Iterable` is in the prelude, so it needs no import. A group can be looped over in more than one way, and the first of these that fits is used:

1. An array or view is built in
2. A class with a `std.Iterable` block uses the block
3. A class with `size( )` and `operator []` is indexed, so its elements can be changed in place
4. A class with `has_more( )` and `pull( )` uses the point's default
5. Anything else is a compile error

`std.HashMap` and `std.HashSet` have a way of their own.

A type that you cannot change takes a block. Each loop makes one object of it, so the block can keep where it is in a `var`:

```basic
customize std.Iterable( of Bag )
	alias Item = Int64                  ' what pull gives
	private var at = 0

	function has_more( from as Bag mutable ) as Boolean
		return at < from.items.size( )
	endfunction

	function pull( from as Bag mutable ) as Int64
		at = at + 1
		return from.items[at - 1]
	endfunction
endcustomize
```

* `pull` does not need a call of `has_more` before it. Calling it when `has_more` would give `false` is an error, so a `pull` of your own should check that: with `pre` in a class, or by other means in a block, which cannot have `pre`
* `foreach` calls `has_more` and then `pull`, in turn, until `has_more` gives `false`
* `element` is a value of the loop's own. Changing or moving it does not touch `group`, and it is destroyed at the end of each turn. It need not be copyable
* `group` is passed as `mutable`, so it cannot be `readonly`. Only one pass is guaranteed: what a second loop over the same `group` gives is up to its type
* A `group` that is not a variable, or a member or element of one, is kept until the loop ends
* A type with a block uses it. Otherwise a class with `size( )` and `operator []` uses those, even if it also has `has_more( )` and `pull( )`

## Flow Control
* `if...then...{elseif...then}...{else}`...`endif`
* An `if` or `switch` on a constant is decided when compiling.  Constants are literals, `const`s, comparisons of them, and `not`, `and`, `or` and `xor` of those.  Text counts as a constant only when it is ASCII, since other text is compared by Unicode's rules when the program runs
  * Every branch is checked, as the names and types are the same on every target, but only the one taken is generated.  So a branch for another target can use what only that target has, such as its system calls or, later, its assembly
```basic
unsafe function ProcessId( ) as Int64
  if std.target.os = "linux" and std.target.arch = "x86_64" then
    return std.sys.syscall( 39 )
  elseif std.target.os = "linux" then
    ' AArch64 and RISC-V share Linux's generic numbers
    return std.sys.syscall( 172 )
  endif
  return -1
endfunction
```
* `when...then...{elsewhen...then}...{else}`...`endwhen` is decided while compiling and makes no scope.  See [When](compile-time-and-generics.md#when)
* `switch expression`...{`case values`...BLOCK}...{`default`...BLOCK}...`endswitch`
  * `expression` can be of any type that supports `=`, including `String`
  * A `case` can list several values, `case 1, 2, 3`, or a range, `case 1 to 5`
  * A range includes both ends.  A constant range whose first value is larger than its last, such as `case 5 to 1`, matches nothing and is a compile error
  * A duplicate constant value in more than one `case` is a compile error for `enum`s, type switches, and integer switches that use a jump table
  * On an `enum`, every value needs a `case` unless there is a `default`.  See [Enums](#enums)
  * On a `variant`, the `case`s name its alternatives and can name their payloads.  See [Variants](#variants)
  * There is no fallthrough.  An empty `case` is a compile error; list the values together instead
  * When every `case` value is a constant integer and every range spans fewer than 256 values, `switch` compiles to a jump table; otherwise it is lowered to an `if`...`elseif` chain
  * A value that is not a number or a `Boolean`, such as a `String`, is compared with its `operator =`, and a range with `operator <=`, in the order the `case`s are written.  A value that is made, such as a function's result, is made once and kept until the `switch` ends
* `switch e`, where `e` is an `Any`, has types as its `case` values, and runs the `case` for the type of the error, e.g. `case std.ErrorType` or `case String, Int64`. In a `case` with one type, `e` has that type
* `switch std.refl.typeof( expression )` also has types as its `case` values.  The `case` for the expression's type is chosen when compiling, and the expression is not evaluated.  The others are not checked, so in a generic function each can use what only its type has

```basic
try
  ReadSettings( )
catch( e as Int16 )
  ' Before the catch for anything, so it handles an Int16
catch( e )
  switch e
  case std.fs.FileSystemError
    std.io.print_error( e.message( ) )
  case String, Int64
    std.io.print_error( "Unexpected text or number" )
  default
    throw e
  endswitch
endtry

function Describe( value ) as String
  switch std.refl.typeof( value )
  case Int32, Int64
    return "integer " + value as String
  case String
    return "text " + value
  default
    return "something else"
  endswitch
endfunction
```

## Comments

* `'` or `rem` (as a word) starts a comment that runs to the end of the line, whether at the start of a line or after code
* `/'` ... `'/` is a block comment (as in FreeBASIC) that can span multiple lines, appear inline, and be nested: `/' outer /' inner '/ outer '/`

## Value and Lifetime Model
* Every object is a value.  `var` copies.
* The only real references are `mutable` parameters.  They exist only for the duration of the call and cannot be stored or returned.
* Everything else behaves *as if* it were copied.  The compiler is free to avoid a copy when the difference cannot be observed:
  * A non-`mutable` parameter may be passed as a read-only reference.  It is copied when the same object is also passed as a `mutable` argument of the same call, e.g. `f( x, x )`, is the object of a member function that changes it, e.g. `s.append( s )`, or is changed by a lambda that the call uses.
  * A function owns a parameter that it changes, or moves on (see below).  The caller gives it its own object: a variable that is moved, a value built for it, such as the result of `f( MakeList( ) )`, or else a copy.  Copies are made once every argument has been evaluated.  The function destroys the object
  * Returned values are built directly in the caller's storage.  Returning a reference returns a copy.
* Moves.  A copy of a variable whose value is not used again is a move.  Moving an object copies its bytes, but not what it owns on the heap, and the moved-from variable is not destroyed.  The rules are part of the language, so that which copies are moves can be relied on:
  * The places that copy are `var b = a`, `b = a`, `return a`, an argument for a parameter the function owns, `append`, `insert`, and the elements of an array literal
  * Only a function's local variables, and the parameters it owns, are moved.  Members, elements, `foreach` elements and parameters the function does not own are copied
  * A copy is a move when, on every path from it, the variable is given a new value, or its scope ends, before it is read again.  Giving a moved-from variable a new value makes it usable again
  * A variable used more than once in the same statement, e.g. `f( a, a )` or `a.append( a )`, is copied
  * In a loop, a variable from outside the loop is copied, unless the next time round gives it a new value before reading it, or the path leaves the loop straight after, e.g. with `break` or `return`
  * When a variable is moved on some paths and not others, a flag records whether it still holds its object.  Its destructor runs only then
* Moves usually move nothing, as objects are placed where they end up:
  * `var b = a` that moves `a`, a variable never given a new value, makes `b` take over `a`'s storage
  * A function whose every `return` returns the same `var` builds it in the caller's storage
  * An argument that moves a variable into a parameter the function owns passes the variable's own storage
* An object's lifetime and location is that of the highest stack frame that uses it, so there is never a use outside of its lifetime.  Variable sized contents, such as those of `String` or a resized array, live on the heap and are owned by that object.
* Destructors run deterministically when an object's lifetime ends, in reverse order of declaration.  Moved-from objects are not destroyed.
* Recursive data uses arrays, such as a tree node's children, or [`std.Box( of T )`](stdlib.md#boxes) for a single optional value on the heap.  A value that may be absent uses the prelude's [`Optional`](stdlib.md#optional-values), which holds it in place, so a class cannot hold an `Optional` of itself
* The compiler always sees the whole program.  [Libraries](classes-and-modules.md#libraries) are distributed as source, and compiled with each program that imports them.

### Storage Alignment

`align(N)` requests a stronger alignment in bytes (a positive constant power of two, at least the type's natural alignment, and within `--stack-limit` for locals). It can depend on compile-time parameters of a generic class or method:

* **Locals:** `var foo as UInt8 align(8)` aligns the scalar's local storage; `var scratch as UInt8[const 64] align(64)` aligns the inline elements of a fixed array. When a local value moves to a different slot, as with a return or a lambda that captures a copy, the destination determines the alignment guarantee. For `var bytes as Byte[] align(64)`, the declaration aligns the array descriptor; use `var bytes = Byte[count] align(64)` to align the heap buffer.
* **Classes and members:** `class CacheLine align(64)` aligns every object of the class (on the stack, in fixed or dynamic arrays, and in read-only constants) and pads its size to a multiple of `N`. `var field as T align(64)` on a class member aligns that member within the class and raises the enclosing class's alignment accordingly.
* **Constants:** `const table align(64) = ...` aligns read-only constant storage (fixed arrays and pure-value constant objects) to `N` bytes.
