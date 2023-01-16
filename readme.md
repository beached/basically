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
* `Int128` `UInt128` * If supported by system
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
* Arrays are contiguous ranges of elements declared via `DIM`
e.g.
`DIM my_array{(InitialCount) AS Type{(...)}}`
* The default value is that of the default for the type
* The initial value of the elements can be specified via the Types constructor
* If no initial count is specified, the array is empty
* If the array size changes, it will be on the heap.
* If the array is too large, it will be on the heap
* Array literals can be specified via braced lists `{...}`
  e.g. `LET my_ary = {1,2,3,4}` creates an array with the elements `1,2,3,4` of size 4.  The types must all be the same or numeric.  If numeric, they will be of the type of the smallest integer type that fits them all, or an error if none satisfies that.  One can specify the type, if needed like `LET my_array = {1,2,3,4} AS Int32`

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


### Paramaters
* Parameters to functions and operators copied if written by default and do not mutate the original argument.  If mutation of the passed param is needed, one can say `MUTABLE`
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


