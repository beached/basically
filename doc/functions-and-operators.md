# Functions, Operators, and Callables

[← Back to README](../readme.md)

## Contents

- [Functions](#functions)
- [Operators](#operators)
- [Parameters](#parameters)
  - [Contracts](#contracts)
  - [Packs](#packs)
- [Indexing](#indexing)
- [Callable Objects](#callable-objects)
- [Lambdas](#lambdas)
- [std.Function](#stdfunction)
- [Dispatch Tables](#dispatch-tables)

---

## Functions
* Function and constructor arguments are evaluated left to right, in parameter order
* An assignment is evaluated left to right too: the target's indices, then the value.  In `out[position] = Parse( position )`, where `Parse` changes `position`, the element is the one `position` named before the call.
* A statement that changes an element of a variable, or part of one, cannot also pass that variable as `mutable`, as that could move the element, e.g. `values[0] = Grow( values )`, `values[0] += values.pop( )` or `items[0].Set( Grow( items ) )`.  This covers arrays and classes with `operator []`, calls nested anywhere in the statement and lambdas that change what they captured.  Make the value in a statement before: `var value = Grow( values )`.  Reading the variable is allowed, e.g. `values[i] = values[i - 1] + values.size( )`
* `noinline function` keeps a function from being inlined into its callers, at every `-O` level.  It applies to functions, methods, constructors, destructors and `operator`s, after `private` or `public` and before `unsafe`: `private noinline unsafe function f( )`.  It cannot be used on a `macro`, which is always expanded, or on a `declare function`, which has no body
* `std.optimization.noinline( f( x ) )` keeps one call from being inlined, and `std.optimization.inline( f( x ) )` forces one call to be inlined, giving its result.  Both are built into the compiler, not functions, and take one call of a function, method, constructor or lambda.  Calls within their arguments are not affected, and `std.optimization.inline` cannot call a `noinline` function.  An `alias opt = std.optimization` shortens them
* `tail_return f( x )` guarantees a tail call (LLVM `musttail`) at every `-O` level, including `-O0`, so deep tail recursion and dispatch loops do not grow the stack even in debug builds. It works for both value-returning and void functions or methods: caller and callee must have the exact same return type and throwing behavior, and the caller cannot have a `post` contract, an enclosing `try` block, live locals with destructors, or pass a local variable to a `mutable` parameter.  `tail_return` cannot be combined with `std.optimization.inline` or call a `macro`.  `tail_return` is a keyword, so it cannot be a name
* Neither makes a call happen: the optimizer can still remove a call whose result is not used, or work out one whose arguments are constants
* `macro square( x as Int32 ) as Int32` … `endmacro` expands the checked body at every call, even with `-O0` or `-fno-inline`.  Methods can also use `macro`.  Normal parameter rules apply, including `mutable`.  Arguments are evaluated once, and what is declared inside is private to the macro and is cleaned up when it ends, as with a function.  Put `private`, `public` and `unsafe` before `macro`.  A cycle of calls through only macros cannot be expanded.  `Main` cannot be a macro.  `macro` and `endmacro` are keywords, so they cannot be names
* The library's functions and methods have snake_case names, e.g. `std.io.read_text`.  Its types have PascalCase names, e.g. `Optional`, `std.io.File` and `std.numeric.ParseResult`.  `Main` starts with a capital too
* A program's functions and constants can have the same names as the library's.  The program's own function is chosen when both match a call as well, and the library's own code never uses the program's.  It does use the program's operators, e.g. `<` to sort
* `function identifier( {parameter{, parameter...}} ) {as ReturnType}` ... `endfunction`
* If the return type is omitted, all return statements in the body must return the same type

## Operators
* Basically supports infix/prefix functions 
* Either a prefix unary op or a binary infix op
* `operator identifier( parameter{, parameter} ) {precedence N} {as ReturnType}` ... `endoperator`
* An operator can be used above its declaration, and in any file of the program or library that declares it.  Its definitions have the same precedence, and one without a `precedence` takes that of the others.  A file can also use the operators of what it imports, including those that a library it imports has from its own imports
* `precedence N` places a user operator at any level of the table below.  Without it, a binary operator has the precedence of binary `+` and `-`, and a prefix operator that of unary `+` and `-`
* Operators group left to right, except `**`, which groups right to left
* An operator's name cannot have a `$` in it, such as `$` or `<$>`, which is a compile error: `$` starts an [interpolated string](stdlib.md#interpolated-strings), `$"..."`
* Classes can define the builtin operators, e.g. `+` for a `Point`
* Operators are always global, except the index operators `[]` and `[]=` (see [Indexing](#indexing)), `operator ()` (see [Callable Objects](#callable-objects)), and `operator as Type` (see [Conversions](types.md#conversions)), which are declared in a class

Operator Example

```basic
operator CONCAT( lhs as String, rhs as String ) as String
  var result = lhs
  result.append( rhs )
  return result
endoperator
```

Then to use it

```basic
var p1 = "Hello"
var p2 = "World"
var s = p1 CONCAT " " CONCAT p2
```

The precedence, from tightest to loosest

| Operators               | Description                           |
|-------------------------|---------------------------------------|
| `**`                    | 1  - Exponent                         |
| `+` `-` `!`             | 2  - Unary identity, negation, and bitwise not |
| `*` `/` `%`             | 3  - Multiplication, division and remainder |
| `+` `-`                 | 4  - Binary addition and subtraction  |
| `<<` `>>`               | 5  - Bit shift                        |
| `&`                     | 6  - Bitwise and                      |
| `^`                     | 7  - Bitwise exclusive or             |
| `\|`                    | 8  - Bitwise or                       |
| `<=>` `cmp`             | 9  - Three way comparison             |
| `=` `<>` `<` `<=` `>` `>=` | 10 - Comparison                    |
| `not`                   | 11 - Logical not                      |
| `and` `and_nss`         | 12 - Logical and                      |
| `xor`                   | 13 - Logical exclusive or             |
| `or` `or_nss`           | 14 - Logical or                       |
| `+=` `-=` `*=` `/=` `%=` `**=` `<<=` `>>=` `&=` `^=` `\|=` | 15 - Compound assignment |

* The symbols `!` `&` `^` `|` are bitwise only.  The keywords `not` `and` `xor` `or` are logical only and take `Boolean` operands
* Compound assignment operators (`+=`, `-=`, `*=`, `/=`, `%=`, `**=`, `<<=`, `>>=`, `&=`, `^=`, `|=`) are defined in the prelude in terms of their binary operators (`lhs = lhs op rhs`), so they work with built-in types and any user type that defines the corresponding binary operator.  They have no result value
* `**` is integer exponentiation, defined in the prelude.  Unlike `n.pow( e )` (which traps on negative exponents), a negative exponent with `**` returns `0`
* `and` and `or` short circuit.  `and_nss` and `or_nss` always evaluate both operands
* `as` binds tighter than any operator, like a cast: `a * b as Float64` converts only `b`.  A unary minus before a number is part of the literal, so `-128 as Int8` converts -128.  An operator that binds tighter than negation still applies first: `-2 ** 2` is `-( 2 ** 2 )`.  `is` has the precedence of the comparisons
* `<=>` and `cmp` bind tighter than the comparisons, so `a <=> b < 0` and `0 > a <=> b` both compare the result of `<=>`

## Parameters
* A parameter is written `{readonly} ident {as Type} {mutable} {= default_value}`
* Parameters to functions and operators behave as if they were copies and never mutate the original argument (see [Value and Lifetime Model](language.md#value-and-lifetime-model)).  A function that changes a parameter, or stores it, e.g. in a member, owns it, so an argument that is not used again is moved into it rather than copied
* If mutation of the passed argument is needed, mark the parameter `mutable`; it is then a mutable reference to the argument
* A `readonly` parameter cannot be changed: assigning to it or a part of it, calling a method that changes it, or passing it to a `mutable` parameter is a compile error, also in a lambda that captures it.  To change a copy, copy it into a `var` first, e.g. `var local = values`.  It cannot also be `mutable`
* An element of an array cannot be passed to a `mutable` parameter when the same call passes the array itself to another `mutable` parameter, as changing the array's size would move the element.  This is a compile error
* If the parameter is untyped, it will act like a generic that matches the type passed to it.  The validity of the syntax depends on the type passed and the operations it requires.
* When several functions of one name take a call, those whose parameters cannot take the arguments, or whose `where` is `false`, are left out.  Each argument of the rest gets a score for how well it matches, and the function with the highest total is chosen:

| Match of one argument | Score |
|---|---|
| The parameter's declared type | 16 |
| A number literal that fits the declared type, or an argument passed as a view, e.g. a fixed array as `T[]` | 8 |
| A generic type such as `T[]`, then `T`, that matches exactly | 6, 4 |
| A built-in widening | 3 |
| A user-defined `operator as` | 2 |
| An untyped parameter | 0 |

* So an exact match beats an implicit conversion of the same argument: `F( of T )( x as T )` is chosen over `F( x as Int128 )` for an `Int64`.  As the scores are added, several conversions can outweigh one exact match, e.g. `F( x as Int128, y as Int128 )` (3 + 3) is chosen over `F( of T )( x as T, y )` (4 + 0) for two `Int64`s
* With equal totals, a program's own function is chosen over one of the prelude's (this does not apply to operators), and otherwise one with a `where` over one without.  If neither settles it, the call is ambiguous, which is a compile error

```basic
function foo( value as String mutable, count as Int64 = 1 )
    ' ...
endfunction
```

### Contracts

A named function, method, constructor or operator can start with one or more `pre` and `post` conditions. A constructor's `pre` runs before `self` is initialized and can only read its parameters and constants; its `post` can read `self` and its members. A destructor cannot have a `pre` or a `post`.

```basic
function First( values as Int32[] ) as Int32
    pre( values.size( ) > 0 )
    post( Result = values[0] )
    return values[0]
endfunction
```

Each kind of condition is checked by one side and assumed by the other:

| Condition   | Checked by                                                 | Assumed by                 |
|-------------|------------------------------------------------------------|----------------------------|
| `pre`       | the caller, before the call                                | the function               |
| `post`      | the function, when it returns normally                     | the caller                 |
| `invariant` | the class, when it gives an object back to code outside it | the code outside the class |

* The caller checks each `pre` in order after evaluating and converting the arguments. The function can assume these conditions on entry.
* On a successful return the function checks each `post` in order, after computing `Result` and before destroying locals and parameters. A function without a result also checks its postconditions when it reaches `endfunction`. `post` is checked only when the function exits normally: throwing out of the function skips these checks. For prelude and `std` functions, callee-side `post` checks run by default at `-O0` and are assumed-only at `-O1` and higher (overridable with `--check-std-post` / `--no-check-std-post`).
* A `post` condition or message argument can use `old( expr )` to refer to a copyable value captured at function entry (before the body runs). `old( )` cannot be nested, cannot appear in `pre` or `invariant`, and cannot read `Result`.
* A `class` (other than `layout c` and `layout union`) can declare one or more `invariant( condition [, message [, args...]] )` clauses, see [Class Invariants](#class-invariants)
* Parameters in a `post` have their final values, including changes to private copies. A pending `finally` can still change those values during cleanup. The caller only assumes conditions that remain valid after cleanup.
* A false condition is a precondition violation, including in optimized code and during constant evaluation. A clause can end with a string literal message, and up to three signed integer arguments (up to 64 bits) for `{}` placeholders in it, e.g. `pre( index >= 0 and index < values.size( ), "index {} out of range for size {}", index, values.size( ) )`.
* Conditions and message arguments must be read-only, non-throwing expressions. They can call any read-only, non-throwing function, method, constructor or overloaded operator that does not mutate parameters or objects, perform I/O, system calls, inline assembly, task operations, or foreign `lib` calls (other than `String`'s internal allocator), and does not recursively invoke the same function's contract. Simple read-only expressions (built-in operations, numeric conversions, constants, parameters, fields, array indexing and queries, `String.size( )`, single-return read-only getters, and scalar `old( )` values) are also assumed by the optimizer on the other side of the call; general pure calls and object `old( )` captures run only on the check side.

#### Class Invariants
An invariant is a contract between a class and the code outside it: whenever that code can see an object, the condition holds.  Inside the class it can be false, while a method is changing the object.

```basic
class Range
    private var low = 0
    private var high = 0

    invariant( low <= high, "low {} is above high {}", low, high )

    function move_to( value as Int64 )
        set_low( value )            ' can be false here: low is above high
        high = value
    endfunction                     ' checked here

    function set_low( value as Int64 )
        low = value
    endfunction
endclass
```

* The `var` members that the condition uses, also through the functions that it calls, must be `private`. The class is checked only when it gives an object back, so a write from outside to a `public` member could break the condition with no check after it. The class's other `var` members can be `public`
* A constructor checks it when it returns.  One that throws is not checked, as the object is never made
* A destructor does not check it, when it is entered or left, at any `-O` level.  It can leave the invariant false, as no code outside can see the object afterwards
* A public method that changes the object checks it when a call from outside the class is left, whether it returns or an error leaves it, after its `finally` blocks and destructors have run.  Making a `MutableView` of a member counts as changing the object
* Copying `self`, passing it as an argument and swapping it check it first, also inside the class and its lambdas, e.g. `return self`, `throw self`, `var saved = self` or `store( self )`.  What gets it can see it, or keep a copy, after `self` is repaired
* A call that a method makes on its own object, such as `set_low( value )` above, is inside the class: nothing is checked or assumed.  A call on another object, also of the same class, is from outside
* Code outside the class assumes it: after a constructor or a method that changes the object returns, and on entry to a public method that is called from outside.  Calls inside the class assume nothing
* With `-O0`, `--check-std-post` or `-fhardened`, entry from outside checks the invariant and does not assume it, so that an object broken in a way that was not checked, such as by `unsafe` code, stops the program

##### What is Not Checked

Writing a member through [reflection](compile-time-and-generics.md), with `std.refl.member` on an item from `std.refl.all_members`, is not checked, also when the member is `private` and the code is outside the class. Code that does so has to keep the invariant, or ask with `std.refl.check_class_invariants` before the object is used. Otherwise a later call from outside stops the program where entry is checked, and elsewhere the optimizer assumes what is not true, so the program can do anything.  [`std.binary.decode`](stdlib.md#binary-serialization) fills objects this way and checks them before giving them back.

##### Asking Whether it Holds
`std.refl.check_class_invariants( value )` asks whether an object's invariant holds, without stopping the program. It runs the clauses in order, up to the first that does not hold, and gives an `Optional( of std.refl.InvariantFailure )`

```basic
var failure = std.refl.check_class_invariants( range )
if failure.has_value( ) then
	var why = failure.value( )
	std.io.println( "clause {}: {}", why.position, why.message.value_or( why.check ) )
endif
```

* It has nothing when every clause holds, which includes a value whose type has no invariant
* `position` is the clause's number, counting from 0, `check` is its condition as written, and `message` is its message with the values filled in, when it has one
* Any code can call it. Only the object's own clauses are run, not those of its members
* A clause that stops the program by itself, such as by indexing past the end of an array, still does

### Packs
* `...name` as the last parameter is a pack: the rest of a call's arguments, which can be none
* As for an untyped parameter, the function is made for each call's arguments.  `...name` takes arguments of any types, and is made for each combination of them.  `...name as Type` takes arguments of that type, widening them as a `Type` parameter does, and is made for each number of them
* `foreach value in name` runs its body for each argument in order, with `value` having that argument's type.  The body is copied for each argument when compiling, so each copy can use what its argument's type has, e.g. with `switch typeof( value )`
* `name.size( )` is the number of arguments
* `...name` as an argument passes the pack on: its arguments become the call's, each with its own type
* `...expression` as an argument, where the expression uses the pack's name, is an argument for each of the pack's, in order, with the name standing for that one.  For a pack of `a` and `b`, `T( ...Parse( state, args ) )` is `T( Parse( state, a ), Parse( state, b ) )`.  They are arguments like any others, so they are evaluated left to right.  `args.size( )` in the expression is still the number of them, and a numeric literal in the pack is a value with its own type, as in a `foreach`
* A numeric literal in a pack that is only passed on or counted stays a literal, so the function that finally takes it gives it its type, as if it were written in that call: `1` passed on to an `Int32` parameter is an `Int32`, and `300` passed on to a `UInt8` one does not fit.  The function is made for each such literal's value.  When a `foreach` uses the pack, its arguments are values with their own types, so `1` is an `Int64` there
* `break` and `continue` work in a `foreach` over a pack as in any loop: `continue` goes on to the next argument and `break` skips the rest
* Member functions and constructors can have packs
* A pack cannot be `mutable` or have a default value, and a function with a pack cannot have default values
* An untyped parameter with a default value is still generic.  A call that leaves it out gives it the default's type, as `var y = 1` would, and a call that gives it an argument gives it the argument's type, whatever the default's is.  So with `function Add( x, y = 1 )`, `Add( 5 )` adds an `Int64`, and `Add( 5.0, 2.5 )` uses `Float64`.  Such a default cannot be a lambda, and the parameter cannot be left out when it is `mutable`

```basic
function Sum( ...values as Int64 ) as Int64
  var total = 0
  foreach value in values
    total = total + value
  next
  return total
endfunction

function Describe( ...args ) as String
  var text = ""
  foreach value in args
    text = text + value as String + " "
  next
  return text
endfunction

function Main( ) as Int32
  var small = 2 as Int8
  std.io.println( Sum( 1, small, 3 ) )             ' 6
  std.io.println( Describe( 1, "two", 3.5 ) )      ' 1 two 3.5
  return 0
endfunction
```

## Indexing
* Classes support indexing with a get/set pair of operators instead of returning a reference.  These, `operator ()` (see [Callable Objects](#callable-objects)) and `operator as Type` are the only operators declared inside a class

```basic
operator []( index as Int64 ) as Element                ' get
operator []=( index as Int64, value as Element )        ' set
```

* The indices can be of any type and there can be more than one, e.g. `operator []( row as Int64, column as Int64 )` for `grid[1, 2]`.  Both operators can be overloaded.  Their parameters cannot be `mutable`, neither can have a `where` clause, and the set has no result
* Reading `a[i]` calls the get.  Assigning to `a[i]` calls only the set
* Changing `a[i]` in place, e.g. `a[i].x = 5`, `a[i].append( x )` or passing `a[i]` to a `mutable` parameter, calls the get, changes the copy it gives, then calls the set with it at the end of the statement.  The set is the one taking the get's index types and a value of its element type; changing an element of a class that has none is a compile error.  The compiler may avoid the copy
* An element of an element, e.g. `lines[0][1].Move( 1 )`, is written back innermost first
* A class with only the get has read-only elements, such as a range whose elements are computed
* `foreach` elements act like `group[N]`, so they use the same get and set

## Callable Objects
* An object of a class with `operator ()( parameters )` can be called like a function.  It is an ordinary member function, so it can be overloaded, take untyped parameters and packs, and change `self`.  It is declared inside the class and has no precedence
* `f( x )` calls it when `f` is a variable or parameter, `obj.handler( x )` when `handler` is a member variable, and `MakeAdder( 2 )( 40 )` on any other expression
* A name means one thing: a variable cannot share its name with a function it would hide, and a member variable cannot share its name with a member function, so a call is never ambiguous
* A function's name used as a value, e.g. `Apply( Square, 3 )`, is an object of a class with no members whose `operator ()` calls the function.  Its type's name is `function Square`.  The name stands for every overload, and each call chooses one with its arguments, as a call by name does.  Namespaced names and aliases of functions work too
* Callable objects are passed to generic functions like any other value, so each callable type gets its own copy of the function, the call is direct, and it can be inlined.  `std.refl.is_valid( f( x ) )` asks whether `f` can be called with `x`
* A function with no result can `return` a call that gives no value, so a function can forward to one without knowing whether it has a result
* An object that holds nothing is never passed: a class with no members and no destructor or copy constructor, such as a lambda that captures nothing or a function's name, or a fixed array of one.  As a parameter, `self` or a result it is part of the function's name, e.g. `Apply(function Square,Int64)`, but takes no register; the function has a stand-in for it.  `lib` functions follow C's rules instead

```basic
class Adder
	var amount as Int64

	function Adder( a as Int64 )
		amount = a
	endfunction

	operator ()( value as Int64 ) as Int64
		return value + amount
	endoperator
endclass

class Below
	var limit as Int64

	function Below( l as Int64 )
		limit = l
	endfunction

	operator ()( value as Int64 ) as Boolean
		return value < limit
	endoperator
endclass

function Square( x as Int64 ) as Int64
	return x * x
endfunction

function Apply( f, value )
	return f( value )
endfunction

function CountIf( values, keep )
	var n = 0
	foreach v in values
		if keep( v ) then
			n = n + 1
		endif
	next
	return n
endfunction

function Main( ) as Int32
	var add2 = Adder( 2 )
	std.io.println( add2( 40 ) )                                   ' 42
	std.io.println( CountIf( { 1, 5, 9 }, Below( 6 ) ) )            ' 2
	std.io.println( Apply( Square, 3 ) )                           ' 9
	return 0
endfunction
```

## Lambdas
* `var square = macro( x as Int32 ) x * x` expands the lambda body at every call, including calls in a function you pass it to.  Captures follow the usual lambda rules.  End a multiline macro with `endmacro`
* `function( parameters ) {as Type} expression` is a lambda written on one line, whose result is the expression.  In it, `target = value` assigns, as a statement does, so a comparison is written in brackets: `function( v ) ( v = 3 )`
* When the line ends after the parameters, or after `as Type`, the lambda's body is the lines up to `endfunction`
* `|parameters| expression` is short for the one line `function( parameters ) expression`, e.g. `values.sort( |a, b| a > b )` or `|| 42`.  It has no `as Type` and no longer form, and is not `unsafe` or a `macro`.  A default value with a bitwise or is bracketed, `|x = ( 1 | 2 )| x`, and a prefix operator cannot start with `|`
* A lambda is an object of a class of its own, whose `operator ()` is its function (see [Callable Objects](#callable-objects)).  Untyped parameters make it generic, and packs work.  `unsafe function( … )` is an unsafe lambda.  Its type's name is `lambda at line N`
* A lambda captures the variables of the function it is in that its body names: local variables, parameters, `foreach` elements, `self` and `self`'s members.  It refers to them, so while that function runs, the lambda and the function use the same variable: a change made by either is seen by both
* While a function uses an object, a lambda it was given cannot change that object: neither the one the function is called on, as in `h.each( f )`, nor a `mutable` argument, as in `Update( h, f )` or `a.sort( f )`.  It could free what the function is using, so it is a compile error, even when the function would not mind.  Note what to change, and change it after the call
* A local `const` the body names is not captured, as its value is known when compiling
* A lambda without captures has zero bytes of inline storage. A lambda with captures stores references while it borrows the variables and owns their storage when it keeps them.
* A copy of a lambda has its own copy of each variable, made when it is copied.  A lambda that leaves the function, whether returned or kept by a function it was given to, always has its own variables, so no lambda refers to a function that has ended
* A lambda that is returned, kept in a `var`, or given to a function that keeps it, takes a class or array variable with it when that is a local variable or parameter that nothing else uses from there on.  The variable is moved into the lambda, as it would be into another variable, and is destroyed with it.  That is how a lambda can have an object that cannot be copied, such as a `File`:

```basic
function Logger( path as String )
	var log = std.io.open_write( path )
	return function( text as String ) log.write_line( text )     ' the file is now the lambda's
endfunction
```

* A lambda with an object that cannot be copied can only be moved itself.  When it refers to one that it was not given, because the function or another lambda still uses it, the lambda cannot leave the function, which is a compile error
* In a member function, a lambda can call the class's member functions by name, as the function can: `Total( )` is `self.Total( )`, and captures `self`
* A lambda that changes `self` or a member of `self` cannot be copied or returned, as a copy of it could only read its copies of them
* A lambda that changes a variable counts as changing it wherever it is passed or called, so a read-only argument that is that variable is a copy, as it is when the same variable is also a `mutable` argument
* Otherwise a variable a lambda captures is not moved from, as the lambda refers to it.  A lambda that captures variables cannot be thrown

```basic
function Each( values, f )
	foreach v in values
		f( v )
	next
endfunction

function MakeCounter( )
	var count = 0
	return function( ) as Int64      ' the copy returned has its own count
		count = count + 1
		return count
	endfunction
endfunction

function Main( ) as Int32
	var total = 0
	Each( { 1, 2, 3 }, function( v ) total = total + v )
	std.io.println( total )                                 ' 6
	var limit = 3
	var below = function( v ) v < limit
	limit = 10
	std.io.println( below( 5 ) )                            ' true: it sees limit change
	var counter = MakeCounter( )
	counter( )
	std.io.println( counter( ) )                            ' 2
	return 0
endfunction
```

## std.Function
Each lambda has a type of its own, so two different ones cannot be in the same array.  `std.Function( of function( parameters ) {as Type} )` holds any callable of one signature: a lambda, a function's name, or an object of a class with `operator ()`.

```basic
alias Handler = std.Function( of function( Int64 ) as Int64 )

function Half( x as Int64 ) as Int64
	return x / 2
endfunction

function Main( ) as Int32
	var offset = 100
	var handlers as Handler[]
	handlers.append( function( x ) x + offset )
	handlers.append( Half )

	foreach handler in handlers
		std.io.println( "{}", handler( 8 ) )                 ' 108, then 4
	next
	return 0
endfunction
```

* A signature gives types without names, and `mutable` after one that the callable changes: `function( String mutable )`.  As in a call, a parameter of the callable can be wider than the signature's, and its result narrower: `function( Int8 ) as Int64` can hold a function that takes an `Int64` and gives an `Int8`.  A `mutable` parameter must be the signature's type exactly, and `mutable` in both
* A callable is made into a `std.Function` where one is wanted: a variable, parameter or result of that type, an array's element, or `Handler( callable )`
* It owns what it holds.  A lambda takes its variables with it, as when a function keeps one, and copying a `std.Function` copies what it holds
* One made with nothing, such as `var f as Handler`, is empty.  `has_value( )` is `false`, and calling it stops the program
* Calling one checks the `pre` of what it holds, and a failure says where the `std.Function` was called
* What calling one can change or throw is what any callable made into its signature can, so the rules for lambdas still apply: one that changes an array cannot be called through while the array is in use
* It cannot hold a lambda that cannot be copied, or an object whose `operator ()` changes it.  It cannot be a constant, or be sent to a task

## Dispatch Tables
`std.make_dispatch_table( h0, h1, ... )` and `std.make_dispatch_table_with_default( fallback, h0, h1, ... )` build a local, hygienic computed-goto dispatch table from `macro(...) ... endmacro` lambdas.  Calling `d( index )` or `d( index, args... )` lowers to a static `blockaddress` jump table and LLVM `indirectbr` with every handler macro expanded inline into its own basic block:

```basic
function RunVM( code as UInt8[] ) as Int64
	var pc = 0
	var acc = 0
	var d = std.make_dispatch_table_with_default(
		macro( ) as Boolean
			return false          ' unknown opcode halts
		endmacro,
		macro( ) as Boolean
			acc = acc + 1
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			acc = acc - 1
			pc = pc + 1
			return true
		endmacro
	)
	while d( code[pc] )
	wend
	return acc
endfunction
```

### What Is Supported
* **Positional `0..N-1` indexing**: `index` may be any signed or unsigned integer (`Int8`..`Int128`, `UInt8`..`UInt128`) or a contiguous `enum` whose enumerators are `0..M-1`.  Without a default handler, `M` must be `<= N`.
* **Bounds checking and fallback**:
  * `std.make_dispatch_table` traps with a precondition violation (`dispatch.index`) when `index < 0` or `index >= N`.  The check lives in the caller's context, so LLVM elides it when provably in range (e.g., `code[pc] & ( 3 as UInt8 )` for 4 handlers, or `UInt8` for 256 handlers).
  * `std.make_dispatch_table_with_default( fallback, h0, h1, ... )` branches out-of-range indices to `fallback` instead of trapping.  `fallback` takes the same forwarded arguments and returns the same type as the positional handlers.
* **Uniform handler signatures**: All handlers in a dispatch call (including the default handler, if any) must resolve to the exact same parameter types, `mutable` qualifiers, and return type (all void, or all the same scalar or object type `T`).  `return` inside a handler exits only that handler invocation, preserving macro hygiene; locals created inside a handler are destroyed before dispatching to the next handler.
* **Forwarded arguments**: `d( index, arg1, arg2, ... )` evaluates `arg1, arg2, ...` once before branching (applying built-in widening and user-defined implicit `operator as` conversions once) and forwards them to the selected handler.  `mutable` parameters and untyped/generic macro parameters are supported.
* **Per-handler `indirectbr` loop lowering**: When `d( ... )` is the sole body statement of `while cond ... wend` or `loop ... endloop`, or the condition of an empty-body `while d( ... ) wend` (with `Boolean`-returning handlers), the compiler emits an independent `indirectbr` at the end of every handler block — matching GCC's computed-goto codegen so each opcode gets its own indirect branch predictor slot.  A halt arm (`running = false` or `return false`) constant-folds directly to the loop exit.
* **Captures, `self`, exceptions, and nesting**: Handlers capture enclosing locals and `self` by reference without heap allocation.  Throwing from a handler inside `try`..`catch` runs normal RAII cleanup.  Dispatch tables may be nested (including nested dispatch loops), placed inside named `macro` functions, or passed as read-only parameters to non-escaping generic helper functions.

### Boundaries and What Is Not Supported
* **`macro` lambdas only**: Every handler must be a `macro(...) ... endmacro` lambda (inline or a local macro variable).  Regular `function(...)` lambdas, named functions, and callable class objects are rejected.  `std.make_dispatch_table` requires at least 1 handler; `std.make_dispatch_table_with_default` requires a fallback plus at least 1 positional handler.
* **Non-escaping and non-copyable**: Because jump tables hold function-local `blockaddress` targets and borrow captured locals, a dispatch table cannot be copied, returned from a function, declared `const`, thrown, or stored in a `std.Box`, array, or escaping class.  It can only be created inside a function.
* **No sparse/non-contiguous `enum` keys**: Enum indices must have contiguous values `0..M-1` (use `switch` for sparse keys or strings).
* **No `tail_return` or `std.optimization.inline`/`noinline`**: `tail_return d( ... )` and `std.optimization.inline( d( ... ) )` / `noinline( d( ... ) )` are compile errors, since a dispatch table expands via `indirectbr` rather than a call.
* **Very large tables (`N >= 256`) in loops**: Per-handler `indirectbr` creates $O(N^2)$ CFG edges in LLVM IR inside a dispatch loop; for very large handler counts, keep handler bodies lean or prefer `tail_return` if compile time becomes noticeable.
