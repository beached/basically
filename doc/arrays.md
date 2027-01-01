# Arrays, Slices, and Views

[← Back to README](../readme.md)

## Contents

- [Arrays](#arrays)
  - [Promising to write array elements](#promising-to-write-array-elements)
  - [Multidimensional Arrays](#multidimensional-arrays)
  - [Arrays of Arrays](#arrays-of-arrays)
  - [Array Methods](#array-methods)
  - [Slices](#slices)
  - [Views](#views)
  - [Fixed Arrays](#fixed-arrays)

---

## Arrays
* Arrays are contiguous ranges of elements.  Square brackets are used for everything to do with arrays, parentheses are only for calls and construction.
* The type of an array of `Type` is written `Type[]`, e.g. `args as String[]`.  A multidimensional array type is written with commas, e.g. `Int32[,]`
* An array is created with `Type[Count{, Count...}]{(...)}`, where each `Count` is the number of elements in that dimension, e.g. `Int32[3,4]`
  * Each element is default constructed unless constructor arguments are given, in which case every element is constructed with them.  The arguments are evaluated once
  * `Type[0]` is an empty array
* An array of a class with no member variables allocates no element storage, whatever its size. `size()` still counts its elements, and each is still constructed, copied and destroyed as usual (see [Classes](classes-and-modules.md))
* Use `Type[Count] align(128)` to request alignment for the array's element storage. The alignment is a positive constant power of two in bytes and must meet the element type's alignment. The array keeps its usual type, and the alignment applies to the base address. Copies and growth preserve the request, including growth from an empty array.
* An assignment must preserve the destination array's allocation alignment. A mismatch known at compile time is an error. Otherwise it is checked before the buffer is replaced. Swapping two dynamic arrays also requires matching allocation alignment.
* Elements are accessed by index via `array[index{, index...}]`.  Indices start at 0
* Array literals can be specified via braced lists `{...}`
  * The elements must all have the same type after any implicit widening.  Integer literals are `Int64` unless the type is given
  * The type can be specified via `as` with the array type
* `Type[]` is built into the language.  It is the only type that owns memory on the heap; `String` and other types that need variable sized storage are built on arrays
  * Heap memory comes from the C library's `malloc`, `realloc`, `aligned_alloc` and `free`. Arrays that use `aligned_alloc` grow by relocating their elements to a new aligned allocation. Running out of memory is a precondition violation
  * Copying an array copies each element, the same way a class copies each member variable, and runs no user code.  Destroying an array destroys each element, in reverse order, then frees the storage
  * An array literal whose elements are all constants, such as `{ 1, 2, 3 }` or `{ true, false }`, has them in read-only data, as a string literal does
  * An array whose elements are in read-only data, such as the bytes of a string literal, borrows them.  Copying it copies no elements, and the first change copies them to the heap
* The unit after the last one of a `Char8[]` is always 0, so that it can be passed to foreign code as a string.  The 0 is not an element: `size()` does not count it, and it cannot be indexed
* Arrays behave like `std::vector`: their elements are on the heap, or in read-only data for a literal of constants.  A fixed array (see [Fixed Arrays](#fixed-arrays)) keeps its elements in place instead

```basic
var a = Int32[10]              ' 10 elements, each 0
var b = Int32[10](7)           ' 10 elements, each 7
var c = Int32[0]               ' empty array
var d = {1,2,3,4}              ' 4 Int64 elements
var e = {1,2,3,4} as Int32[]   ' 4 Int32 elements
var x = b[3]                   ' 4th element
var m = Float64[3,4]           ' 3x4 elements, each 0.0
m[2,3] = 1.5
b.append( 8 )                  ' b now has 11 elements
a.resize( 20 )                 ' a keeps its 10 elements and gains 10 more
```

### Promising to write array elements

Use `std.optimization.will_write_promise` when you know which elements will be overwritten before use and the compiler cannot tell. It is available in any function. **The compiler trusts this promise. Reading an unwritten element has undefined behavior and can expose uninitialized memory.** This includes copying the array or passing it to code that reads those elements.

```basic
var foo = Int64[1000]
std.optimization.will_write_promise( foo, 0, 50 )
for i = 0 to 50
	foo[i] = i + 1
next
' foo[0] through foo[49] have been written. foo[50] through foo[999] are zero.
```

* The call must immediately follow `var name = T[count]` for the same one-dimensional array of numbers, Booleans, Bytes or Char8s. Explicit element initializers and classes are excluded.
* The range starts at `first` and excludes `limit`, like `for ... to`. The program checks `0 <= first <= limit <= name.size()`. Elements outside the range keep their default values.
* Use integer literals, names or the array's `size()` for the bounds. Compute more complex bounds before declaring the array. To promise the whole array, use `std.optimization.will_write_promise( foo, 0, foo.size() )`.
* The compiler does not check that the writes happen. Account for short writes, errors and early exits before making a promise. Omit the call to keep normal initialization.

### Multidimensional Arrays
* `Type[,]` has two dimensions, `Type[,,]` three, and so on.  Its elements are together in memory, with the last index changing fastest, and `a[i, j]` takes one index for each dimension.  Each is checked against the size of its dimension
* A literal has a level of braces for each dimension and needs its type: `{ { 1, 2 }, { 3, 4 } } as Int64[,]`.  Every row has the same number of elements.  Without the type it is an array of arrays
* `resize` takes a count for each dimension.  Elements keep their indices, those outside the new sizes are destroyed, and new ones are default constructed.  It always makes new storage
* `size()` is the number of all elements and `size( dim )` that of one dimension.  `foreach` visits every element, with the last index changing fastest
* A `const` of a literal is a fixed array, such as `Int64[const 2, 2]`.  One worked out by running code cannot be a multidimensional array yet
* A foreign function gets a pointer to the first element, and cannot give a multidimensional array

```basic
function Identity( n as Int64 ) as Float64[,]
	var m = Float64[n, n]
	for i = 0 to m.size( 0 )
		m[i, i] = 1.0
	next
	return m
endfunction
```

### Arrays of Arrays
* The elements of an array can be arrays: `Int32[][]` is an array of `Int32[]`.  Each row has its own size, unlike in a multidimensional array.  There can be any number of levels
* `a[i]` is a row and `a[i][j]` an element of it.  A row is changed in place, e.g. `a[i][j] = 1` or `a[i].append( 2 )`
* `Int32[][3]` makes 3 empty rows, and `Int32[][3]( row )` makes 3 copies of `row`
* In a literal, an empty row has the type of the others: `{ { 1, 2 }, { }, { 3 } }` is an `Int64[][]`
* Types are read from left to right: `Int32[const 3][]` is an array of fixed arrays, and `Int32[][const 3]` a fixed array of 3 arrays.  A fixed array of fixed arrays is an error, as `Int32[const 3, 4]` is the same

```basic
var rows as Int64[][]
rows.append( { 1, 2 } )
rows.append( { } )
rows[1].append( 3 )
foreach row in rows
	std.io.println( row.size( ) )               ' 2, then 1
next
```

### Array Methods
* Methods never return references into the array.  Reading `array[i]` gives a copy; elements are changed by assigning to `array[i]`
* Sizes and indices are `Int64`
* An out of range index or dimension, `pop()` on an empty array, or a negative count is a precondition violation and terminates the program.  The wrong number of indices, or of counts to `resize`, is a compile error
* Methods that change the array, when called on a non-`mutable` parameter, change a copy (see [Value and Lifetime Model](language.md#value-and-lifetime-model))

Size and shape, for any array

| Method | Description |
|--------|-------------|
| `size()` | Total number of elements |
| `size( dim )` | Number of elements in dimension `dim`, counted from 0 |
| `rank()` | Number of dimensions |
| `is_empty()` | `true` if there are no elements |

Changing the size

| Method | Description |
|--------|-------------|
| `resize( count {, count...} )` | Takes exactly `rank()` counts.  Elements keep their index positions; new elements are default constructed |
| `clear()` | Removes all elements |
| `append( value )` | 1-D only.  Adds `value` to the end |
| `append_all( values )` | 1-D only.  Adds each element of the array `values` to the end |
| `insert( index, value )` | 1-D only.  Inserts `value` before `index` |
| `remove( index {, count} )` | 1-D only.  Removes `count` elements, default 1, starting at `index` |
| `pop()` | 1-D only.  Removes the last element and returns it |
| `reserve( count )` | 1-D only.  Makes room for `count` elements without changing the size |

Searching, for one dimension.  The element type must support `=`, or be `Byte`

| Method | Description |
|--------|-------------|
| `find( value {, start} )` | The index of the first element equal to `value` at or after `start`, default 0, as an `Optional( of Int64 )`, which is empty when there is none |
| `find( test {, start} )` | The same for the first element that `test( element )` is `true` for |
| `find_any( values {, start} )` | The same for the first element equal to any element of the array `values` |
| `matches_at( index, values )` | `true` if the elements from `index` on are those of the array `values`.  `false` when there are not enough of them |
| `contains( value )`, `contains( test )` | `true` if any element equals `value`, or `test( element )` is `true` for one.  For any number of dimensions |

* `value` is converted to the element type first, if that widens it.  A NaN equals nothing, so it is never found
* With a `test`, the elements do not need an `=`
* On a `Char8[]` or `Byte[]`, `find`, `contains`, `find_any` and `matches_at` can also be given a `String`:
  * `units.find( "\r\n", start )` is where that text next starts, `units.contains( "yes" )` whether it is there, and `units.matches_at( n, "true" )` whether it is at `n`.  The code units are compared
  * `units.find_any( ",\n", start )` is the next unit that is any of those characters.  They must be ASCII, or it is a precondition violation
* Searching `Char8[]`, `Byte[]` and `UInt8[]` uses vector instructions, except with a `test`.  Together with [slices](#slices) that makes parsing fast, without copying:

```basic
function Main( ) as Int32
	var line = "12,345,6".code_units( )
	var start = 0
	var total = 0
	while start <= line.size( )
		var stop = line.find( ",", start ).value_or( line.size( ) )
		var number = 0
		std.numeric.from_chars( line.slice( start, stop - start ), number )
		total = total + number
		start = stop + 1
	wend
	std.io.println( "{}", total )     ' 363
	return 0
endfunction
```

Whole array

| Method | Description |
|--------|-------------|
| `fill( value )` | Sets every element to `value` |
| `slice( start )`, `slice( start, count )` | 1-D only.  The elements from `start` to the end, or `count` of them, as a new array.  They are [only copied when they need to be](#slices) |
| `reverse()` | 1-D only.  Reverses the elements in place |
| `sort()`, `sort( before )` | 1-D only.  Sorts in place.  Elements that are equal stay in the order they were |
| `unstable_sort()`, `unstable_sort( before )` | 1-D only.  The same, but equal elements can change places.  It uses no extra memory |

* `sort()` sorts ascending by the element type's `<`, with every NaN last.  `before( a, b )` gives whether `a` comes before `b`, e.g. `names.sort( function( a, b ) a.size( ) < b.size( ) )`
* Elements are moved, never copied, so those that can only be moved can be sorted.
* When `before` throws, `sort` leaves the array as it was.  `unstable_sort` leaves every element in it, in some order
* When `before` is not an order, such as `a <= b`, the order of the result is unspecified.  Every element is still there once
* They work on fixed arrays too

### Slices
```basic
function Total( values as Int64[] ) as Int64
	var total = 0
	foreach v in values
		total = total + v
	next
	return total
endfunction

function Main( ) as Int32
	var numbers = { 1, 2, 3, 4, 5 } as Int64[]
	std.io.println( "{}", Total( numbers.slice( 1, 3 ) ) )     ' 9, without a copy
	var kept = numbers.slice( 3 )                              ' A copy: 4, 5
	kept[0] = 40                                               ' numbers is as it was
	return 0
endfunction
```

* A slice behaves as a new array, so it is always safe to use.  The compiler refers to the elements where they are, rather than copying them, when the slice is only read:
  * an argument for a parameter that is not `mutable`, and that the function does not change or keep
  * the group of a `foreach` that does not change the element
  * what `[]`, or a method that does not change the array, is used on, and what `append_all` adds
* It is copied when the array could change, or be moved, while the slice is used: by another argument of the same call, the function called, a lambda, or the body of the `foreach`
* A slice that is kept, such as in a variable, a member or a result, is a copy.  Pass the slice to a function, or keep where it starts and its size, to avoid one
* A slice of a slice works the same way.  Slices of a fixed array are of type `Type[]`
* A `start` or `count` outside the array is a precondition violation.  `start` can be the array's size, for no elements

### Views
`View( of T )` and `MutableView( of T )` are non-escaping, borrowed views of a contiguous range of elements in a container `T`, without copying:

```basic
function Scale( mv as MutableView( of Int64[] ), factor as Int64 )
	foreach x in mv
		x = x * factor
	next
endfunction

function Main( ) as Int32
	var values = { 1, 2, 3, 4 } as Int64[]
	scope
		var mv = values.mutable_view( 1, 2 )
		Scale( mv, 10 )
	endscope
	std.io.println( "{} {} {} {}", values[0], values[1], values[2], values[3] )     ' 1 20 30 4
	return 0
endfunction
```

* Views work on dynamic arrays (`Int64[]`), fixed arrays (`Int64[const 4]`), multidimensional arrays, `String`, and any class with `size( )` and `operator []` (plus `operator []=` for `MutableView`)
* Created with `x.view( )`, `x.view( start )` or `x.view( start, count )`, and `x.mutable_view( ... )` for a writable view.  For a multidimensional array, leading indices select a row, e.g. `grid.view( row )` or `grid.mutable_view( row )`.  Sub-views can be made from a view with `.view( ... )` (or `.mutable_view( ... )` from a `MutableView`).  Out-of-range bounds are a precondition violation
* Methods: `size( )`, `is_empty( )`, `v[i]` (and `mv[i] = value` for `MutableView`), `front( )`, `back( )`, `pop_front( )`, `pop_back( )`, `remove_prefix( n )`, and `remove_suffix( n )`.  `foreach` iterates over the elements, and can modify them in place on a `MutableView`
* Borrowing and lifetime rules are checked at compile time:
  * While a `View` is active, the underlying container cannot be modified (including in a call that also passes it `mutable`)
  * While a `MutableView` is active, access is exclusive: the container cannot be read, modified, or viewed again until the `MutableView` ends.  Use `scope` ... `endscope` to end a view early
  * A `MutableView` can be made from a `MutableView` and kept, as `var sub = w.mutable_view( 2, 4 )`.  `sub` borrows from `w`: until `sub` ends, only `sub` can be used, and `w` and what `w` borrowed from are locked.  `w` can be used again after that
  * A view cannot be made from a temporary value or a `cache var`, cannot outlive the container it refers to, and can be returned from a function only as its [signature says](#returning-views). It cannot be thrown or stored in an array or `std.Box` (including when held by a class or captured by a lambda)

### Returning Views

A function or method can return a view, without copying, of what its signature says

The rule is that a view cannot outlive what it views. The signature alone says what that is, so a caller never needs to read the body, and a library can change a body without breaking its callers. There are no lifetime names to declare. Everything is checked when compiling, so nothing is counted or checked when the program runs. Where the compiler cannot tell that something is safe it is an error, as a rule can be loosened later without breaking a program, but not tightened

| Signature                                                            | The result views  |
|----------------------------------------------------------------------|-------------------|
| A method                                                             | its object        |
| A function with one `mutable` parameter                              | that parameter    |
| One with no `mutable` parameter and one `readonly` or view parameter | that parameter    |
| `as View( of Int64[] ) from a, b`                                    | what `from` names |

```basic
function first_two( readonly a as Int64[] ) as View( of Int64[] )
	return a.view( 0, 2 )
endfunction

var v = first_two( values )      ' values cannot be changed while v is used
```

* Every `return` has to view what the signature says. A view of a local, or one that cannot be followed back to the signature, is an error
* What is viewed has to be stored in a variable of the parameter's type, not a temporary, and cannot outlive the view
* A `MutableView` has to come from a `mutable` parameter or the object
* A parameter that the result views is passed by reference. A plain parameter is never viewed, as the function may change its own copy
* A view borrows until the end of its scope, not its last use. A `scope` block ends one sooner
* An operator, a property, a lambda and a function used as a value cannot return views
* An object cannot be given a view of what it owns itself, as changing, moving or copying it would leave the view behind. A view of something else, and less of a view it holds, are fine
* A parameter's storage, and the object's own, are only lent for a call. Nothing that outlives the call, such as a member or a `mutable` parameter, can keep a view of them, as the caller would not know to leave them alone. A function that keeps a view takes a view, as `keep( a as View( of Int64[] ) )`, and the caller's `keep( values.view( ) )` holds `values`
* A call that can change an object able to hold views, by a method that changes its object or through a `mutable` parameter, keeps a view it is given only if the body can leave it behind, as by storing it in a member. The compiler reads the body to find out, so a method that only reads or copies what it is given holds nothing. Where it cannot see, as through a function value, a lambda that captures a view, a built-in or a function that calls itself, the view is taken to be kept: what it is of stays locked until the object's scope ends, and it cannot outlive what it views

### Fixed Arrays
* `Type[const size{, size...}]` is an array whose size is part of its type, like C's `int v[4]` or C++'s `std::array`.  Its elements are held in place: in its stack frame, or inside the object that has it.  It has no heap storage
  * Each size is a constant the compiler works out: an integer literal, a `const` (including a class's, and one worked out by running code), or `+`, `-`, `*`, `/` and `%` of them.  It must be at least 1
  * `Int32[const 4]` and `Int32[]` are different types, and so are `Int32[const 4]` and `Int32[const 5]`
* `var a as Int32[const 4]` makes one with each element default constructed, so a class element needs a constructor that takes no arguments.  An array literal with one element for each makes one: `var b = { 1, 2, 3, 4 } as Int32[const 4]`, or a literal where a fixed array is expected, such as a `return` or an argument.  With several sizes, the elements are listed with the last index changing fastest
* `a[i, j]` takes one index for each size.  A constant index out of range is a compile error; one worked out when the program runs is checked then, as for any array
* `foreach` visits every element, with the last index changing fastest
* Copying copies each element, and moving one moves each element.  A class that has a fixed array of itself would contain itself, which is an error
* The methods are those that do not change the size: `size()`, the total number of elements, `size( dim )`, `rank()`, `is_empty()`, `fill( value )`, and for one dimension `reverse()`, `slice( start )`, `slice( start, count )` (which gives a `Type[]`), `find`, `find_any`, `matches_at`, `sort`, `unstable_sort`, and `contains` for any number.  The others are a compile error that suggests `Type[]`
* A fixed array can be given to a read-only `Type[]` parameter, or `Type[,]` when it has two sizes, and so on.  The function sees its elements without a copy, unless it changes its parameter, which then has its own copy.  A `mutable` parameter has to be the fixed array's own type, as a `Type[]` could change size.  `a as Int32[]` copies the elements into an array whose size can change
* A fixed array uses stack space for all of its elements.  One variable or temporary of more than 65536 bytes is a compile error, so that a large array does not crash the program; `--stack-limit=bytes` changes the limit.  A large array belongs in a `Type[]`
* `std.refl.typename` gives `Int32[const 2, 3]`, `std.refl.rank` the number of sizes, and `std.refl.elementtype` the element type
* In a `layout c` class it is a C array, and passed to foreign code it is a pointer to its first element (see [Foreign Function Interface](ffi-and-unsafe.md#foreign-function-interface))

```basic
const width = 3

class Grid
	var cells as Int32[const 2, width]
endclass

function Total( values as Int64[] ) as Int64     ' takes Int64[const n] too
	var sum = 0
	foreach v in values
		sum = sum + v
	next
	return sum
endfunction

function Main( ) as Int32
	var g = Grid( )
	g.cells[1, 2] = 42                      ' two indexes, one for each size
	var squares as Int64[const 4]
	for i = 0 to 4
		squares[i] = i * i
	next
	std.io.println( "{} {}", Total( squares ), g.cells.size( ) )    ' 14 6
	return g.cells[1, 2] as Int32
endfunction
```
