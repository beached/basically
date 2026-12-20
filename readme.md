# Basically

## A new take on BASIC

* Each statement is a single line, unless the line ends in a `\`, with optional whitespace after
* Builtin statements are case insensitive

## Fundamental types:

### Numeric Types
* `Int1` `UInt1`
* `Int8` `UInt8`
* `Int16` `UInt16`
* `Int32` `UInt32`
* `Int64` `UInt64`
* `Int128` `UInt128` 
* `Float32` `Float64`

* The default integral type is the smallest needed to represent the numeric literal unless specified and generally signed unless it is out of range of the largest type
* All integrals will implicitly convert to a larger size when passed to a function or op but must be explicitly narrowed via AS
* All numeric types default to 0 in their representation
* The default floating point type is Float64 unless specified

### Other Types
* `Boolean`
  * Has values `TRUE` or `FALSE` and defaults to `FALSE`
* `String`
  * Has a default value of `""` or empty
* `Char` The element type of `String`
* `Byte` an 8bit type that has no operations other than can be converted to other 8bit types, such as `Int8`/`UInt8`

### Arrays
* Arrays are contiguous ranges of elements.  Square brackets are used for everything to do with arrays, parentheses are only for calls and construction.
* The type of an array of `Type` is written `Type[]`, e.g. `args AS String[]`.  A multidimensional array type is written with commas, e.g. `Int32[,]`
* An array is created with `Type[Count{, Count...}]{(...)}`, where each `Count` is the number of elements in that dimension, e.g. `Int32[3,4]`
  * Each element is default constructed unless constructor arguments are given, in which case every element is constructed with them
  * `Type[0]` is an empty array
* Elements are accessed by index via `array[index{, index...}]`.  Indices start at 0
* Array literals can be specified via braced lists `{...}`
  * The types must all be the same or numeric.  If numeric, they will be of the type of the smallest integer type that fits them all, or an error if none satisfies that.
  * The type can be specified via `AS` with the array type
* If the array size changes, or the array is too large, its elements will be on the heap

```basic
LET a = Int32[10]              ' 10 elements, each 0
LET b = Int32[10](7)           ' 10 elements, each 7
LET c = Int32[0]               ' empty array
LET d = {1,2,3,4}              ' 4 elements of the smallest type that fits them all
LET e = {1,2,3,4} AS Int32[]   ' 4 Int32 elements
LET x = b[3]                   ' 4th element
LET m = Float64[3,4]           ' 3x4 elements, each 0.0
m[2,3] = 1.5
b.Append( 8 )                  ' b now has 11 elements
a.Resize( 20 )                 ' a keeps its 10 elements and gains 10 more
```

#### Array Methods
* Methods never return references into the array.  Reading `array[i]` gives a copy; elements are changed by assigning to `array[i]`
* Sizes and indices are `Int64`
* An out of range index, `Pop()` on an empty array, or the wrong number of counts to `Resize` throws an `ErrorType`
* Methods that change the array, when called on a non-`MUTABLE` parameter, change a copy (see [Value and Lifetime Model](#value-and-lifetime-model))

Size and shape, for any array

| Method | Description |
|--------|-------------|
| `Size()` | Total number of elements |
| `Size( dim )` | Number of elements in dimension `dim`, counted from 0 |
| `Rank()` | Number of dimensions |
| `IsEmpty()` | `TRUE` if there are no elements |

Changing the size

| Method | Description |
|--------|-------------|
| `Resize( count {, count...} )` | Takes exactly `Rank()` counts.  Elements keep their index positions; new elements are default constructed |
| `Clear()` | Removes all elements |
| `Append( value )` | 1-D only.  Adds `value` to the end |
| `AppendAll( values )` | 1-D only.  Adds each element of the array `values` to the end |
| `Insert( index, value )` | 1-D only.  Inserts `value` before `index` |
| `Remove( index {, count} )` | 1-D only.  Removes `count` elements, default 1, starting at `index` |
| `Pop()` | 1-D only.  Removes the last element and returns it |
| `Reserve( count )` | 1-D only.  Makes room for `count` elements without changing the size |

Searching, the element type must support `=`

| Method | Description |
|--------|-------------|
| `Find( value {, start} )` | Index of the first element equal to `value` at or after `start`, default 0, or -1 |
| `Contains( value )` | `TRUE` if any element equals `value` |

Whole array

| Method | Description |
|--------|-------------|
| `Fill( value )` | Sets every element to `value` |
| `Slice( start, count )` | 1-D only.  A new array copied from `count` elements starting at `start` |
| `Reverse()` | 1-D only.  Reverses the elements in place |
| `Sort()` | 1-D only.  Sorts in place, ascending.  The element type must support `<` |

## Statements
* `LET` is used to create a variable and optionally assign a value to it
*  `LET ident = <{value}|{Type(...)}>`
*  Either a value must be assigned or the Type must be specified.  
*  If the type is a class type, that class type must have a default constructor if no value is specified
it can have a type via AS
e.g `LET x = UInt32(5)`
`Let y = 5`
`LET p = Point(1,2)`
`Let y = Float64()`

### Loops
* `FOR counter = start_expr TO last_expr {STEP by_how_much_expr}`...`NEXT`
* `FOREACH element IN group`...`NEXT`
  * When `group` is an array it must be one dimensional; multidimensional arrays are looped over by index with `FOR` and `Size( dim )`
  * `element` acts like `group[N]`, where `N` is the index of the current element: reading it reads that element, and assigning to it, or calling methods on it that change it, changes that element in `group`
  * `element` only exists for the loop body; `LET y = element` copies
  * The loop behaves as if it were an indexed loop whose condition is `N < group.Size()`, with `group.Size()` evaluated before every iteration.  Changing the size of `group` in the loop body is allowed: appended elements are visited, and removing an element at or before `N` means the element that moves into position `N` is skipped
* `WHILE condition`...`WEND`
* `REPEAT`...`UNTIL condition`

### Flow Control
* `IF...THEN...{ELSEIF...THEN}...{ELSE}`...`ENDIF`
* `SWITCH(variable)`...{`CASE value:`...BLOCK}...{`DEFAULT:`...BLOCK}...`ENDSWITCH`
  * Switches with bodies will never fallthrough.  Empty switches fallthrough to the next
### Functions
* `FUNCTION identifier({ident = <expression|Type(...)>}...) {AS ReturnType}` ... `ENDFUNCTION`
*  
*  If the return type is omitted, all return statements in the body must return the same type

### Operators
* Basically supports infix/prefix functions 
* Either a prefix unary op or a binary infix op
* `OPERATOR identifier( ident {AS Type}{, ident AS Type} ) {PRECEDENCE N} {AS ReturnType}` ... `ENDOPERATOR`
* The precedence is that of addition or subtraction
* Operators are always global

Operator Example

```basic
OPERATOR CONCAT( Lhs AS String, Rhs AS String ) AS String
  RETURN Lhs.Append( Rhs )
