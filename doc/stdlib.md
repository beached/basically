# Core and Standard Library

[← Back to README](../readme.md)

## Contents

- [Core and Standard Library](#core-and-standard-library)
  - [Formatting](#formatting)
  - [Swapping and Taking Values](#swapping-and-taking-values)
  - [Char8 Views](#char8-views)
  - [Views of Bytes](#views-of-bytes)
  - [Optional Values](#optional-values)
  - [Boxes](#boxes)
  - [Bitsets](#bitsets)
  - [Hash Maps](#hash-maps)
  - [Algorithms](#algorithms)
  - [Big Integers](#big-integers)
  - [Binary Serialization](#binary-serialization)
  - [Numbers from Text](#numbers-from-text)
  - [Numbers to Text and Decimal](#numbers-to-text-and-decimal)
  - [Benchmarks](#benchmarks)
- [Files](#files)
- [Paths](#paths)
  - [Sinks, Sources and Nullable Types](#sinks-sources-and-nullable-types)

---

## Core and Standard Library
* As much of the language as possible is written in Basically.  The compiler provides a small core, and everything else is defined in the prelude, `lib/prelude/*.bas`, which is parsed before user code, and in the [libraries](classes-and-modules.md#standard-library) in `lib/std`, which are parsed when they are imported
* The core is: the primitive types and their operations, `loop`/`break`/`if`/`return`/`try`/`throw` and calls, object lifetime and destructors, arrays and the heap memory they own, termination on bugs, and reflection.  `String` is written in the prelude on top of arrays.  Other control flow is lowered to the core
* The compiler sees the whole program, so code in the prelude is inlined and optimized like any other code
* Input and output, such as printing and files, are written in Basically in the prelude, using FFI
* Tasks, channels and signals are written in Basically too, over the threads of the operating system, so compiled programs need no C++ library
  * `take( value mutable )` moves a value out of a variable, member or element, leaving the default value of its type, e.g. an empty array or a null `Handle`.  `std.swap( a mutable, b mutable )` (also available as `swap( a, b )`) exchanges two values: if a class defines `function swap( other as T mutable )`, `std.swap` calls `a.swap( b )`; otherwise it moves their storage without copying, so it works for classes that cannot be copied and for elements of a `MutableView`
  * `std.make_dispatch_table( h0, h1, ... )` and `std.make_dispatch_table_with_default( fallback, h0, h1, ... )` build a local, non-escaping computed-goto (`indirectbr`) dispatch table from `macro(...) ... endmacro` lambdas, indexed by integer or contiguous `enum` (`0..N-1`) with optional forwarded arguments and per-handler dispatch in `while`/`loop` loops (see [Dispatch Tables](functions-and-operators.md#dispatch-tables))
  * `std.io.print( value )` writes the text of a value to standard output as it is, and `std.io.println( value )` follows it with a new line.  `std.io.println( )` writes just a new line.  They do not keep anything in a buffer, so nothing is lost if the program ends abruptly
  * With more than one argument, the first is a format: `std.io.print( format, ... )` writes `std.format( format, ... )`, and `std.io.println` the same with a new line (see [Formatting](#formatting)).  With one argument nothing is formatted, so printing text that has `{` in it prints it as it is
  * `std.io.dump( sep, ...args )` writes the text of each of `args`, as `{}` gives it, with `sep`, a `String`, between them, and `std.io.dumpln` follows that with a new line.  `sep` is not a format.  `std.io.dumpln( ", ", 1, 2, 3 )` writes `1, 2, 3`.  With no `args`, nothing is written but `dumpln`'s new line
  * `std.io.print_error( text as String )` writes `text` and a new line to standard error.  `std.io.read_line( )` gives the next line of standard input; it reads one unit at a time, so it never takes more than the line

### Formatting
* `std.format( format as String, ...args ) as String` gives `format` with each `{}` replaced by the text of the next argument, and each `{n}` by the text of argument `n`, counting from 0.  `{{` and `}}` are `{` and `}`.  Arguments do not all need to be used
* A `{` that does not end with `}`, an index past the last argument, a spec that is not one, or a `}` on its own is a precondition violation
* A spec after a `:` lays the text out, as in C++, Rust and Python: `{index:[[fill]align][+][#][0][width][.precision][type]}`, e.g. `{:>8}`, `{:*^10}`, `{:08.3}` or `{1:#x}`
  * `width` is the least number of `Char`s, filled with `fill`, a space unless one is given.  `<`, `>` and `^` put the text on the left, right or in the middle.  Numbers go to the right unless the spec says otherwise, and anything else to the left
  * `+` puts a `+` before a number that is not negative.  `0` puts zeros between a number's sign and its digits, up to the width
  * `.precision` is the number of digits after the point of a float, and the most `Char`s of anything else that is not a number.  An integer has none
  * The type is `x`, `X`, `o` or `b` for an integer in hexadecimal, upper case hexadecimal, octal or binary, which `#` begins with `0x`, `0X`, `0o` or `0b`.  A negative integer is a `-` and its magnitude.  `e` is a float in scientific notation, e.g. `1.234e+03`
  * Without a precision or type, a float is the shortest text that reads back as it, as its `as String` is
  * In place of all but the fill, alignment and width, a spec can have a pattern, which starts with a `%`: `{:%Y-%m-%d}`, `{:>12%d %b}`.  It is for [dates and times](time.md#patterns-for-dates-and-times), and any class with a `format( pattern as String ) as String`, which is given the text from the `%` to the `}`
  * A spec that does not apply to the value, such as `{:.2}` of an integer or `{:x}` of text, is a precondition violation
* When the format is one the compiler can work out, a literal or a `String` constant, `std.format`, `std.io.print` and `std.io.println` check it when compiling: each of the mistakes above is a compile error that says which `{}` and argument it is.  The format is a `const` parameter, so the prelude parses and checks it with [compile-time evaluation](compile-time-and-generics.md#compile-time-evaluation), and the program uses the parsed format.  A format made when the program runs is parsed and checked then
* The text of a value is:
  * its `as String`, when it has one: numbers, `Boolean`, `String`, vectors, and a class with `operator as String`, which lets a class choose its own text
  * for an array, its elements' texts, e.g. `{1, 2, 3}`
  * for a container, a class with `size( )` and an `operator []` that takes an index, its elements' texts the same way
  * for any other class, its public member variables' texts, by reflection, e.g. `Point { x = 1, y = 2.5 }`.  Members that are classes or arrays are shown the same way
  * a `Byte`'s two hex digits, e.g. `0a`, so a `Byte[]` is `{68, c3, a9}`.  It is not taken to be text; use `bytes as String` for that
  * otherwise its type's name, e.g. `<Handle>`

```basic
class Point
	var x = 1
	var y = 2.5
endclass

class Money
	var cents = 1234

	operator as String
		return "$" + ( cents / 100 ) as String + "." + ( cents % 100 ) as String
	endoperator
endclass

function Main( ) as Int32
	std.io.println( "{} + {} = {}", 1, 2, 3 )                 ' 1 + 2 = 3
	std.io.println( "{1} before {0}", "a", "b" )              ' b before a
	std.io.println( "{} costs {}", Point( ), Money( ) )       ' Point { x = 1, y = 2.5 } costs $12.34
	std.io.println( "[{:>6}] [{:*^7}] [{:08.3}]", 42, "mid", -3.14159 )   ' [    42] [**mid**] [-003.142]
	std.io.println( "{:#x} {:b} {:.2e}", 255, 5, 1234.5 )     ' 0xff 101 1.23e+03
	var text = std.format( "{{{}}}", { 1, 2 } )               ' {{1, 2}}
	std.io.print( text )
	std.io.println( )
	return 0
endfunction
```

### Interpolated Strings
`$"..."` is a `String` with expressions written where their text goes.  It is `std.format`, so `$"{name} is {age:>3}"` is `std.format( "{} is {:>3}", name, age )`

```basic
var name = "Ann"
var total = 10.0
var count = 4
std.io.println( $"{name} averages {total / count as Float64:.3}" )
std.io.println( $"{{braces}} and {{{count}}}" )      ' {braces} and {4}
```

* Each `{}` has an expression, any expression, including string literals and other `$"..."`, without escaping their quotes: `$"{ages["Ann"]}"`
* A `:` that is not inside brackets or quotes ends the expression and starts its spec, as in [Formatting](#formatting).  Put an expression that uses an operator with a `:` in parentheses, e.g. `{(a : b):>8}`
* `{{` and `}}` are `{` and `}`.  So a `{}` whose expression starts with a `{`, as an array literal does, needs a space: `{ {1, 2}[0] }`
* The expressions are evaluated from left to right, once each
* A `{}` and its spec are on one line, and cannot have a comment, as a `'` would hide the `}`.  Comments after the code, and a `'` in the text or in a string inside the braces, are as usual:

  ```basic
  std.io.println( $"{name}" )          ' fine
  std.io.println( $"it's {name}" )     ' fine
  std.io.println( $"{"it's"}" )        ' fine
  std.io.println( $"{name ' who}" )    ' error: A {...} in $"..." cannot have a comment
  ```
* The spec is checked when compiling.  An empty `{}`, or a `}` on its own, is a compile error
* `std.io.println( $"..." )` prints the result as it is, so a `{` in one of the values is not read as a format
* `$` directly before a `"` always starts an interpolated string, so an `operator` cannot have a `$` in its name
* There is no raw form of an interpolated string

See [examples/interpolated_strings.bas](../examples/interpolated_strings.bas) for a whole program.

### Swapping and Taking Values

Two functions move values without copying them. Both work on any type, including ones that cannot be copied, and need no `import`

```basic
std.swap( a, b )                  ' a and b exchange values
var batch = std.take( pending )   ' pending is left with the default value of its type
```

* `std.swap( a, b )` exchanges two values of the same type. A class with a `swap` method, `a.swap( b )`, is exchanged by that method
* `std.take( value )` gives the value and leaves `value` with its type's default, e.g. an empty array or a null `Handle`. It can move out of what is otherwise never moved, such as a member variable or an element of an array
* Some types also have a method of their own called `take`, such as [`Optional`](#optional-values)'s, which does this for what they hold
* The [`swap_and_take` example](../examples/swap_and_take.bas) sorts with one and hands over a batch with the other

### Char8 Views

`import std.char8_view` gives `std.Char8View`, a read only view of `Char8` units, with searching, splitting, trimming and number parsing. It copies nothing

```basic
var a = std.Char8View( text )         ' or text.char8_view( )
var b = std.Char8View( bytes )        ' bytes is Byte[] or a View( of Byte[] )
var c = std.Char8View( bytes, 4, 8 )  ' 8 units, from index 4
```

* It can be made from a `String`, or from a 1-D array, fixed array or view of `Char8` or `Byte`. A `Byte` is read as the unit with the same value
* The units need not be valid UTF-8. Converting a view to a `String`, `view as String`, checks them, and units that are not are a precondition violation
* What it views cannot be changed while it is used, as for other views

### Views of Bytes

`std.as_bytes( value )` gives the bytes a value is made of as a `View( of Byte[] )`, without copying them. It needs no `import`

```basic
var a = std.as_bytes( text )      ' the UTF-8 of a String
var b = std.as_bytes( number )    ' the 8 bytes of an Int64
```

* It takes numbers, `Boolean`, `Byte`, `Char8` and `CodePoint`, arrays and views of them, `String` and `std.Char8View`. A class is not one, as its bytes include what is not part of its value
* What is wider than a byte is in the machine's own byte order, so it is not a format to write files or send messages in
* The value has to be stored, not a temporary, and cannot be changed while the view of it is used, as for other views. The view is read only

### Optional Values
`Optional( of T )` holds a `T`, or nothing.  It is in the prelude, and an ordinary [generic class](compile-time-and-generics.md#generic-classes) to a program:
```basic
function Find( values as String[], wanted as String ) as Optional( of Int64 )
	for i = 0 to values.size( )
		if values[i] = wanted then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function Main( ) as Int32
	var where_is = Find( { "Bob", "Ann" }, "Ann" )
	if where_is.has_value( ) then
		std.io.println( where_is.value( ) )     ' 1
	endif
	return 0
endfunction
```

| Function | Description |
|----------|-------------|
| `Optional( of T )( )` | Nothing, which is also what a `var` of the type starts as |
| `Optional( of T )( value )`, `std.some( value )` | One that has the value.  `std.some` works the type out |
| `o.has_value( )` | Whether there is a value |
| `o.value( )` | A copy of the value.  With none, it is a precondition violation |
| `o.value_or( fallback )` | A copy of the value, or `fallback` when there is none |
| `o.value_or_throw( error )` | A copy of the value.  With none, it throws `error`, which can be of any type (see [Errors](errors.md#errors)).  `error` is made before the call, whether or not it is thrown |
| `o.take( )` | Moves the value out and leaves nothing.  With none, it is a precondition violation.  It works for objects that cannot be copied |
| `o.clear( )` | Destroys the value, if any, and leaves nothing |
| `a = b`, `a <> b` | Two are equal when both have equal values, or neither has one.  For types that have `=` |
| `o as String` | The value's text, or `nothing` |

* The value is held in place, not on the heap.  It is made when one is given, so `T` does not need a constructor that takes no arguments, and only destroyed when there is one
* It can be copied when `T` can, and can be a `const` when `T` can

### Boxes
`std.Box( of T )` is an `Optional( of T )` whose value is on the heap.  It has the same functions (except `value_or_throw`), and `std.box( value )` in place of `std.some( value )`.  It is the size of a pointer, so a class can have a `Box` of itself:
```basic
class Node
	var value = 0
	var rest as std.Box( of Node )

	function Node( value as Int64 )
		self.value = value
	endfunction
endclass

function Main( ) as Int32
	var list as std.Box( of Node )
	for n = 1 to 4
		var node = Node( n )
		node.rest = list
		list = std.box( node )
	next
	while list.has_value( )
		var node = list.take( )
		std.io.println( node.value )     ' 3, 2, 1
		list = node.rest
	wend
	return 0
endfunction
```

* A `Box` owns its value.  Copying it copies the value, and so everything the value has, and it cannot be shared.  A box with nothing in it allocates nothing
* `value( )` is a copy as well, so going through a large structure with it is slow.  `take( )` moves the value out
* Use `Optional` unless the class contains itself, or the value is large and often absent

### Bitsets
After `import std.bitset`, `std.Bitset( of T )` is the bits of an unsigned integer, `UInt8` to `UInt128`, and is the size of one.  Bit 0 is the lowest:
```basic
import std.bitset

function Main( ) as Int32
	var b as std.Bitset( of UInt8 )
	b[7] = true
	b.set_field( 1, 2, 3 )                       ' from bit 1, 2 bits hold the number 3
	std.io.println( "{} {}", b, b.count( ) )     ' 10000110 3
	std.io.println( b.get_field( 1, 2 ) )         ' 3
	return 0
endfunction
```

| Function | Description |
|----------|-------------|
| `std.Bitset( of T )( )`, `std.Bitset( of T )( bits )` | One with no bits set, or with those of a `T` |
| `b[index]`, `b[index] = value` | One bit, as a `Boolean` |
| `b.set_bits( 1, 2, 4 )` | Sets the bits at any number of positions, here giving 22 |
| `b.get_field( first, count )` | The number in the `count` bits that start at bit `first` |
| `b.set_field( first, count, value )` | Puts a number in those bits.  One that does not fit is a precondition violation |
| `b.size( )`, `b.count( )` | How many bits there are, and how many are set |
| `b.any( )`, `b.none( )`, `b.all( )` | Whether any, none or all are set |
| `b.clear( )` | Sets every bit to 0 |
| `b.bits( )` | The bits as a `T` |
| `&` `\|` `^` `!` `=` `<>` | As for `T` |
| `b as String` | The bits as `0`s and `1`s, highest first |

* A bit that does not exist is a precondition violation
* `std.is_unsigned_integer( T )` is the condition on `T`, and can be used in other classes and functions

#### Dynamic Bitsets and Bit Views
`import std.bitset` also provides `std.DynamicBitset` (a dynamically sized bit container), `std.BitView` (a read-only, non-escaping view over an arbitrary bit range), and `std.MutableBitView` (an exclusive writable, non-escaping view over an arbitrary bit range). Bit `0` is the machine LSB of byte/word `0`, and `as String` formats bits in sequence order (bit `0` first).

```basic
import std.bitset

function Main( ) as Int32
	var bs = std.DynamicBitset( "1011001" )
	bs.append_field( 4, &HB as UInt64 )
	std.io.println( "{} ones={}", bs, bs.count_ones( ) )

	var word = &H00FF00FFu
	scope
		var mv = std.MutableBitView( word, 4, 12 )
		mv.flip( )
	endscope
	std.io.println( "{:#x}", word )
	return 0
endfunction
```

* **Explicit view construction only** (no implicit conversions and no methods added to other types):
  * `std.BitView( src [, start [, count]] )` and `std.MutableBitView( src [, start [, count]] )`
  * Qualifying sources: `std.DynamicBitset`, `std.Bitset( of T )`, individual scalars or 1-D arrays/fixed arrays/views (`T`, `T[]`, `T[const N]`, `View( of T[] )`, `MutableView( of T[] )`) where `T` is `Int8`..`Int128`, `UInt8`..`UInt128`, `Byte`, or `Char8`, plus `std.Char8View` (read-only) and existing `BitView` / `MutableBitView`. For `String`, construct a `Char8View` or `Char8[]` first.
  * `BitView` and `MutableBitView` follow the same compile-time non-escaping and borrow-locking rules as `View` and `MutableView`.
* **Container operations (`std.DynamicBitset`)**:
  * Constructors: `DynamicBitset()`, `DynamicBitset( count, initial = false )`, `DynamicBitset( bit_view )`, `DynamicBitset( binary_string )`, `std.dynamic_bitset_from_bytes_le( bytes )`, `std.dynamic_bitset_from_bytes_be( bytes )`
  * Sizing & sequence: `size()`, `is_empty()`, `capacity()`, `reserve( bits )`, `resize( count, fill = false )`, `clear()`, `append( bit )`, `pop()`, `append_bits( src )`, `append_field( count, value )`, `insert( index, bit )`, `remove( index, count = 1 )`, `to_bytes_le()`, `to_bytes_be()`
  * Value bitwise operators: `&`, `|`, `^`, `!`, `<<`, `>>`
* **View slicing (`BitView`, `MutableBitView`)**: `sub_view( pos [, count] )`, `remove_prefix( n = 1 )`, `remove_suffix( n = 1 )`, `pop_front()`, `pop_back()`
* **Shared read operations & algorithms** (`DynamicBitset`, `BitView`, `MutableBitView`):
  * Access & fields: `b[i]`, `front()`, `back()`, `get_field( first, count )`, `get_field_le( first, count )`, `get_field_be( first, count )`
  * Counts & predicates: `count()` / `count_ones()`, `count_zeros()`, `any()`, `none()`, `all()`, `count_leading_zeros()`, `count_leading_ones()`, `count_trailing_zeros()`, `count_trailing_ones()`
  * Searching & iteration: `find_first_one( start = 0 )`, `find_first_zero( start = 0 )`, `find_last_one()`, `find_last_zero()`, `find_run_of_ones( len, start = 0 )`, `find_run_of_zeros( len, start = 0 )`, `find_pattern( pat, start = 0 )`, `each_one( work )`, `each_zero( work )`, `foreach`
  * Succinct indexing: `rank_ones( pos )`, `rank_zeros( pos )`, `select_one( k )`, `select_zero( k )`
  * Set queries & fused popcount: `is_subset_of`, `is_proper_subset_of`, `is_superset_of`, `intersects`, `is_disjoint`, `hamming_distance`, `count_and`, `count_or`, `count_xor`, `count_and_not`, `mismatch`
  * Comparison & hashing: `=`, `<>`, `<=>`, `<`, `<=`, `>`, `>=`, `compare`, `hash()`, `as String`
* **Shared in-place mutations** (`DynamicBitset`, `MutableBitView`):
  * `b[i] = val`, `set( i )`, `reset( i )`, `flip( i )`, `set_bits( ... )`, `set()`, `reset()`, `flip()`, `fill( val )`
  * `set_field( first, count, value )`, `set_field_le( first, count, value )`, `set_field_be( first, count, value )`, `reverse_bytes()`, `reverse_bits_in_bytes()`
  * `and_with`, `or_with`, `xor_with`, `and_not_with`, `copy_from`, `swap_ranges`, `reverse()`, `rotate_left( n )`, `rotate_right( n )`, `shift_left( n )`, `shift_right( n )`, `next_combination()`

### Hash Maps
After `import std.hash_map`, `std.HashMap( of K, V )` finds a value by its key.  `std.HashSet( of T )` is only the keys.  Neither has an order

```basic
import std.hash_map

function Main( ) as Int32
	var ages as std.HashMap( of String, Int64 )
	ages["Ann"] = 41
	ages["Bob"] = 27
	std.io.println( "{} {}", ages["Ann"], ages.value_or( "Cy", 0 ) )     ' 41 0
	ages.update_or_insert( "Bob", 0, function( n as Int64 mutable ) n = n + 1 )
	foreach entry in ages
		std.io.println( "{} is {}", entry.key, entry.value )
	next
	return 0
endfunction
```

| Function | Description |
|----------|-------------|
| `m[key]` | A copy of the key's value.  With no such key, a precondition violation |
| `m[key] = value` | Adds the key, or replaces its value |
| `m.find( key )`, `m.value_or( key, fallback )` | A copy of the value as an `Optional( of V )`, or `fallback` when there is none |
| `m.contains( key )` | Whether the key is there |
| `m.insert( key, value )` | Adds the key unless it is there already.  Gives whether it was added |
| `m.update( key, work )` | Calls `work` with the value, which it can change in place when its parameter is `mutable`.  Gives whether the key is there |
| `m.update_or_insert( key, initial, work )` | The same, after adding the key with `initial` when it is not there |
| `m.remove( key )`, `m.take( key )`, `m.erase_if( pred )` | Removes the key (`remove` gives whether it was there, `take` moves its value out or is a precondition violation). `erase_if` removes every entry where `pred( key, value )` is `true` and returns how many were removed |
| `m.each( work )` | Calls `work` with each key and value, without copying them |
| `m.keys( )`, `m.values( )` | Copies of all of them, as arrays |
| `m.size( )`, `m.is_empty( )`, `m.clear( )` | |
| `m.reserve( count )` | Makes room for `count` keys in all |
| `=` `<>` | Whether both have the same keys with equal values |
| `as String` | Formats as `{k: v, ...}` (or `{v, ...}` for `HashSet`) |

* A `HashSet` has `insert( value )`, `contains`, `remove`, `erase_if`, `each`, `values`, `size`, `is_empty`, `clear`, `reserve`, `=`, `<>`, `as String` and `foreach`
* With `String` keys, `contains`, `find`, `value_or` and `update_or_insert` also take the code units, a `Char8[]` or `Byte[]`, such as a [slice](arrays.md#slices) of a file.  ASCII units are not made into a `String` to look for them, and `update_or_insert` only makes one for a new key.  Units that are not valid UTF-8 are a precondition violation
* A key can be an integer, `Boolean`, `Byte`, `Char8`, `CodePoint`, `Char`, `String`, an `enum`, or a class with an `operator =` and a `hash( ) as UInt64`.  Floats cannot, as `0.0` and `-0.0` are equal and a NaN does not equal itself.  `std.is_hashable( K )` says whether a type has a hash
* Values that are equal must have the same hash.  `std.hash( value )` is the hash of any of those types, or of an array of them, and `std.hash( a, b, … )` of several together:

```basic
class Point
	var x as Int64
	var y as Int64

	function hash( ) as UInt64
		return std.hash( x, y )
	endfunction
endclass

operator =( lhs as Point, rhs as Point ) precedence 10 as Boolean
	return lhs.x = rhs.x and lhs.y = rhs.y
endoperator
```

* The element of a `foreach` is a copy of a key and its value, a `std.Entry( of K, V )`, so it cannot change the map, and both types must be ones that can be copied and made without a value.  `each` has no such limits.  Adding keys in the body can make the loop miss some or visit them twice
* Values that can only be moved can be put in, changed with `update` and moved out with `take`
* Hashes are the same each time a program runs, so someone who chooses the keys can choose ones that are slow to find
* The design is that of Boost's `unordered_flat_map`: keys and values are in one array, in groups of 15 whose hashes are compared at once, and removing a key leaves no marker behind

### Algorithms
After `import std.algorithm`, `std.algorithm` provides generic sequence algorithms that work across dynamic arrays, fixed arrays, `View`, `MutableView` (including subranges and multidimensional row views), `String`, and user containers with `size( )` and `operator []` (plus `operator []=` for mutating algorithms).  In-place algorithms accept either a `MutableView` directly (including rvalues like `a.mutable_view( 1, 4 )`) or a `mutable` container, and use `std.swap` when reordering elements so they support move-only types and custom `.swap( other )` methods.

| Category | Functions |
|----------|-----------|
| Predicates & counting | `all_of( r, pred )`, `any_of( r, pred )`, `none_of( r, pred )`, `count( r, value )`, `count_if( r, pred )` |
| Searching | `find( r, value [, start] )`, `find_if( r, pred [, start] )`, `find_if_not( r, pred [, start] )`, `find_last( r, value )`, `find_last_if( r, pred )`, `find_last_if_not( r, pred )`, `find_first_of( r, needles [, eq] [, start] )`, `contains( r, value )`, `contains_if( r, pred )`, `adjacent_find( r [, eq] )`, `search( haystack, needle [, eq] )`, `find_end( haystack, needle [, eq] )`, `starts_with( r, prefix )`, `ends_with( r, suffix )` |
| Comparisons & extrema | `equal( a, b [, eq] )`, `mismatch( a, b [, eq] )`, `lexicographical_compare( a, b [, before] )`, `min_element( r [, before] )`, `max_element( r [, before] )`, `minmax_element( r [, before] )`, `clamp( value, lo, hi [, before] )` |
| Sorted ranges | `is_sorted( r [, before] )`, `is_sorted_until( r [, before] )`, `lower_bound( r, value [, before] )`, `upper_bound( r, value [, before] )`, `equal_range( r, value [, before] )`, `binary_search( r, value [, before] )` |
| Partitioning | `is_partitioned( r, pred )`, `partition_point( r, pred )`, `partition( dest, pred )`, `stable_partition( dest, pred )` |
| Writing & copying | `fill( dest, value )`, `iota( dest, start )`, `generate( dest, gen )`, `transform( dest, fn )`, `transform( src, dest, fn )`, `copy( src, dest )`, `copy_backward( src, dest )`, `copy_if( src, dest, pred )`, `swap_ranges( a, b )`, `replace( dest, old, new )`, `replace_if( dest, pred, new )` |
| Reordering & compaction | `reverse( dest )`, `rotate_left( dest, n )`, `rotate_right( dest, n )`, `shift_left( dest, n )`, `shift_right( dest, n )`, `remove( dest, value )`, `remove_if( dest, pred )`, `unique( dest [, eq] )` |
| Container erasing | `erase( c, value )`, `erase_if( c, pred )`, `dedup( c [, eq] )` (shrinks dynamic arrays / resizable containers; `erase_if` also dispatches to `c.erase_if( pred )` for `HashMap`, `HashSet`, and custom containers) |
| Permutations | `next_permutation( dest [, before] )`, `prev_permutation( dest [, before] )`, `is_permutation( a, b [, eq] )` |
| Sorting & selection | `sort( dest [, before] )`, `unstable_sort( dest [, before] )`, `partial_sort( dest, middle [, before] )`, `nth_element( dest, n [, before] )` |
| Heaps | `is_heap( r [, before] )`, `is_heap_until( r [, before] )`, `make_heap( dest [, before] )`, `push_heap( dest [, before] )`, `pop_heap( dest [, before] )`, `sort_heap( dest [, before] )` |
| Merging & sorted sets | `includes( a, b [, before] )`, `merge( a, b, dest [, before] )`, `inplace_merge( dest, middle [, before] )`, `set_union( a, b, dest [, before] )`, `set_intersection( a, b, dest [, before] )`, `set_difference( a, b, dest [, before] )`, `set_symmetric_difference( a, b, dest [, before] )` |
| Numeric & scans | `fold( r, init, fn )`, `fold_right( r, init, fn )`, `sum( r [, init] )`, `product( r [, init] )`, `inner_product( a, b, init [, combine, multiply] )`, `inclusive_scan( [src,] dest [, op] )`, `exclusive_scan( [src,] dest, init [, op] )`, `adjacent_difference( [src,] dest [, op] )` |

* `minmax_element` and `equal_range` return `std.algorithm.IndexPair` (`first`, `second`).
* `remove`, `remove_if`, `unique`, and `partition` return the new logical length / split index as `Int64`.

### Big Integers
After `import std.bigint`, `std.BigInt` is a signed integer of any size.  It is made from any integer type, and is used much like one:

```basic
import std.bigint

function Main( )
	var factorial = std.BigInt( 1 )
	for n = 1 to 51
		factorial *= n
	next
	std.io.println( "{}", factorial )     ' 50!, which has 65 digits
endfunction
```

* `+ - * / %` and the comparisons work between `BigInt`s, and with any integer on either side.  `**`, `pow( e )` and `try_pow( e )` are powers, and `pow_mod( e, m )` is `( n ** e ) rem_euclid m` without making the whole power, where `e` is not negative and `m` is more than 0
* `/` rounds toward zero, and `div_euclid` and `rem_euclid` so that the remainder is not negative.  Dividing by zero is a precondition violation, and nothing from the `try_` forms: `try_div`, `try_rem`, `try_div_euclid` and `try_rem_euclid`
* `<<`, `>>`, `&`, `|`, `^` and `!` treat a negative number as two's complement with 1 bits without end, so `!n` is `-n - 1` and `>>` rounds down.  `count_ones( )` of a negative number and `count_trailing_zeros( )` of zero are precondition violations
* `n.div_rem( d )` gives both `.quotient` and `.remainder`, those of `/` and `%`, from one division
* `ilog2` and `try_ilog2` are as for integers, so `n.ilog2( ) + 1` is how many bits a number more than 0 has.  `is_power_of_two( )` is false below 1, and `next_power_of_two( )` is 1 there
* `abs`, `abs_diff`, `signum`, `is_positive` and `is_negative` are as for integers, and there are `std.math.min`, `max`, `abs`, `gcd` and `lcm`
* `n as Int64`, or another integer type, is a precondition violation when the number does not fit, and `n.try_to( Int64 )` is nothing
* `n as String` and `{}` give it in base 10, and it is read with [`std.numeric.from_chars`](#your-own-number-types)
* It can be a key of a `HashMap`

Copies are separate numbers, and each one that is not zero is on the heap.  Its methods do not take constant time, so it is not for secrets such as private keys

### Binary Serialization

`import std.binary` turns a value into bytes and back, for the program that wrote them to read.

```basic
var bytes = std.binary.encode( document )
var copy = std.binary.decode( Document, bytes )
```

* The bytes are in the machine's own order and do not name any types, so only the same build can read them. They are not a format for files that must last or for other programs
* Numbers, `Boolean`, `Char8`, `Byte`, `CodePoint`, `String`, `enum`s, variants, one dimensional arrays, `Optional`, `std.Box`, `std.Tuple`, `std.HashMap` and `std.HashSet` are handled
* So is a class that has no destructor, has only public members, and holds nothing that belongs to this program, such as a `Handle`, view, open file or `std.Function`, when it either declares no constructor, or has an `invariant` and a constructor that takes no arguments. Anything else is a compile error that names the member
* An `invariant` is about `private` members, so such a class also needs `allow_private`, below. `decode` makes the object with the constructor that takes no arguments, puts the members in it and checks the invariant, so a rule that the other constructors check has to be in the invariant
* `import std.binary_bigint`, `std.binary_bitset` or `std.binary_time` for `std.BigInt`, the bitsets, or durations and time points
* Arrays of more than one dimension and calendar values cannot be encoded yet
* Views, open files, pipe ends, child processes, channel ends, tasks, tokens, `std.Function`, `std.Any` and `layout union` classes are refused
* Values have no identity, so there are no shared references or cycles: each part is written in order and read back the same way. A member is written without padding or addresses

`customize std.Binary( of T )` changes how a class is handled:

| In the block                     | Effect                                                |
|----------------------------------|-------------------------------------------------------|
| `const allow_private = true`     | `private` members are encoded too                     |
| Member lines, such as `member x` | Those members are written, and given to a constructor |
| `write` and `read` functions     | They replace the generic handling                     |
| Nothing                          | The class cannot be encoded                           |

```basic
customize std.Binary( of Id )
	function write( out as std.binary.Writer mutable, readonly value as Id )
		var number = value.Number( )
		out.write( number )
	endfunction

	function read( from as std.binary.Reader mutable ) as Id
		return Id( from.read( Int64 ) )
	endfunction
endcustomize
```

A file descriptor kept as a plain number cannot be told from any other number, so do not encode one: it means nothing to the program that reads it.

`decode` does not trust the bytes. It throws `std.binary.DecodeError` for bytes that are too few or too many, a value that its type does not have, or a class whose `invariant` does not hold. A constructor that it calls checks its own rules as it always does, so a failure there stops the program.

`std.binary.Limits` bounds what is accepted, and is given as the third argument of `decode`: `max_bytes`, `max_length` for one array or `String`, `max_items` for the lengths added together, and `max_depth`.

### Numbers from Text
`std.numeric.from_chars( text, value mutable, start = 0 ) as std.numeric.ParseResult` reads the number that starts at `start`, as C++'s `std::from_chars` does.  The type of `value`, any integer or floating point type, is the type of number that is read

* `text` is one of:
  * a `String`, where `start` and the result's `count` are in `Char`s.  A digit with a combining accent is a `Char` that is not a digit, so it ends the number
  * a `Char8[]`, `View( of Char8[] )`, or `MutableView( of Char8[] )` (UTF-8 units)
  * a `Byte[]`, `View( of Byte[] )`, or `MutableView( of Byte[] )`, read as ASCII text, so that a number in a file or from the network does not have to be made a `String` first
* It reads the longest text that is a number, in decimal, with a `-` when it is negative.  A `+` or a space before the number is not part of it, and neither is a `-` for an unsigned type.  Floats can have an exponent, and be `inf` or `nan`.  The locale is never used
* The result's `count` is how many elements the number has, so `start + count` is where the text goes on.  Compare it with the text's `size( )` to only accept a whole text
* The result's `status` is `ParseResult.parsed`, `ParseResult.not_a_number`, where `count` is 0, or `ParseResult.out_of_range`, for a number that does not fit the type.  `ok( )` is whether it is `parsed`.  Otherwise `value` is not changed.  Nothing is thrown, as text that is not a number is often expected
* A `start` that is negative or past the end is a precondition violation.  At the end there is no number

```basic
function Main( ) as Int32
	var width = 0
	var height = 0.0
	var text = "640x2.5"
	var first = std.numeric.from_chars( text, width )
	var second = std.numeric.from_chars( text, height, first.count + 1 )
	if first.ok( ) and second.ok( ) then
		std.io.println( "{} {}", width, height )     ' 640 2.5
	endif
	return 0
endfunction
```

### Numbers to Text and Decimal
`std.numeric.to_chars( buffer, value, start = 0 ) as std.numeric.FormatResult` writes an integer or floating-point number into a `Char8[] mutable`, `Byte[] mutable`, `MutableView( of Char8[] )`, or `MutableView( of Byte[] )` starting at `start`, without allocating a `String` or using the locale.

* For integers (`Int8`..`Int128`, `UInt8`..`UInt128`), `std.numeric.to_chars( buffer mutable, value, start = 0, base = 10 )` accepts a `base` from `2` to `36` (lowercase digits `0`-`9`, `a`-`z`)
* For floats (`Float32`, `Float64`), `std.numeric.to_chars( buffer mutable, value, format, precision = -1, start = 0 )` also accepts a `std.numeric.CharsFormat` (`general`, `fixed`, or `scientific`) and an optional `precision` (`-1` selects the shortest round-tripping representation for that format)
* The result's `status` is `FormatResult.written` (`ok( )` is `true`, and `count` is the number of elements written) or `FormatResult.buffer_too_small` (`count` is `0`)
* A `start` that is negative or past the end, or a `base` outside `2..36`, is a precondition violation

`std.numeric.to_decimal( value ) as std.numeric.Decimal` returns the shortest correctly rounded decimal representation of a `Float64` or `Float32` as `(negative ? -1 : 1) * significand * 10**exponent` (with trailing zeros removed from `significand`), useful for JSON serializers and custom formatters.  `is_finite( )`, `is_infinite( )`, and `is_nan( )` inspect non-finite values.

### Your Own Number Types
A class can be read and written by `std.numeric.from_chars` and `to_chars` by having methods of its own:

```basic
function from_chars( units, start as Int64 = 0 ) as std.numeric.ParseResult
function to_chars( units mutable, start as Int64 = 0 ) as std.numeric.FormatResult
```

* A method has to work both with and without `start`, so `std.numeric.from_chars( text, value )` and `std.numeric.from_chars( text, value, start )` work for every number type
* It can take more parameters after `start`, which `from_chars` and `to_chars` pass on.  Arguments are by position, so giving one means giving `start` too
* `units` is a `Char8[]`, a `Byte[]` or a view of one.  For a `String`, `start` and the result's `count` are in `Char`s as for the built-in types.  When the `String` is not all ASCII, the method is given only the text from `start` to the first `Char` of more than one code unit
* A `from_chars` should only change its object when the result is `parsed`

`std.BigInt`, from `import std.bigint`, does this.  It reads and writes base 10, and its `from_chars` takes a third parameter, `max_digits`, 100,000 unless given.  A longer number is `out_of_range`, as reading takes time that grows faster than the number of digits:

```basic
var n = std.BigInt( )
var result = std.numeric.from_chars( text, n, 0, 1000000 )
```

For binary formats, `n.to_bytes_le( )` and `n.to_bytes_be( )` give the number in two's complement as a `Byte[]`, from the lowest byte or the highest, with as few bytes as hold it and its sign.  Zero is one byte.  `n.from_bytes_le( bytes )` and `n.from_bytes_be( bytes )` make `n` the number that bytes of any length hold; no bytes are zero:

```basic
var bytes = std.BigInt( -129 ).to_bytes_le( )    ' 7f ff
var n = std.BigInt( )
n.from_bytes_le( bytes )                         ' -129
```

### Benchmarks

`import std.benchmark` gives `std.benchmark.run( work, runs, ...args )`, which times calls of `work( ...args )`. It gives a `std.time.Duration[]` with the [time](time.md) of each of `runs` calls, in the order they were made, and prints nothing, so a program can report them as it needs to

```basic
import std.benchmark

function Sum( count as Int64 ) as Int64
	var sum = 0
	for n = 0 to count
		sum = sum + n
		std.optimization.do_not_optimize( sum )
	next
	return sum
endfunction

function Main( ) as Int32
	var times = std.benchmark.run( Sum, 250, 1000 )    ' Sum( 1000 )
	times.sort( )

	var total = 0
	foreach time in times
		total = total + time.nanoseconds( )
	next
	std.io.println( "least  {}", times[0] )
	std.io.println( "median {}", times[times.size( ) / 2] )
	std.io.println( "mean   {}ns", total / times.size( ) )
	std.io.println( "most   {}", times[times.size( ) - 1] )
	return 0
endfunction
```

* `work` is a function, a lambda or anything else that can be called with `args`. Use a lambda to keep what it makes, or to change a variable of yours:

```basic
import std.benchmark

function Main( ) as Int32
	var text = ""
	var times = std.benchmark.run( function( )
		text = std.format( "{} and {}", 1, 2 )
	endfunction, 100 )
	std.io.println( "{} runs, the last made {}", times.size( ), text )
	return 0
endfunction
```

* `work` is first called `runs` times without being timed, to warm up the caches, so it is called `2 * runs` times in all.  `runs` has to be given, and with 0 nothing is called
* `args` are worked out once, before the first call.  `work` is not given your variables: one that it has as a `mutable` parameter is a copy, made anew for each call. So each run starts with the same values, such as an unsorted array for a sort, and the time includes making the copy
* `work` does not have to give a result. One that it does give, the optimizer has to make
* Each time includes reading the clock, about 10ns. For work that is near that or shorter, have `work` do it many times in a loop, and divide
* The least and the median change less from one program run to the next than the mean and the most, which one interruption can raise
* Build with `-O3` to measure

`std.optimization.do_not_optimize( value )`, which needs no import, is for work inside `work` that the optimizer could remove or do while compiling. The optimizer has to make `value`, and takes it to be read there. An array, `String` or object is also taken to be changed, but a number is not, so a number that is a constant can still be worked with while compiling. It makes no instructions of its own

[examples/json](../examples/json) has `benchmark.run( title, bytes, work )`, which prints the times and throughput as JSON Link's benchmarks do

### Branch Hints

`std.optimization.likely( condition )` and `std.optimization.unlikely( condition )` give `condition` unchanged, and tell the optimizer which way it usually goes. They need no import, and are what Clang's `__builtin_expect` is

```basic
if std.optimization.unlikely( at >= size ) then
	throw Ended( )
endif
```

Use them where a profile points, and measure each one: a wrong hint makes code slower. For a whole path that is rarely taken, such as reporting an error or filling a buffer again, declaring a function `cold function` also keeps its code out of the way. The branch that a `throw` makes is already taken to be unlikely

### Prefetch

`std.optimization.prefetch( values, index )` asks the CPU to bring `values[index]` from memory into its cache, without waiting for it. It needs no import, and any code can call it: nothing is read or changed, and an index that `values` does not have does no harm. `values` is a `View`, so an array is given as `a.view( 0, a.size( ) )`

```basic
for i = 0 to bytes.size( ) step 64
	std.optimization.prefetch( bytes, i + 2048 )
	work( bytes, i )
next
```

The CPU already fetches ahead of a plain walk through memory, so this helps only where it cannot keep up, such as a walk done in bursts between other work. Use it where a profile shows waiting for memory, and measure it, with more than one distance

### Files

Files are written in the prelude on the system's file descriptors, with buffers of their own, in the namespace `std.io`, e.g. `std.io.read_text( path )`, or `io.read_text( path )` after `alias io = std.io`. A file is a `std.io.File` object, which closes it when it ends. It keeps its descriptor in a `Handle`, so it can be moved, e.g. returned or passed `mutable`, but not copied

| Function                                                                              | Description                                                                                                                                                                                                                                             |
|---------------------------------------------------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `open_read( path )`, `open_write( path )`, `open_append( path )`                      | Open a file to read from its start, to write it from empty, or to write at its end.  Writing makes the file if there is none.  `std.io.File( )` makes a closed file, and `unsafe std.io.File( path, mode )` opens with a mode string as C's `fopen` has |
| `f.read_line( )`                                                                      | The next line, without its `"\n"` or `"\r\n"`.  It is empty at the end, so `f.at_end( )` tells the end from an empty line                                                                                                                               |
| `f.read_text( )`, `f.read_bytes( )`                                                   | The rest of the file                                                                                                                                                                                                                                    |
| `f.read_bytes( count )`                                                               | Up to `count` more bytes, fewer at the end                                                                                                                                                                                                              |
| `f.write( text )`, `f.write_line( text )`, `f.write_bytes( bytes )`                   | Write to the file                                                                                                                                                                                                                                       |
| `f.print( value )`, `f.println( value )`, `f.println( )`                              | Write the text of any value, as `std.io.print` and `std.io.println` do, but to the file                                                                                                                                                                 |
| `f.print( format, ... )`, `f.println( format, ... )`                                  | Write `std.format( format, ... )` (see [Formatting](#formatting)).  A format known when compiling is checked then                                                                                                                                       |
| `f.dump( sep, ...args )`, `f.dumpln( sep, ...args )`                                  | Write the texts of `args` with `sep` between them, as `std.io.dump` and `std.io.dumpln` do                                                                                                                                                              |
| `f.flush( )`, `f.close( )`, `f.is_open( )`                                            | Write what is buffered now; close it before it ends                                                                                                                                                                                                     |
| `f.read_some( bytes )`, `f.write_some( bytes )`                                       | One read into the start of `bytes`, or one write from it.  They give how many bytes that was, which can be fewer than all; a read gives 0 at the end.  `write` and `write_bytes` always write all                                                       |
| `f.read_some_at( offset, bytes )`, `f.write_some_at( offset, bytes )`                 | The same at `offset` from the start, without changing the position.  A file opened to append cannot `write_some_at`                                                                                                                                     |
| `f.position( )`, `f.seek( offset, origin )`                                           | Where the next read or write is, and move it.  `origin` is a `std.io.SeekOrigin`: `start`, `current` or `end`.  Both give the position                                                                                                                  |
| `f.size( )`, `f.resize( size )`                                                       | How long the file is, and change that.  What it gains reads as 0s.  `resize` does not move the position                                                                                                                                                 |
| `f.sync( )`, `f.sync_data( )`                                                         | Return when what was written is on the device.  `sync_data` leaves out what is not needed to read it back                                                                                                                                               |
| `read_text( path )`, `read_bytes( path )`                                             | The whole of a file                                                                                                                                                                                                                                     |
| `write_text( path, text )`, `write_bytes( path, bytes )`, `append_text( path, text )` | Replace or add to the whole of a file                                                                                                                                                                                                                   |
| `file_exists( path )`, `delete_file( path )`                                          |                                                                                                                                                                                                                                                         |

* A pipe and a terminal have no position, so `position`, `seek`, `size`, `resize` and the `_at` functions throw, with the kind `unsupported_operation`. On Windows the `_at` functions do too, for now
* After `import std.fs`, these functions of `std.io` also take a [`std.fs.Path`](#paths), and `std.fs.open( path, options )` opens a file with more choices
* Text is read as UTF-8.  Units that are not valid UTF-8 become U+FFFD, the replacement character.  Bytes are read and written exactly as they are, so use them when that matters
* Files are opened in binary mode, so no line endings are changed.  `read_line` accepts both `"\n"` and `"\r\n"`; `write_line` writes `"\n"`
* A failure, such as a file that does not exist or a full disk, throws a [`std.fs.FileSystemError`](errors.md#filesystemerror). Its `native_code` is C's `errno`, its `kind` says what sort of failure it was, and its message says what failed and why, e.g. `Cannot open notes.txt: No such file or directory`. Closing that fails in a `File`'s destructor stops the program, as a destructor cannot throw; call `close( )` to catch it. The file is closed even when `close( )` throws
* What is written is kept in a buffer, and given to the system when the buffer is full, and by `flush( )`, `close( )`, the end of the `File` and a read of it. A terminal is given it at each new line. What a `File` still has buffered when the program ends without destroying it, such as one of a task that is still running when `Main` returns, is lost, so `flush( )` or `close( )` what must be kept. Rust's `BufWriter` is the same
* A read gives what has arrived, so `read_line` on a pipe gives a line as soon as all of it is there

```basic
function Main( ) as Int32
  std.io.write_text( "notes.txt", "first\nsecond\n" )
  var f = std.io.open_read( "notes.txt" )
  while not f.at_end( )
    std.io.println( f.read_line( ) )
  wend
  return 0
endfunction
```

#### Mapped Files
`std.io.MappedFile( path )` maps the whole of a file into memory, to read (`std.io.MappedFile( )` makes a closed one).  Its bytes are read where the system has them, instead of being copied into an array first, so it is the quickest way to go through a large file

| Function | Description |
|----------|-------------|
| `f.read( work )` | Calls `work` with the bytes, as a read-only `Byte[]` that is not a copy |
| `f.read_units( work )` | The same, with the bytes as a `Char8[]`.  Nothing checks that they are valid UTF-8 |
| `f.size( )` | How many bytes the file has |
| `f.close( )`, `f.is_open( )` | Give the memory back before `f` ends |

```basic
function Lines( bytes as Byte[] ) as Int64
  var lines = 0
  foreach b in bytes
    if b as UInt8 = 10 then
      lines = lines + 1
    endif
  next
  return lines
endfunction

function Main( ) as Int32
  var f = std.io.MappedFile( "notes.txt" )
  f.read( function( bytes ) std.io.println( "{} lines", Lines( bytes ) ) )
  return 0
endfunction
```

* `work` cannot close or change `f`.  What it keeps of the bytes is a copy, so nothing refers to the memory once it is given back (see [Raw Memory and Views](ffi-and-unsafe.md#raw-memory-and-views))
* As with a `File`, it can be moved but not copied, and closes when it ends.  Reading one that is not open is a precondition violation
* An empty file has no bytes.  What is not a file, such as a directory, a pipe or a device, cannot be mapped
* A failure throws a `std.fs.FileSystemError`, as a `File`'s does. On Windows its `native_code` is a Win32 error, e.g. `Cannot map notes.txt: No such file or directory`
* The file must stay as it is while it is mapped, which nothing can check.  When another program changes it, the bytes change too, and when one makes it shorter, reading past its new end stops the program with a signal rather than an error.  Use `read_bytes` for a file that others write to

#### Standard Output and Error
`std.io.out` and `std.io.error` are standard output and standard error, with the functions of a `File` that write: `write`, `write_line`, `write_bytes`, `print`, `println` and `flush`.  They write directly rather than open a file such as `/dev/stdout`, which some systems do not allow

```basic
function Save( file mutable, name as String )
  file.println( "name = {}", name )
endfunction

function Main( args as String[] ) as Int32
  std.io.out.write_bytes( { 72 as UInt8 as Byte, 105 as UInt8 as Byte, 10 as UInt8 as Byte } )     ' Hi
  std.io.error.println( "{} arguments", args.size( ) )
  var out = std.io.out
  Save( out, "Ann" )            ' name = Ann.  It can be given a File too
  return 0
endfunction
```

* Nothing is kept in a buffer, so what they write is in order with `std.io.print`, and `flush` does nothing.  Many small writes are slower than to a `File`
* A failure, such as a full disk, throws a `std.fs.FileSystemError`, as a `File`'s does.  `std.io.print`, `println`, `dump` and `dumpln` ignore it
* They are constants of the class `std.io.StandardStream`, which can be copied.  They cannot be closed or read

### Paths

After `import std.fs`, a `std.fs.Path` is the name of a file as the system has it: bytes, which need not be text. Nothing a `Path` does looks at the file system. So far it follows the POSIX rules, where `/` separates names

```basic
import std.fs

function Main( args as std.CString[] ) as Int32
	var source = std.fs.Path( "/home/ann/project/main.bas" )
	std.io.println( source.filename( ).to_string( ) )                   ' main.bas
	std.io.println( source.parent( ).join( "lib" ).to_string( ) )       ' /home/ann/project/lib
	std.io.println( source.with_extension( ".o" ).to_string( ) )        ' /home/ann/project/main.o
	std.io.println( source.has_extension( ".bas" ) )        ' true
	var program = std.fs.Path( args[0] )                    ' the bytes as they are
	std.io.println( program.has_filename( ) )               ' true
	return 0
endfunction
```

A `Path` is made from a `String`, a `std.CString`, a `std.CStringView` or a `std.fs.PathName`. Where a function below takes a path, it takes any of these or a `Path`. To open any file named on the command line, take `args as std.CString[]`, as a `String` argument has U+FFFD in place of bytes that are not UTF-8.

| Function                                                                                                         | Description                                                                                                                                              |
|------------------------------------------------------------------------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------------------------------|
| `p.empty( )`, `p.has_root( )`, `p.is_absolute( )`, `p.is_relative( )`, `p.has_filename( )`, `p.has_extension( )` | What the path has                                                                                                                                        |
| `p.root( )`, `p.parent( )`, `p.filename( )`, `p.stem( )`, `p.extension( )`                                       | A part, as a new `Path`.  A path that ends with `/` has no filename.  The extension starts with its `.`, and a `.` that starts a name does not start one |
| `p.components( )`                                                                                                | The root and each name, as `std.fs.PathComponent`s, with a `kind` (`root`, `current`, `parent` or `name`) and a `value`                                  |
| `p.has_extension( ".bas" )`, `p.filename_equals( "main.bas" )`                                                   | Compare a part without making a `Path` of it                                                                                                             |
| `p.starts_with( q )`, `p.ends_with( q )`                                                                         | Compare whole names: `/foo/barn` does not start with `/foo/bar`.  This is not whether a file is inside a directory                                       |
| `p.join( q )`, `p.append_name( name )`                                                                           | `p`, a `/` when one is needed, and `q`, which cannot have a root                                                                                         |
| `p.with_filename( name )`, `p.with_extension( ".o" )`, `p.without_extension( )`                                  | Change the end.  The extension given is `""` or starts with `.`                                                                                          |
| `p.normalize_lexically( )`                                                                                       | Without `.` names, and without `..` and the name before it.  This can name another file when that name is a symbolic link                                |
| `p.relative_to( base )`, `p.resolve_against( base )`                                                             | The path from `base` to `p`, and `p` as seen from `base`                                                                                                 |
| `p.to_string( )`, `p.try_to_string( )`                                                                           | The path as text.  When it is not UTF-8, `to_string` throws and `try_to_string` gives nothing                                                            |
| `p.to_display_string( )`                                                                                         | Text to show, with `\xNN` for bytes that are not text.  Do not make a path from it.  A `Path` has no `as String`, so print this or `to_string( )`        |
| `=`, `<>`, `p.hash( )`                                                                                           | Paths are equal when their bytes are, so `a/b` is not `a//b`.  A `Path` can be a key of a [hash map](#hash-maps), and can be compared with a `String`    |

* A `std.fs.PathName` is one name: not empty, not `.` or `..`, and without `/`

`std.fs.open( path, options )` opens a file and gives a [`std.io.File`](#files). It takes the same kinds of path. A `std.fs.OpenOptions` has

| Member        | Values, the first being what it is unless set                                                                                                  |
|---------------|------------------------------------------------------------------------------------------------------------------------------------------------|
| `access`      | `std.fs.FileAccess`: `read`, `write`, `read_write`                                                                                             |
| `disposition` | `std.fs.FileDisposition`: `open_existing`, `create_new` (fails when there is one), `open_or_create`, `create_or_truncate`, `truncate_existing` |
| `append`      | `false`.  With `true`, every write goes at the end                                                                                             |
| `links`       | `std.fs.LinkPolicy`: `follow`, `no_follow` (fails when the last name is a symbolic link; not on Windows)                                       |

```basic
var options as std.fs.OpenOptions
options.access = std.fs.FileAccess.write
options.disposition = std.fs.FileDisposition.create_new
var file = std.fs.open( "notes.txt", options )           ' throws when there is one
```

Making a file empty, or appending, needs more than `read` access; asking for it without is a precondition violation

These ask what a file is. They take the same kinds of path, and are for Linux only for now: elsewhere they throw `unsupported_operation`

| Function                                                           | What it gives                                                                                                                           |
|--------------------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------|
| `std.fs.get_info( path )`                                          | A `std.fs.FileInfo`.  Throws when there is nothing of that name                                                                         |
| `std.fs.get_info( file )`                                          | The same of an open `std.io.File`, whatever has its name now.  What `write` still has buffered is not counted; `file.size( )` counts it |
| `std.fs.try_get_info( path )`                                      | A `std.Optional` of it, empty when there is nothing of that name                                                                        |
| `std.fs.exists( path )`, `is_file( path )`, `is_directory( path )` | `false` when there is nothing of that name.  What cannot be asked about, such as for lack of permission, throws                         |
| `std.fs.is_symbolic_link( path )`                                  | Whether the name itself is a link                                                                                                       |
| `std.fs.same_file( a, b )`                                         | Whether both name one file, such as through a link.  Both have to be there                                                              |

* A symbolic link is followed, so a link to nothing does not exist.  `get_info` and `try_get_info` take `std.fs.LinkPolicy.no_follow` to ask about the link itself
* A `FileInfo` is what the system said at one time. The file can have changed since, so to make, open or remove one, do that and catch the error, rather than asking first

| Member                                              |                                                                                                                                  |
|-----------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------|
| `type`                                              | A `std.fs.FileType`: `regular_file`, `directory`, `symbolic_link`, `block_device`, `character_device`, `socket`, `pipe`, `other` |
| `size`                                              | `Int64`, in bytes, of a regular file or a symbolic link                                                                          |
| `identity`                                          | A `std.fs.FileIdentity`, which can be compared.  It can be given to another file once this one is gone                           |
| `modified`, `accessed`, `created`, `status_changed` | `std.time.TimePoint`.  Import `std.time` to work with them                                                                       |
| `hard_link_count`                                   | `Int64`                                                                                                                          |
| `permissions`                                       | A `std.fs.FilePermissions`, whose `mode` has the POSIX permission bits                                                           |

Each but `type` is a `std.Optional`, empty when the system did not give it, as `created` is on file systems that do not keep it

`std.fs.entries( path )` gives the names in a directory, one at a time. Linux only for now

```basic
foreach entry in std.fs.entries( "src" )
	std.io.println( entry.name( ).to_string( ) )
next
```

* Each is a `std.fs.DirectoryEntry`.  `name( )` is a `std.fs.PathName`, the name without the directory's; `std.fs.Path( "src" ).join( entry.name( ) )` is its path.  `.` and `..` are left out
* `type_hint( )` is a `std.Optional` of a `std.fs.FileType`, empty on file systems whose directories do not say. A symbolic link is a `symbolic_link`, whatever it names
* The order is the system's, which is not sorted. Names that are made or removed while it is read may or may not be given
* It is a `std.fs.DirectoryRange`, which can only be moved and can be read once. It holds the directory open until the last name is read or it ends, so leaving the loop early closes it too. It has `has_more( )`, `pull( )` and `close( )`; after `close( )` the others are a precondition violation
* Opening or reading a directory that fails throws, and once reading has failed each `has_more( )` throws again

These make, remove and rename. They take the same kinds of path, and are for Linux only for now

| Function                                                                            | What it does                                                                                          |
|-------------------------------------------------------------------------------------|-------------------------------------------------------------------------------------------------------|
| `std.fs.create_directory( path )`                                                   | Makes one directory, in one that is there.  Fails when the name is taken                              |
| `std.fs.remove_file( path )`                                                        | Removes a file, or a symbolic link and not what it names.  Not a directory                            |
| `std.fs.remove_directory( path )`                                                   | Removes a directory that has nothing in it                                                            |
| `std.fs.remove_file_if_exists( path )`, `std.fs.remove_directory_if_exists( path )` | The same, giving `false` when there is nothing of that name.  Anything else that fails still throws   |
| `std.fs.rename( source, destination )`                                              | Gives another name, which must not be taken                                                           |
| `std.fs.replace( source, destination )`                                             | The same, writing over what has the name: a file with a file, and an empty directory with a directory |
| `std.fs.current_directory( )`                                                       | The `std.fs.Path` that paths without a root are from                                                  |

* Each is one call of the system, which does all of it or none, and does not ask first. So use them in place of `exists` followed by the operation, as the answer can be old by then
* `rename` and `replace` only work within one file system, and throw with the kind `cross_device` between two
* Where a file system cannot promise that `rename` writes over nothing, it throws `unsupported_operation`
* On a network file system, an error does not always mean that nothing happened, so do not repeat one without looking
* `std.io.delete_file` also removes an empty directory, which `std.fs.remove_file` does not

More of them, each of which is one call of the system:

| Function                                      | What it does                                                                                                 |
|-----------------------------------------------|--------------------------------------------------------------------------------------------------------------|
| `std.fs.create_directory_if_missing( path )`  | Makes a directory unless there is one, and gives whether it made it                                          |
| `std.fs.set_current_directory( path )`        | Changes the current directory, of the whole process, so every task sees it                                   |
| `std.fs.resolve_existing( path )`             | The path with a root and without links, `.` or `..`.  All of it has to be there                              |
| `std.fs.create_symbolic_link( target, link )` | Makes `link`, whose text is `target`, which need not name anything                                           |
| `std.fs.create_hard_link( existing, link )`   | Gives a file another name, on the same file system                                                           |
| `std.fs.read_link( path )`                    | What a symbolic link says, as it is                                                                          |
| `std.fs.absolute( path )`                     | `path` with a root, from the current directory when it has none.  It looks nothing up, and `.` and `..` stay |

These are many calls of the system, so one that fails can leave part of it done:

| Function                                  | What it does                                                                                                                                                                         |
|-------------------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `std.fs.create_directories( path )`       | Makes the directory, and those above it that are not there                                                                                                                           |
| `std.fs.copy_file( source, destination )` | Copies a file's bytes and permissions.  A link is followed                                                                                                                           |
| `std.fs.copy_tree( source, destination )` | Copies a directory and everything in it.  The links in it are copied as links, and other things than files and directories are refused.  The destination cannot be inside the source |
| `std.fs.move( source, destination )`      | `rename`.  A file or a link can also go to another file system, by a copy and then a removal of `source`; a directory throws with the kind `cross_device`                            |

* None writes over what is there.  `copy_file` and `copy_tree` take a `std.fs.CopyOptions` as a third argument, whose `overwrite` makes them do so. A file is then written under another name and renamed, so it is the old one or the new one.  `copy_tree` does not write through a symbolic link that is inside the destination
* A failed `copy_file` leaves nothing behind. A failed `copy_tree` leaves what it copied. A failed `move` between file systems can leave both
* Times, owners and hard links are not kept by a copy, and a sparse file is filled in
* There is no function that removes a directory with what is in it

These say where things are. They are for Linux only for now, and none makes a directory

| Function                                                        | What it gives                                                                                                                                                                            |
|-----------------------------------------------------------------|------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `std.fs.application_path( )`                                    | The file of the program that is running.  One that was removed since can have ` (deleted)` after its name                                                                                |
| `std.fs.application_directory( )`, `std.fs.application_name( )` | Its directory, and its name as a `std.fs.PathName`                                                                                                                                       |
| `std.fs.home_directory( )`                                      | `HOME`, or else the user's home as the system has it                                                                                                                                     |
| `std.fs.temp_directory_path( )`                                 | `TMPDIR`, or else `/tmp`                                                                                                                                                                 |
| `std.fs.user_config_directory( )`                               | `XDG_CONFIG_HOME`, or else `.config` in the home directory                                                                                                                               |
| `std.fs.user_data_directory( )`                                 | `XDG_DATA_HOME`, or else `.local/share`                                                                                                                                                  |
| `std.fs.user_cache_directory( )`                                | `XDG_CACHE_HOME`, or else `.cache`                                                                                                                                                       |
| `std.fs.user_state_directory( )`                                | `XDG_STATE_HOME`, or else `.local/state`                                                                                                                                                 |
| `std.fs.get_space_info( path )`                                 | A `std.fs.SpaceInfo` of the file system that `path` is on: `capacity`, `free` and `available`, in bytes.  `free` counts what is kept for the system's own user, and `available` does not |

* A variable that is empty, or not a path with a root, is not used

* A 0 byte, a root where there cannot be one, and the like throw a [`std.fs.FileSystemError`](errors.md#filesystemerror) with `operation` `parse`

### Sinks, Sources and Nullable Types

Three [customization points](compile-time-and-generics.md#customization-points), each with its own `import`, for libraries that write bytes, read them or treat a value as optional. A type of your own needs no block for the first two, only the method

| Point                                          | Ask it to                                                                                      | A type of your own needs | Has blocks for                                                                                                            |
|------------------------------------------------|------------------------------------------------------------------------------------------------|--------------------------|---------------------------------------------------------------------------------------------------------------------------|
| `std.Sink( of T )` (`import std.sink`)         | `write( out, bytes )` a `View( of Byte[] )` to `out`; `reserve( out, count )`, a hint          | `write( bytes )`         | `Byte[]`, `String`.  `std.io.File` and standard output have a `write`                                                     |
| `std.Source( of T )` (`import std.source`)     | `read( from, work )`, which calls `work` once with a view of the bytes and gives what it gives | `read( work )`           | `String`, `Byte[]`, `View( of Byte[] )`, `MutableView( of Byte[] )`, `Char8[]`, `std.io.MappedFile`, none of them copying |
| `std.Nullable( of T )` (`import std.nullable`) | `has_value`, `get_value`, `construct_value`, `construct_empty`, with `alias Value`             | a block                  | `Optional( of V )`                                                                                                        |

```basic
import std.sink
import std.source

var source as std.Source( of String )
var sink as std.Sink( of Byte[] )
var bytes = Byte[0]
source.read( "text", function( view ) sink.write( bytes, view ) )
```

* A sink for a `String` takes UTF-8 one whole write at a time, and throws `std.Utf8Error` for bytes that are not
* A type is nullable when `std.refl.is_customized( std.Nullable( of T ) )`.  `get_value` gives a copy, so it needs a value that can be copied

`std.is_callable( F, A, B )` asks whether an `F` can be called with values of those types, and `std.is_callable_as( R, F, A, B )` whether it then gives an `R`, or what widens to one. They take up to two arguments, and three for `is_callable`, and need no `import`, for use in `where`
