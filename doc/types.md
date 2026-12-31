# Fundamental Types

[← Back to README](../readme.md)

## Contents

- [Numeric Types](#numeric-types)
  - [Conversions](#conversions)
  - [Arithmetic](#arithmetic)
- [Other Types](#other-types)
- [Values as Bits](#values-as-bits)
- [Vectors](#vectors)
- [Literals](#literals)

---

## Built-in types in std

The types built into the language, such as `Int32`, `Float64`, `Boolean`, `Byte` and `Char8`, are in `std` and are also global: `std.Int32` is `Int32`. `std.Any` is the exception, and is only in `std`, as are `std.ErrorType` and `std.Task`. Write the `std` name where a nearer type has the same name, such as inside a namespace with its own `Byte`

## Numeric Types
* `Int8` `UInt8`
* `Int16` `UInt16`
* `Int32` `UInt32`
* `Int64` `UInt64`
* `Int128` `UInt128` 
* `Float32` `Float64`

* An integer literal is an `Int64`, or an `Int128` when it is outside `Int64`'s range, unless the context gives it another type, e.g. `UInt64(18446744073709551615)`.  A `u` or `U` suffix makes it unsigned (`UInt64`, or `UInt128` above `UInt64.Max`), e.g. `128u` or `&HFFU`.  A literal that does not fit its type is a compile error
* A suffix can give a literal its type, in either case: `i8`, `i16`, `i32`, `i64`, `i128`, `u8`, `u16`, `u32`, `u64`, `u128`, `fp32` or `fp64`, e.g. `100i8`, `&HFFu8` or `0.5fp32`.  It has that type wherever it is, as a variable does: it widens where that is allowed, e.g. `5i32` can be used as an `Int64`, but not as an `Int8`.  `5i32` is like `5 as Int32`, except that it is a compile error when it does not fit
  * A negative number's minus is part of the literal, so `-128i8` is the lowest `Int8`
  * A whole number can have `fp32` or `fp64`, e.g. `10fp32`.  A number with a `.` or an exponent can have only those.  `&H` and `&B` numbers cannot have them
* A floating point literal is a `Float64` unless the context gives it another type
* All numeric types default to 0 in their representation

### Conversions
* The only implicit conversions are widening ones that keep the signedness: e.g. `Int8` to `Int32`, `UInt16` to `UInt64`, and `Float32` to `Float64`
* There are no implicit sign changes and no implicit conversions between integers and floating point.  These need `as`
* `as` checks the conversion: a value that does not fit the target type is a precondition violation and terminates the program
* `as` is the only way to request a conversion.  The conversions between numeric types are built in, and a value converts to its own type.  A class declares the others:
  * `operator as Type`, a member of the class, converts `self` to `Type`.  It takes no parameters and cannot change `self`.  A class has at most one for each type
  * A constructor of a class that takes one argument converts that argument to the class.  `98.6 as Celsius` is `Celsius( 98.6 )`
* `x as Type` calls `x`'s `operator as Type`, or else the constructor of `Type` that takes `x`.  When both exist the conversion is declared twice, which is a compile error.  A constructor whose parameter is untyped is used only when no other conversion exists, so a class's own conversion takes the place of a generic one
* A conversion between two types that are not classes of the program, such as a `Boolean` to an `Int64`, is a function
* Conversions are never implicit and never chained: `a as B as C` converts twice, as written
* Like the built in conversions, a conversion only fails when it is given a value it cannot convert, which is a precondition violation.  A conversion that can fail for other reasons, such as parsing a number from a `String`, is a function that throws, e.g. `ParseInt64( s )`

```basic
class Fahrenheit
  var degrees = 0.0
endclass

class Celsius
  private var degrees = 0.0

  function Celsius( d as Float64 )         ' Float64 as Celsius
    degrees = d
  endfunction

  operator as Fahrenheit                   ' Celsius as Fahrenheit
    var f as Fahrenheit
    f.degrees = degrees * 9.0 / 5.0 + 32.0
    return f
  endoperator
endclass

function Main( ) as Int32
  var c = 98.6 as Celsius
  var f = c as Fahrenheit
  std.io.println( f.degrees )              ' 209.48
  return 0
endfunction
```

### Arithmetic
* When two integers of different sizes are combined, the result has the type of the larger.  Combining signed with unsigned is a compile error
* Integer `/` truncates toward zero and `%` is the remainder.  Division by zero is a precondition violation
* Each integer type has its lowest and highest value as constants, e.g. `Int32.Min` and `UInt8.Max`.  They also work on what stands for a type, such as `T.Max` in a generic function
* What integer `+`, `-`, `*`, `/`, `%` and negation do when the result does not fit depends on how the program is compiled.  It is never undefined, and it is the same for signed and unsigned types and for the lanes of vectors:
  * With `-O0`, the default, it is a precondition violation and stops the program
  * With any other optimization level it wraps, modulo 2<sup>N</sup>: `Int32.Max + Int32.Max` is `-2`, as `UInt32.Max + UInt32.Max` is `4294967294`.  `Int32.Min / -1` is `Int32.Min`, and `Int32.Min % -1` is 0
  * `-ftrapv` always stops the program, and `-fwrapv`, or `-fno-trapv`, always wraps.  When several are given, the last one counts
  * Negating an unsigned number always wraps
  * A constant worked out while compiling cannot overflow: it is a compile error, however the program is compiled
* The integers' member functions say what they do instead, and do the same however the program is compiled.  These are the ones of `add`, and the table after the example has the other operations:

| Function | When the result does not fit |
|----------|------------------------------|
| `n.add_checked( m )` | A precondition violation |
| `n.add_wrapped( m )` | The result modulo 2<sup>N</sup> |
| `n.add_saturated( m )` | The nearest value of the type, its `Min` or `Max` |
| `n.add_overflowing( m )` | A `std.Overflowing( of T )`, whose `value` is the wrapped result and whose `overflowed` is whether it did not fit |
| `n.add_carrying( m, carry )` | `n + m + carry`, for unsigned integers, with a `Boolean` carry: a `std.Carrying( of T )`, whose `value` is the wrapped sum and whose `carry` is what to add to the next limb up |
| `n.sub_borrowing( m, borrow )` | `n - m - borrow`: a `std.Borrowing( of T )`, whose `value` is the wrapped difference and whose `borrow` is what to take from the next limb up |
| `n.mul_carrying( m, addend, carry )` | `n * m + addend + carry`, of up to 64 bits, which twice the width of `n` always holds: a `std.Multiplying( of T )`, whose `value` is the low half and whose `carry` is the high half |
| `n.try_add( m )` | An [`Optional`](stdlib.md#optional-values) with nothing |

```basic
function Main( ) as Int32
	var n = Int32.Max
	std.io.println( n.add_wrapped( 1 ) )             ' -2147483648
	std.io.println( n.add_saturated( 1 ) )           ' 2147483647
	std.io.println( n.try_add( 1 ).has_value( ) )    ' false
	return 0
endfunction
```

| Operation | Forms | |
|-----------|-------|-|
| `add`, `sub`, `mul`, `div`, `rem` | All five | The operators `+`, `-`, `*`, `/` and `%` |
| `negate` | All five | Signed integers only |
| `abs` | All five, and `n.abs( )` | Signed integers only |
| `div_euclid`, `rem_euclid` | All five, and `n.div_euclid( m )` | Euclidean division: the remainder is never negative.  `( -7 ).div_euclid( 2 )` is -4 and `( -7 ).rem_euclid( 2 )` is 1, where `-7 / 2` is -3 and `-7 % 2` is -1 |
| `pow` | All five, and `n.pow( e )` | `e` is any integer.  A negative one is a precondition violation, or nothing from `try_pow` |
| `shl`, `shr` | `_checked`, `_wrapped`, `_overflowing` and `try_` | Shifts by any integer.  What must fit is the count, which is from 0 to less than the width; the wrapped value takes it modulo the width.  Bits shifted out are discarded |

* A form without an ending, such as `n.pow( e )`, does what the operators do when the result does not fit
* A number that does not fit is a bug where it always should, so it is a precondition violation and not an error that is thrown. Where it might not, such as with numbers from input, use a `try_` form, and `value_or_throw` to throw an error: `price.try_mul( count ).value_or_throw( std.ErrorType( "The order is too large" ) )`
* Dividing by zero is a precondition violation in all of them, except that the `try_` ones give nothing
* [Vectors](#vectors) of integers have them too, except the `_overflowing` and `try_` forms and the carrying ones, and work lane by lane
* `std.add_overflows( a, b )`, `std.sub_overflows`, `std.mul_overflows` and `std.div_overflows` only ask whether an operation would overflow

The other member functions of integers.  Those about bits use two's complement, and counts are `Int64`:

| Function | Result |
|----------|--------|
| `n.count_ones( )`, `n.count_zeros( )` | How many bits are 1 or 0 |
| `n.count_leading_ones( )`, `n.count_leading_zeros( )` | How many are from the highest bit down |
| `n.count_trailing_ones( )`, `n.count_trailing_zeros( )` | How many are from the lowest bit up |
| `n.rotate_left( count )`, `n.rotate_right( count )` | The bits moved around by any integer, modulo the width |
| `n.reverse_bits( )`, `n.swap_bytes( )` | The bits, or the bytes, in the opposite order |
| `n.ilog2( )` | The logarithm of base 2, rounded down.  A number that is not more than 0 is a precondition violation, or nothing from `n.try_ilog2( )` |
| `n.abs_diff( m )` | The distance between two numbers, as the unsigned type of the same size, so it always fits |
| `n.unsigned_abs( )` | Signed only.  The magnitude as the unsigned type, so it always fits |
| `n.signum( )`, `n.is_positive( )`, `n.is_negative( )` | Signed only.  `signum` is -1, 0 or 1 |
| `n.as_unsigned( )` | Signed only.  The same bits as the unsigned type of the same size.  `n.as_exact_unsigned( )` is a precondition violation when `n` is negative, and `n.try_as_unsigned( )` gives nothing |
| `n.as_signed( )` | Unsigned only.  The same the other way, with `n.as_exact_signed( )` and `n.try_as_signed( )` for when the number is more than the signed type's `Max` |
| `n.is_power_of_two( )` | Unsigned only |
| `n.next_power_of_two( )` | Unsigned only.  The smallest power of 2 that is not less, which is 1 for a 0.  One that does not fit does what the operators do, and wraps to 0.  `n.try_next_power_of_two( )` gives nothing |

The integer types have functions too, which make one of any other integer, or of bytes.  They also work on an alias, and on `T` in a generic function:

| Function | When the number does not fit |
|----------|------------------------------|
| `Int8.from_checked( n )` | A precondition violation, like `n as Int8` |
| `Int8.from_wrapped( n )` | Keeps the lowest bits: `Int8.from_wrapped( 200 )` is -56 |
| `Int8.from_saturated( n )` | The nearest, `Int8.Min` or `Int8.Max` |
| `Int8.from_overflowing( n )` | A `std.Overflowing( of Int8 )` |
| `Int8.try_from( n )` | An `Optional` with nothing |
| `Int32.from_bytes_le( bytes, start )`, `Int32.from_bytes_be( bytes, start )` | The integer in a `Byte[]` from `bytes[start]`, lowest or highest byte first.  `start` is 0 when it is left out.  Too few bytes are a precondition violation |

#### Algebraic floating point operations
`Float32`, `Float64` and vectors of them have the operators `alg_add` `alg_sub` `alg_mul` `alg_div`, which have the precedence of `+` `-` `*` `/`.  `a alg_add b` is the same as `a.algebraic_add( b )`, and the others are `algebraic_subtract`, `algebraic_multiply` and `algebraic_divide`.  They are `+`, `-`, `*` and `/`, except that the compiler may treat them as it would in algebra: regroup them, such as adding a loop's values a vector at a time, and fuse a multiply with an add into one instruction.  `algebraic_divide` may also multiply by `1 / b`.  The result is rounded differently depending on what the compiler does, so it can differ between CPUs and optimization levels.  The operators are never changed this way, and `std.math.multiply_add` always fuses

```basic
total = total alg_add x alg_mul y
```

## Other Types
* `Boolean`
  * Has values `true` or `false` and defaults to `false`
  * Only a `Boolean` can be used as a condition, e.g. in `if` or `while`
* `String`
  * Has a default value of `""` or empty
  * Strings are text, not bytes.  They are Unicode and stored as UTF-8
  * There is a single string type.  A read-only `String` parameter already acts as a view, and substrings passed to read-only parameters behave as if copied, so the compiler may pass a view instead
  * The elements of a `String` are `Char`s, user-perceived characters.  `s[i]` is the `i`th `Char` and `s.size()` is the number of `Char`s, e.g. `"é"` has a `size()` of 1 whether it is stored as one code point or as `e` followed by a combining accent
  * `s.code_points()` and `s.code_units()` give the string's code points and its UTF-8 code units, as `CodePoint[]` and `Char8[]`
  * `s.read( work )` calls `work` with the code units as a read-only `Char8[]` without copying them, which is quicker than `s.code_units()`, e.g. `text.read( function( units ) std.io.println( units.size( ) ) )`.  `work` cannot change `s`
  * Equality compares text: canonically equivalent strings are equal, such as the two forms of `"é"` above.  Ordering compares the strings' normalized code points and is not locale aware
  * A `String` remembers whether it is already normalized, as most text is, so only the first comparison of each has to find out.  After that their code units are compared directly.  Changing the string makes it forget
  * Character boundaries and equivalence follow the Unicode version the compiler was built with
  * `s[i]` and `size()` do not rescan the string each time.  A string records when it is all ASCII without `"\r\n"`, in which case each unit is a `Char`; otherwise the first use of `size()` or `s[i]` goes through it once, and caches its `Char` count and the offset of every 64th `Char`.  It also remembers where the last `Char` used ends, so using them in order does not search for them.  Changing a string discards these.  `foreach c in s` takes constant time per `Char`
  * `s[i] = c` replaces a `Char`, `s.append( x )` adds a `String` or a `Char`, and `+` joins a `String` with either
  * Foreign strings are converted to and from `String` at the FFI boundary (see [Strings](ffi-and-unsafe.md#strings))
  * `String` is a class in the prelude, written with a [union](ffi-and-unsafe.md#unions) and [raw memory](ffi-and-unsafe.md#raw-memory-and-views), though the compiler knows its layout, as it makes the `String`s of literals.  It is 32 bytes, and text of up to 22 code units is kept inside it, without using the heap.  That is enough for any integer.  Longer text is on the heap.  `code_units()` gives a copy
  * `String( units as Char8[] )` makes a string from UTF-8 units.  Units that are not valid UTF-8 are a precondition violation
  * `String( units, std.optimization.promise_valid_data )` is the same for units, or bytes, that the caller promises are valid UTF-8.  Only a debug build checks them.  It is the one exception to an `unsafe` function being safe whatever it is given: a broken promise gives a `String` of wrong `Char`s, or a later precondition violation, though never a read outside the text
  * Numbers and `Boolean`s convert to `String` with `as`, e.g. `5 as String`:
    * Integers are written in decimal, e.g. `-42`, up to `Int128` and `UInt128`
    * Floats are written as the shortest text that reads back as the same value, e.g. `0.1`, `1e+16` or `0.30000000000000004`.  A whole number keeps `.0`, e.g. `2.0`, so it still reads as a float.  The others are `inf`, `-inf` and `nan`.  The locale is never used
    * `Boolean`s are `true` and `false`
    * A `Char8` or `Byte` does not convert, as it is neither a number nor text
  * `text as Byte[]` gives the bytes of its UTF-8, and `String( bytes )` or `bytes as String` makes a string from them.  Bytes that are not valid UTF-8 are a precondition violation
  * Input, such as from a file or the network, is `Byte[]`, and might not be valid UTF-8.  `std.try_decode_utf8( bytes )` gives an `Optional( of String )`, which is empty when it is not. To throw instead, use `std.try_decode_utf8( bytes ).value_or_throw( std.ErrorType( "Not UTF-8" ) )`
  * The units of a string literal that does not fit inside a `String` are in read-only data, which it borrows: copying it copies no units, and the first change copies them to the heap
  * The whole `String` of a literal is a constant.  One that is all ASCII is used in place when it is only read, so passing it to a function builds nothing at run time.  Others are copied first, without their units, as a `String` remembers where its `Char`s are
  * The Unicode rules, for graphemes, normalization and UTF-8, come from [utf8proc](https://github.com/JuliaStrings/utf8proc), which compiled programs that use them are linked with
* `Char` A user-perceived character, a Unicode extended grapheme cluster, the element type of `String`.  It can hold more than one code point.  It is a class in the prelude.  It is made from a `String` or a `CodePoint`, converts to a `String` with `as`, compares like a `String`, and has `code_points()` and `code_units()`
* `CodePoint` A Unicode scalar value, the element type of `s.code_points()`
* `Char8` A UTF-8 code unit, the element type of `s.code_units()`.  A code unit is part of the encoding of a character, not a character
* `Char8` and `CodePoint` are text, not numbers.  They compare with their own type, `=`, `<>`, `<`, `<=`, `>` and `>=`, in code unit or code point order, and have no arithmetic.  `as` converts them to and from integers, checked like the numeric conversions; a `CodePoint` must also be a Unicode scalar value, at most `&H10FFFF` and not a surrogate
* `Byte` an 8bit type that has no operations other than can be converted to other 8bit types, such as `Int8`/`UInt8`/`Char8`.  It is data that is not known to be text

## Values as Bits
`std.bit_cast( T, value )` is the `T` that has the same bits as `value`:
```basic
class Point
	var x = 0.0 as Float32
	var y = 0.0 as Float32
endclass

function Main( ) as Int32
	var bits = std.bit_cast( UInt64, 1.0 )
	std.io.println( "{:x}", bits )                             ' 3ff0000000000000
	std.io.println( std.bit_cast( Float64, bits ) )            ' 1.0
	var point as Point
	point.y = 2.0
	var bytes = Byte[20]
	std.write_as( point, bytes, 4 )
	std.io.println( std.read_as( Point, bytes, 4 ).y )         ' 2.0
	return 0
endfunction
```

| Function | Description |
|----------|-------------|
| `std.bit_cast( T, value )` | The `T` with the bits of `value`.  Types of different sizes are a compile error |
| `std.read_as( T, bytes, start )` | The `T` whose bytes are in a `Byte[]` from `bytes[start]` |
| `std.write_as( value, bytes, start )` | Puts the bytes of `value` in a `Byte[]` from `bytes[start]`, which must exist |
| `n.to_bytes_le( )`, `n.to_bytes_be( )` | The bytes of an integer, lowest or highest first, e.g. a `Byte[const 4]` for an `Int32`.  `Int32.from_bytes_le` and `from_bytes_be` are the opposite |

* They work with types that are only their bits: numbers, `Boolean`, `Byte`, `Char8`, `CodePoint`, enums, numeric vectors (not mask vectors), and fixed arrays and non-empty classes of those.  A class cannot have a `private` member, a destructor or a copy constructor, or be `layout union`
* What refers to memory is more than its bits, such as a `Handle`, a `String` or an array whose size can change, and so is a class that has one.  Using one is a compile error that says why.  `std.bit_cast` never uses a class's `operator as Byte[]`, so for the bytes of a `String` use `text as Byte[]`
* No constructor runs.  Bits that are not a value of a type, such as a `Boolean` that is 2, a number that an enum does not list, or a surrogate `CodePoint`, are a precondition violation, as are bytes outside the array
* The bytes are as they are in memory, so they depend on the target's byte order.  For a file or the network use `to_bytes_le` and the like.  `start` is 0 when it is left out, and need not be aligned
* The compiler chooses the order of a class's members, unless it is `layout c`.  Padding between them is written as 0

## Vectors
SIMD vectors are built in: several lanes of one number type, worked on together.  The compiler turns them into the target's vector instructions, such as SSE, AVX and AVX-512 or NEON, and splits a vector wider than the CPU's registers into smaller ones, so every vector type works on every target.  As `-march=native` is the default, a program uses the widest instructions of the machine it is built on

* The vector types are in `std.simd`: a vector type is its lanes' type and their number, e.g. `std.simd.Float32x4`, `std.simd.Float64x2`, `std.simd.Int32x8` or `std.simd.UInt8x16`.  Below they are written as after `alias simd = std.simd`, e.g. `simd.Float32x4`, and `alias Float32x4 = std.simd.Float32x4` names one without its namespace.  The lanes are any number type up to 64 bits, their number is a power of two from 2, and a vector is at most 512 bits
* A mask, the result of comparing vectors, has `Boolean` lanes, e.g. `simd.Booleanx4`
* Vectors are values, like numbers: they are copied, have no lifetime of their own, and can be members, array elements and `mutable` parameters.  `var v as simd.Float32x4` is all zeros
* `simd.Float32x4( 1.0, 2.0, 3.0, 4.0 )` gives each lane, and `simd.Float32x4( 0.5 )` gives every lane the same value
* `simd.Float32x4( values, index )` loads `values[index]` to `values[index + 3]` from a 1-D `Float32[]`, fixed array (`Float32[const 8]`), or contiguous `View` / `MutableView`.  A vector of `UInt8` lanes also loads from `Char8[]`, `Byte[]`, contiguous views of them, or `std.Char8View`.  `std.simd.store( v, values, index )` writes the lanes back to a `mutable` 1-D array or a contiguous `MutableView` of the vector's lane type (or `Char8` / `Byte` for `UInt8` vectors).  The whole range is checked once: an element that does not exist is a precondition violation
* `v[lane]` reads a lane and `v[lane] = x` writes one.  A lane that does not exist is a compile error when the lane is a constant, and a precondition violation otherwise.  A mask's lanes can only be read
* Operators work lane by lane: `+`, `-`, `*`, `/`, `%`, negation, comparisons, which give a mask, and for integer lanes `&`, `|`, `^`, `!`, `<<` and `>>`.  They follow the rules for numbers: what does not fit in an integer lane stops the program or wraps (see [Arithmetic](#arithmetic)), and a division by zero or a shift that is too large in any lane is a precondition violation
* A number combines with every lane, e.g. `v * 2.0`, when its type widens to the lanes' type.  Vectors combine only with their own type: `simd.Float32x4 + simd.Float64x4` is an error, and `as simd.Float64x4` converts
* Vectors of integers have the [member functions of integers](#arithmetic), except the `_overflowing` and `try_` forms, e.g. `v.add_saturated( 1 )` or `v.count_ones( )`:
  * Each lane of the result is what the number in it would give.  Counts are in the lanes' own type, and `is_positive`, `is_negative` and `is_power_of_two` give a mask
  * A precondition violation in any lane stops the program
  * The argument is a vector of the same type, or a number for every lane.  The power of `pow` is always one number
  * Vector types have `from_checked`, `from_wrapped` and `from_saturated`, which take a vector of integers with as many lanes, e.g. `simd.Int8x4.from_saturated( v )`
* Masks combine lane by lane with `and`, `or`, `xor` and `not`, which always evaluate both operands, and compare with `=` and `<>`.  A mask is not a `Boolean`, so `if a < b then` is an error; `std.simd.any( a < b )` and `std.simd.all( a < b )` test its lanes
* `as` converts each lane between vectors with the same number of lanes, checked like the number conversions, e.g. `simd.Float32x4( 2.5 ) as simd.Int32x4`.  `v as String` gives its lanes in brackets, e.g. `(1.0, 2.0, 3.0, 4.0)`

The functions for them are in two namespaces:

| Function | Description |
|---|---|
| `std.simd.lanes( v )` | The number of lanes, as an `Int64` |
| `std.simd.sum( v )`, `product( v )` | The lanes added or multiplied.  Floating point lanes are combined in whatever order is fastest for the target, so the result can differ slightly between targets; combine lanes yourself for a fixed order |
| `std.simd.smallest( v )`, `largest( v )` | The smallest or largest lane.  For floating point, NaN when any lane is NaN |
| `std.simd.select( mask, a, b )` | Each lane of `a` where the mask is `true`, otherwise of `b`.  With a `Boolean` and two numbers, one of them |
| `std.simd.any( mask )`, `all( mask )` | Whether any lane, or every lane, is `true` |
| `std.simd.is_zero( v )` | Whether every lane of an integer vector is 0 |
| `std.simd.bits( mask )` | The lanes of a mask as the bits of a `UInt64`, 1 where one is `true`.  Lane 0 is the lowest bit, so `std.math.count_trailing_zeros` of it is the first `true` lane |
| `std.simd.from_bits( MaskType, bits )` | The inverse of `bits`: a mask of `MaskType` whose lane `n` is bit `n` of `bits` |
| `std.simd.pack_bits( m0, m1 )`, `pack_bits( m0, m1, m2, m3 )` | Packs two `Booleanx32` or four `Booleanx16` masks into one `UInt64` (`m0` in the lowest bits) |
| `std.simd.shuffle( v, lanes... )`, `shuffle( a, b, lanes... )` | A vector of the numbered lanes, which are constants: `a`'s lanes are numbered first, then `b`'s.  There can be more or fewer lanes than `v` has, e.g. `shuffle( v, 3, 2, 1, 0 )` reverses a `simd.Float32x4`, and `shuffle( v, 0, 1 )` is a `simd.Float32x2` of its first half |
| `std.simd.swizzle( table, indices )` | Dynamic byte lookup: lane `n` is `table[indices[n]]` when `indices[n] < lanes`, else 0 (`UInt8`/`Int8` table, `UInt8` indices, hardware lowered for 16, 32 and 64 bytes) |
| `std.simd.lookup16( table16, indices )` | 16-byte table lookup per 128-bit lane: lane `n` is `table16[indices[n] & 15]` for `UInt8x16`, `UInt8x32` or `UInt8x64` |
| `std.simd.mul_high( a, b )` | Upper half of lane-by-lane widening integer multiply `(a * b) >> bits` for 8-, 16- or 32-bit integer vectors (`vpmulhuw`/`vpmulhw` on x86-64) |
| `std.simd.mul_add_pairs( v, w )` | Widening pairwise multiply-add: `result[n] = v[2n] * w[2n] + v[2n + 1] * w[2n + 1]` (`UInt8x16 -> UInt16x8`, `UInt16x8 -> UInt32x4`, `Int16x8 -> Int32x4`) |
| `std.simd.pack_saturated( low, high )` | Narrowing saturating pack of two 128-bit integer vectors into one (`UInt32x4 -> UInt16x8`, `UInt16x8 -> UInt8x16`, `Int32x4 -> Int16x8`, `Int16x8 -> Int8x16`) |
| `std.simd.load_partial( T, values, index, count )` | Loads `count` lanes (`0 <= count <= lanes( T )`) from `values[index]` on into `T`, zeroing the remaining lanes |
| `std.simd.load_low( T, values, index )` | Loads 64 bits (half the lanes) from `values[index]` on into the low half of a 128-bit vector `T`, zeroing the high half |
| `std.simd.store( v, values mutable, index )` | Writes the lanes to `values[index]` on (1-D array or contiguous `MutableView`) |
| `std.simd.prefix_xor( bits )` | Bit `n` of the result is the XOR of bits `0..n` of `bits` (carry-less multiply when available, shift ladder otherwise) |
| `std.simd.compress_bits( values, selection )` | Packs the bits of `values` selected by `selection` into the low bits (`PEXT` on BMI2, scalar loop otherwise; also accepts masks) |
| `std.simd.flatten_bits( bits, base, out, start )`, `flatten_bits_dense`, `flatten_mask` | Writes `base + n` (as `UInt32`) or `n` (as `UInt8`) for each set bit `n` in `bits`, returning the count; `flatten_bits` requires room for `std.simd.flatten_bits_capacity` (64) entries |
| `std.simd.native_byte_lanes( )` | Native byte-vector width for the target CPU: 64 on AVX-512BW, 32 on AVX2, 16 otherwise |
| `std.math.min( a, b )`, `max( a, b )` | The smaller or larger of two values of one type that has a `<`, such as numbers, `String`s or a class with its own `operator <`, or of each lane of two vectors.  Of two equal integers, `String`s or objects, the first.  For floating point, NaN when either is NaN, on every target |
| `std.math.abs( x )` | The magnitude, of signed integers and floating point.  The minimum value of an integer type stays itself |
| `std.math.sqrt`, `floor`, `ceil`, `round` | The square root, and rounding to a whole number down, up, or to the nearest with halves away from zero.  Floating point only |
| `std.math.reciprocal_sqrt_estimate( x )` | A fast estimate of `1 / sqrt( x )`, for `Float32` and vectors of it.  On x86-64 and AArch64 it is the CPU's estimate, good to about 8 to 12 bits, so results differ between CPUs; refine it, e.g. with Newton's method.  Elsewhere it is `1 / sqrt( x )` |
| `std.math.gcd( a, b )`, `lcm( a, b )` | The largest number that divides both, and the smallest that both divide.  `Int64`s more than 0 only |
| `std.math.multiply_add( a, b, c )` | `a * b + c`, rounded once |
| `std.math.count_trailing_zeros( bits )`, `count_ones( bits )` | Of a `UInt64`, not a vector: the position of the lowest bit that is 1, which is 64 when there is none, and how many are 1 |

The other `std.math` functions take numbers as well as vectors, e.g. `std.math.sqrt( 2.0 )`.  Their arguments must have the same type, so `std.math.min( x, y )` with an `Int32` `x` and an `Int64` `y` needs `y as Int32`.  Passing vectors to C is not implemented yet

```basic
alias simd = std.simd

function Main( ) as Int32
	var prices = { 1.0, 2.5, 4.0, 8.0 } as Float32[]
	var v = simd.Float32x4( prices, 0 )
	var discounted = simd.select( v > 3.0, v * 0.5, v )
	std.io.println( discounted )                          ' (1.0, 2.5, 2.0, 4.0)
	std.io.println( simd.sum( discounted ) )              ' 9.5
	return 0
endfunction
```

## Literals
* Integers can be written in decimal, hexadecimal `&H1F`, or binary `&B1010`.  `_` can be used as a digit separator, e.g. `1_000_000`
* A number can have a suffix that gives its type, e.g. `42u8` or `1.5fp32`, see [Numeric Types](#numeric-types)
* Floating point literals support decimal digits, scientific notation such as `1e+16` or `1.5e-3`, and the special values `inf`, `-inf`, and `nan`
* String literals use C style escapes, e.g. `"Line\n"`: `\a` `\b` `\f` `\n` `\r` `\t` `\v` `\\` `\"` `\'` `\?`, a UTF-8 code unit as `\xHH` or up to three octal digits, and a code point as `\uHHHH` or `\UHHHHHHHH`.  Any other escape, or a literal that is not valid UTF-8, is a compile error
* There are no character literals; use `Char( "a" )` or `CodePoint( "a" )`.  The string must hold exactly one `Char` or code point
* An interpolated string, as in VB.NET and C#, is `$"..."`, with expressions in `{}` where their text goes, e.g. `$"{name} is {age:>3}"`.  See [Interpolated Strings](stdlib.md#interpolated-strings)
* A raw string literal, as in C++, is `R"(` ... `)"`, and has its text exactly as written: there are no escapes, it can span lines, and line endings are not changed, so a CRLF stays a CRLF
  * A tag between the `"` and the `(` must be repeated after the `)`, as in `R"sql(` ... `)sql"`.  The literal ends only there, so its text can have `)"` in it.  A tag can also say what the text is; it has no other meaning
  * A tag is at most 16 ASCII characters, without spaces, `(`, `)`, `\` or control characters.  The `R` is upper case, directly before the `"`

```basic
var path = R"(C:\new\table)"
var query = R"sql(
    select "name" from users
)sql"
```