END OPERATOR
```

Then to use it

```basic
LET p1 = "Hello"
LET p2 = "World"
LET s = p1 CONCAT " " CONCAT p2
```

The precedence is fixed in the order specified in the following order 

| Operators               | Description                           |
|-------------------------|---------------------------------------|
|                         |                                       |
| **                      | 1  - Exponent                         | 
| + -                     | 2  - Unary Identity and negation      |
| User                    | 3  - User unary prefix operators      |
| * /                     | 4  - Multiplication and division      |
| %                       | 5  - Modular arithmetic               |
| + -                     | 6  - Binary addition and subtraction  |
| User                    | 7  - User binary infix operators      |
| << >>                   | 8  - Bit shift                        |
| =, <>, <, <=, >, >=     | 9  - Comparison                       |
| NOT !                   | 10 - Logical and Bitwise Negation     |
| AND &                   | 11 - Logical and Bitwise and          |
| OR \|                   | 12 - Logical and Bitwise or           |
| XOR ^                   | 13 - Logical and Bitwise exclusive or |
| =                       | MAX - Assignment                      | 


### Parameters
* Parameters to functions and operators behave as if they were copies and never mutate the original argument (see [Value and Lifetime Model](#value-and-lifetime-model))
* If mutation of the passed argument is needed, mark the parameter `MUTABLE`; it is then a mutable reference to the argument
* If the parameter is untyped, it will act like a generic that matches the type passed to it.  The validity of the syntax depends on the type passed and the operations it requires.

```
FUNCTION foo( value AS String MUTABLE )
    ' ...
