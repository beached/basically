# Classes, Namespaces, and Libraries

[← Back to README](../readme.md)

## Contents

- [Classes](#classes)
- [Identifier aliases](#identifier-aliases)
  - [Generic aliases](#generic-aliases)
  - [Aliases in classes](#aliases-in-classes)
- [Namespaces](#namespaces)
- [Libraries](#libraries)
  - [Standard Library](#standard-library)

---

## Classes
* Classes can contain `FUNCTIONS` and variables
* `class identifier`...{Variables}...{BODY}...`endclass`
* Class member variables are always typed
* A class can also have `const`s and [`alias`es](#aliases-in-classes)
* Class functions with the same identifier as the type are constructors
  * `Point( 1, 2 )` makes a `Point`.  The member variables' initializers run first, in declaration order, then the constructor
  * A class that declares no constructors gets an implicit constructor that takes no arguments.  If it is not a `layout union`, has at least one member variable, and all of its member variables are `public`, it also gets an implicit memberwise constructor taking one argument per member in declaration order (initializing `readonly` members as well).  This implicit memberwise constructor does not participate in `as` conversions.  A class that declares any constructor has only those
  * `var p as Point`, and a member variable with no initializer, use the constructor that takes no arguments; it is an error when there is none
  * Copying always copies each member variable, and runs no other code, so `Point( p )` is always a copy.  Moving an object copies its bytes and runs no code
  * A class that holds a `Handle`, or a member or array of a class that cannot be copied, can only be moved (see [Value and Lifetime Model](language.md#value-and-lifetime-model)).  A copy that is not a move is a compile error that says why the value is not moved, e.g. it is used again later, or it is a member.  Read-only and `mutable` parameters, `foreach` over an array of them, `pop` and `take` need no copy
  * Such a class can allow copies with a copy constructor, an `unsafe` constructor that takes just the class, e.g. `unsafe function File( other as File )`.  It copies what the `Handle` refers to, or is how a class whose `Handle` is not its own says it can be copied.  Only such a class has one
  * Assigning to an object builds the new value first, then destroys the old one and moves the new one in, so `p = p` is safe
* To refer to an objects member variables/functions use the dot notation
e.g
`my_obj.x = 5`
* To refer to current class members use `self`.  `self` follows the parameter rules: a function that does not change any members sees `self` as read-only
* Inside a class's functions, a member's name on its own is that member of `self`, unless a variable or parameter has the same name.  A member function's name on its own calls it on `self`
* Members are `public` by default.  `private` before a member variable or function makes it accessible only to the class's own functions, and to the lambdas written in them.  `public` can be stated explicitly. The modifier applies only to the declaration it precedes
  e.g. `private var x = Int32()`, `public function size() as Int64`
* `private cache var` declares a cache: a member that remembers what can be worked out again from the others, such as a count.  Changing a cache does not change its object, so a function that only changes caches can be called on a read-only object, and a read-only parameter it is called on is not copied.  A cache must be `private`.  It is copied with its object, and (like other `private` members) is left out of reflection-based formatting outside the class
* `readonly var` (or `public readonly var` / `private readonly var`) declares a read-only member variable.  It can be initialized by its initializer and mutated on `self` inside the class's constructors, and cannot be mutated afterwards.  A member variable cannot be both `cache` and `readonly`
* Code needed to cleanup after the class goes into a parameterless function that is named after the class identifier prefixed with a `~`.  An exception that escapes a destructor terminates the program
* There is no inheritance and there are no static members
* A class cannot contain itself, directly or through other classes.  An array of it is allowed, e.g. `var children as Node[]` in `class Node`, as the array's elements are on the heap.  Recursive data uses arrays
* How a class's member variables are put in memory is unspecified, so the compiler can choose what is best with its knowledge of the whole program.  Safe code cannot observe it, and `std.refl.members( T )` gives them in declaration order whatever the memory
  * A class with no member variables has zero bytes of inline storage. A fixed array of such objects also has zero bytes of element storage. A dynamic array of them, of any size or number of dimensions, allocates no element storage, including when it grows or is copied. The array itself still has its size and other bookkeeping. Zero-sized objects have no distinct-address guarantee. An explicitly aligned local can affect stack padding while its type keeps the same size.
* `class Name layout c` gives a class the memory of a C struct instead, for foreign code (see [Foreign Function Interface](ffi-and-unsafe.md#foreign-function-interface))
* `class Name layout union` puts its member variables all at the same place (see [Unions](ffi-and-unsafe.md#unions))
* Default text formatting for `std.format` and `std.io.print` is written once, in the prelude, using reflection over a class's members unless the class defines `operator as String`.  Classes do not have an automatic `as String` conversion or default `operator =`

Class example

```basic
class Point
  ' Variables 
  var x = Float64()
  var y = 0.0
  
  ' Class body
  function Point()
    ' One can optionally do things in the default ctor here.
  endfunction
  
  function ~Point()
    ' Put class cleanup here
  endfunction
  
  function Point( x, y )
    self.x = x as Float64
    self.y = y as Float64 
  endfunction
endclass
```

Here is a class with 2 members `x` and `y`. The constructor is generic and tries to convert the parameters to `Float64`

## Identifier aliases
One can create an alias of a type, a function or a namespace via the `alias` keyword
* `alias new_name = old_name`, e.g. `alias File = std.io.File`, `alias read_text = std.io.read_text` or `alias io = std.io`
* An alias of a type or a function lasts to the end of the block it is in, or is global at the top level.  An alias of a namespace can only be at the top level, and lasts to the end of the source
* A name can only be declared once in a block or at the top level, so an alias cannot have the name of another alias, variable, `const`, type or function there.  A block inside can declare the name again
* An alias of a class also reads its `const`s: after `alias Flag = shapes.Flag`, `Flag.limit` is `shapes.Flag.limit`
* At the top level, an alias can name another only when that one is written before it in the same file, or is in an imported library or the prelude.  It cannot name one in another file of the same program or library

### Packs of Types

The last name in a class's `( of ... )` can be `...Ts`, which stands for any number of types, and one member can be written `var items as ...Ts`, a member for each of them:

```basic
class Tuple( of ...Ts )
	var items as ...Ts
endclass
```

* In the class, `items` is used as a [pack](functions-and-operators.md#packs) is: `foreach item in items`, `items.size( )` and passing it on as `...items`
* Outside, `t[0]` is the first element. The index has to be a constant, as each element has its own type. Reading one gives a copy, so changing what is read does not change the object; `t[0] = value` and `t[0] += value` do. A class with its own `operator []` has that instead
* With no constructor, such a class is made with all of its elements: `std.Tuple( of Int64, String )( 1, "a" )`. The types are not worked out from the arguments
* A `customizable class` cannot have a pack

`import std.tuple` gives `std.Tuple( of ...Ts )`, which also has `size( )`, `get( 0 )`, `set( 0, value )` and a text form such as `(1, a)`. A `get` or `set` with an index that is not a constant stops the program, with a warning when compiling.

### Generic aliases
An alias of a type can take types, and numbers, in `( of ... )`, as a generic class does:

```
alias Grid( of T ) = T[][]
alias Table( of V ) = std.HashMap( of String, V )
alias Vector( of N as Int64 const ) = Float64[const N]

function total( of T )( grid as Grid( of T ) ) as T
```

* `Grid( of Int64 )` is the same type as `Int64[][]`, not a new one, and can be used wherever a type is written, including to make one: `Table( of Int64 )( )`
* A function's types are worked out through it: `total` takes any `T[][]`, and `T` is its element type
* Every name in `( of ... )` has to be used on the right side
* It has to be at the top level or in a namespace, not in a block or a class, and it can only be an alias of a type
* The right side is checked where it is used, so a mistake in one that is never used is not found
* One that only renames, with the same names in the same order on both sides, such as `alias Holder( of T ) = shapes.Holder( of T )`, is the class by another name. It works everywhere the class does, including `Holder.limit`, `std.refl.is_instantiation_of( x, Holder )` and `customize( of V ) Point( of Holder( of V ) )`, and errors name the class

### Aliases in classes
A class can have aliases of types.  They are for what else the class is used with, so that generic code can ask a type for it:
```basic
class Stack( of T )
  alias Element = T
  private alias Items = Element[]

  private var items as Items

  function push( x as Element )
    items.append( x )
  endfunction
endclass

class Celsius
  alias Element = Float64
endclass

function Zero( T as Type const ) as T.Element
  return T.Element( )
endfunction

function Main( ) as Int32
  var x = Stack( of Int64 ).Element( 5 )      ' an Int64
  var y as Celsius.Element                    ' a Float64
  std.io.println( "{} {} {}", x, y, Zero( Stack( of Int32 ) ) )     ' 5 0.0 0
  return 0
endfunction
```
* In the class, and in lambdas in it, an alias is used by its name.  Elsewhere it is `Class.Name`, `T.Name` for a type parameter `T`, or `Stack( of Int64 ).Name` for a generic class, whose aliases can be different for each set of types.  An alias of the class works too: after `alias Numbers = Stack( of Int64 )`, `Numbers.Element` is `Int64`
* When what it stands for is a class, its aliases can follow: `T.Rules.Duration`
* After `as` in an expression, `Class.Name` works but `Numbers.Element` and `Stack( of Int64 ).Element` do not, as `x as Type.member` is a member of the converted value.  Use another alias, or `Stack( of Int64 ).Element( x )`
* It can use names that are declared after it, but cannot stand for itself
* `private alias` is only for the class.  Nothing else in the class can have the alias's name
* It can only be an alias of a type, not of a function or a namespace
* `std.refl.is_valid( std.refl.value( T.Element ) )` is whether a type has one

## Namespaces
Namespaces organize code.  A namespace's name is a prefix of the names declared in it, separated by `.`
* `namespace name` ... `endnamespace`, at the top level or inside another namespace.  The name can be dotted, e.g. `namespace std.io`, which is the same as `namespace io` inside `namespace std`
* A namespace can be opened more than once, in more than one place, each adding to it
* It can hold `class`, `enum`, `function`, `declare`, `const`, `alias` and other namespaces.  An `operator` must be global or in a class, as operators are found by their name and the types they are used with
* Outside its namespace, a name is used by its full name, e.g. `std.io.File`, unless an `alias` gives it a shorter one.  Inside, it can be used on its own: a name is looked for among the variables and class members, then in the namespace it is used in, then in each one around that, and last outside them all.  There is no lookup of names by the types of the arguments
* `global.Name` starts at the top level, so it gets past a nearer `Name`, whether that is in a namespace, a class member or a variable.  `global.shapes.Point` follows the path from the top
* The global types of the standard library, such as `String` and `Optional`, are `std.String` and `std.Optional` with a global alias, so both names work
* A namespace's name is not a value, and cannot be used on its own
* A `lib` function declared in a namespace is called by its full name, e.g. `clib.abs( x )`, but the C function it calls keeps its own name, `abs`, or the one given with `alias "c_name"`

```basic
namespace geometry
  class Point
    var x = 0.0
    var y = 0.0
  endclass

  function Width( a as Point, b as Point ) as Float64
    return b.x - a.x
  endfunction
endnamespace

alias Point = geometry.Point

function Main( ) as Int32
  var a as Point
  var b as geometry.Point
  return geometry.Width( a, b ) as Int32
endfunction
```

## Libraries
A library is source that programs share.  `import name` at the start of a file, before everything else, lets that file use it

```basic
' shapes/shapes.bas
namespace shapes
  function area( side as Float64 ) as Float64
    return square( side )
  endfunction

  private function square( x as Float64 ) as Float64
    return x * x
  endfunction
endnamespace
```

```basic
' main.bas
import shapes

function Main( ) as Int32
  std.io.println( shapes.area( 2.0 ) )     ' 4.0
  return 0
endfunction
```

The directory says what is loaded, and the code says what it is called. So a library can be arranged in files and directories without changing any name, and the standard library follows the same rules as any other

* A library is a directory, and every `.bas` file in it, and in the directories in it, is part of it. A file by itself cannot be imported.  `import shapes` finds the directory `shapes`, and `import art.shapes` the directory `art/shapes`. It looks in the directory of what has the `import` when that is a directory, beside it, where the library it is part of was found, then in each directory given with `-I`, and then in `lib/basically/libraries` where the compiler is installed. A program can be a file or a directory: `basically my_program/` makes `my_program`, or `my_program.out` when that is the directory itself. A directory program is only the files directly in it
* A library's directory is named as it is imported, so its name has to be a [name](language.md): letters, digits, combining marks and `_` of any script, not starting with a digit or a mark, and not a keyword.  `my_lib` and `café` can be imported, `my-lib`, `my lib`, `1st` and `if` cannot. Names are case sensitive, and should be written in composed (NFC) form, as they are in source. The files inside a directory can have any name that ends in `.bas`
* The files of a directory see all of each other's names. A library also imports the libraries in the directories in it, so `import art` gives everything that `import art.shapes` does. One that needs the names of the directory it is in, or of one beside it, has to import that. An `import` and an `alias` of a namespace are only for the file they are in
* A library's code chooses its namespaces, and many libraries can add to one, as can the program. A file uses the names of only those it imports. Names have to differ: two libraries that are both used cannot declare the same one. Everything in a library is in a namespace, other than an `operator`, or an `alias` of a namespace. By convention, what is in a namespace named `private`, such as `shapes.private`, is not for others to use
* `private` before a `function`, `class`, `enum`, `const`, `alias` or `declare` in a namespace keeps it to that namespace: only code in it, or in a namespace inside it, can use it, whichever file or library that code is in. So adding to a namespace gives access to what is `private` there. At the top level, outside any namespace, it has no effect. Functions of one name are either all `private` or none are
* Visibility depends on the namespace, never on the library. A namespace named `private` is enough where a convention will do: a program that uses one anyway takes the risk that it changes
* A library sees only itself, what it imports, and the prelude, never the names of the program that uses it.  What it imports is not passed on: a program that wants to use that has to import it too
* An `operator` in a library needs a parameter of one of the library's own types, as operators have no namespace
* Libraries cannot import each other in a circle
* A library's functions that a program does not use are not checked, other than the member functions of classes that are not generic. Compiling the library by itself, e.g. `basically -c shapes/`, checks all but unused generic ones
* A C library that a library uses with `lib` is linked into programs that use it

### Standard Library
`namespace std` is always there, apart from these parts of it, which a file that uses them has to import:

| Import                  | What it has                                                                                               |
|-------------------------|-----------------------------------------------------------------------------------------------------------|
| `import std.json`       | [`std.json`](json.md), and `std.json_date`, `std.json_time_zone`, `std.json_bigint` and `std.json_bitset` |
| `import std.fs`         | [Paths, and the files and directories they name](stdlib.md#paths)                                         |
| `import std.hash_map`   | [`std.HashMap`, `std.HashSet`](stdlib.md#hash-maps) and `std.Entry`                                       |
| `import std.tuple`      | [`std.Tuple( of ...Ts )`](#packs-of-types), a value of each of any number of types                        |
| `import std.task`       | [`std.task`](tasks.md#tasks) and global `std.Task( of T )`                                                |
| `import std.channel`    | [`std.channel`](tasks.md#channels): queues that pass values between tasks                                 |
| `import std.time`       | [`std.time`](time.md#time)                                                                                |
| `import std.calendar`   | [`std.calendar`](time.md#calendar)                                                                        |
| `import std.time_zone`  | [`std.time_zone`](time.md#time-zones)                                                                     |
| `import std.bitset`     | [`std.Bitset`](stdlib.md#bitsets) and `std.is_unsigned_integer`                                           |
| `import std.signal`     | [`std.signal`](signals.md)                                                                                |
| `import std.char8_view` | `std.Char8View`                                                                                           |
| `import std.algorithm`  | [`std.algorithm`](stdlib.md#algorithms)                                                                   |
| `import std.bigint`     | [`std.BigInt`](stdlib.md#big-integers)                                                                    |

* Names do not change: after `import std.hash_map` it is `std.HashMap`.  Using one without the import is a compile error that says what to import
* They come with the compiler, so a file or `-I` cannot replace them.  `--std-dir` [reads them from another directory](compiling.md)
* They are the directories of that directory, and follow the rules of other libraries: `name/` is `import std.name`. A name cannot have a dot
* For the error when one is not imported, a library whose names are not under `std.name` says what it has in one of the first comments of a file, `' PROVIDES: std.HashMap std.HashSet`
* Only the standard library can add names to `namespace std`, use names that start with `__`, or use the compiler's own intrinsics.  Any program can `declare` [LLVM's](ffi-and-unsafe.md#llvm-intrinsics)