END FUNCTION
```

### Comments
* Comments can be either a line starting, ignoring leading whitespace with `REM` or `'`

### Classes
* Classes can contain `FUNCTIONS` and variables
* `CLASS identifier`...{Variables}...{BODY}...`ENDCLASS`
* Class member variables are always typed
* Class functions with the same identifier as the type are constructors
* To refer to an objects member variables/functions use the dot notation
e.g
`my_obj.x = 5`
* To refer to current class members use `ME` 
* Code needed to cleanup after the class goes into a parameterless function that is named after the class identifier prefixed with a `~`.  Exceptions that leave the destructor expression in program termination 

Class example

```basic
CLASS Point
  ' Variables 
  LET x = Float64()
  LET y = 0.0
  
  ' Class body
  FUNCTION Point()
    ' One can optionally do things in the default ctor here.
  ENDFUNCTION
  
  FUNCTION ~Point()
    ' Put class cleanup here
  ENDFUNCTION
  
  FUNCTION Point( x, y )
    ME.x = x AS Float64
    ME.y = y AS Float64 
  ENDFUNCTION
ENDCLASS
```

Here is a class with 2 members `x` and `y`. The constructor is generic and tries to convert the parameters to `Float64`

### Errors
* Errors are communicated via exceptions that are thrown via `THROW {ErrorType(...)}`.
* The error is caught via `TRY`...BLOCK...`CATCH{( error_variable )}`...`FINALLY`...BLOCK...`ENDTRY` and can optionally ignore the `ErrorType`
* The error propagates up the stack until it reaches the global `Main` function
* Errors that escape the global main, terminate the program
* All errors have the same type, that of `ErrorType`

```basic
CLASS ErrorType
    LET code = Int32(-1)
    LET message = String()
    LET stack_trace = StackTrace() AS String
    
    FUNCTION ErrorType()
    ENDFUNCTION
    
    FUNCTION ErrorType( String message, Int64 code )
      ME.code = code
      ME.message = message
    ENDFUNCTION
    
    FUNCTION ErrorType( String message )
      ME.message = message
    ENDFUNCTION
    
    FUNCTION ErrorType( Int64 code )
      ME.code = code
    ENDFUNCTION
ENDCLASS
```

### Identifier aliases
One can create an alias of any identifier via the `ALIAS` keyword
* `ALIAS new_name = old_name`


## Value and Lifetime Model
* Every object is a value.  `LET` copies.
* The only real references are `MUTABLE` parameters.  They exist only for the duration of the call and cannot be stored or returned.
* Everything else behaves *as if* it were copied.  The compiler is free to avoid a copy when the difference cannot be observed:
  * A non-`MUTABLE` parameter may be passed as a read-only reference.  It is copied when the function mutates it, or when the same object is also passed as a `MUTABLE` argument of the same call, e.g. `f( x, x )`.
  * A value that is not used after being copied may be moved instead.
  * Returned values are built directly in the caller's storage.  Returning a reference returns a copy.
* An object's lifetime and location is that of the highest stack frame that uses it, so there is never a use outside of its lifetime.  Variable sized contents, such as those of `String` or a resized array, live on the heap and are owned by that object.
* Destructors run deterministically when an object's lifetime ends, in reverse order of declaration.  Moved-from objects are not destroyed.
* The compiler always sees the whole program.  Libraries are distributed as a binary form of their code (details TBD).

## Program Entry
* `Main` is the entry point of the program.
* There are no global variables.  The top level of a program contains only declarations: `CLASS`, `FUNCTION`, `OPERATOR` and `ALIAS`.
* `Main` takes an array of `String` holding the command line parameters and returns an `Int32` that is the program's exit code.

```basic
FUNCTION Main( args AS String[] ) AS Int32
  RETURN 0
ENDFUNCTION
```
