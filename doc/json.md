# JSON

[← Back to README](../readme.md)

`std.json` turns values into JSON text and back. The mapping is worked out from
the types when the program is compiled, so there is nothing to register and
nothing to keep in step by hand.

## Contents

- [Reading and Writing](#reading-and-writing)
- [Errors](#errors)
- [Types](#types)
- [Classes](#classes)
- [Member Annotations](#member-annotations)
- [Numbers](#numbers)
- [Enums](#enums)
- [Dates, Times, Big Integers and Bit Sets](#dates-times-big-integers-and-bit-sets)
- [Maps and Pairs](#maps-and-pairs)
- [Variants](#variants)
- [Mapping a Type You Cannot Change](#mapping-a-type-you-cannot-change)
- [Your Own Mappings](#your-own-mappings)
- [Writing by Hand](#writing-by-hand)
- [Reading by Hand](#reading-by-hand)

---

## Reading and Writing

`std.json.to_string( value )` gives the JSON of a value, and
`std.json.parse( T, source )` reads a `T` back. A class whose members are all
public needs nothing else

```basic
import std.json

class Point
	var x = 0
	var y = 0
endclass

function Main( ) as Int32
	var text = std.json.to_string( { Point( ), Point( ) } )
	std.io.println( text )                              ' [{"x":0,"y":0},{"x":0,"y":0}]

	var point = std.json.parse( Point, "{\"y\":2,\"x\":1}" )
	std.io.println( "{} {}", point.x, point.y )         ' 1 2
	return 0
endfunction
```

* The source of `parse` is a `String`, a `Byte[]` or a `std.io.MappedFile`. It
  has to hold one value and nothing else
* `std.json.write( sink, value )` writes to a sink, such as a `String`, a
  `Byte[]`, a file or `std.io.out`, without building the text first
* Members can be in any order. A key that the class has no member for is passed
  over, and when a key is repeated the first one is used

## Errors

Reading throws a `std.json.ParseError`, with a `reason`, the byte `offset` where
it was found and a `message`. Writing throws a `std.json.Error` for a value
that JSON cannot hold, such as a NaN

```basic
import std.json

class Point
	var x = 0
	var y = 0
endclass

function Main( ) as Int32
	try
		_ = std.json.parse( Point, "{\"x\":1}" )
	catch( e as std.json.ParseError )
		std.io.println( "{} at byte {}", e.reason, e.offset )     ' missing_member at byte 7
	endtry
	return 0
endfunction
```

What is read is checked in full. What is passed over, such as the value of a key
that no member has, is only checked for its structure.

## Types

| Basically                                     | JSON                                         |
|-----------------------------------------------|----------------------------------------------|
| `String`                                      | string                                       |
| `Boolean`                                     | `true` or `false`                            |
| Integers and floats                           | number                                       |
| `Byte`                                        | number                                       |
| `Byte[]`                                      | base64 string                                |
| `Char8`, `CodePoint`, `std.Char`              | string of one                                |
| Arrays, fixed size arrays, `std.HashSet`      | array                                        |
| Arrays with several sizes, such as `Int64[,]` | arrays of arrays                             |
| `std.Tuple`                                   | array with an element for each               |
| `std.HashMap`                                 | object                                       |
| `Optional` and other nullable types           | the value, or `null`                         |
| Classes                                       | object                                       |
| Enums                                         | number, or the name when [asked for](#enums) |
| Variants                                      | [a layout you pick](#variants)               |
| `std.View`, `std.Char8View`                   | array or string, written only                |

A member that is an empty `Optional` is left out, and one that the object does
not have is read as empty

```basic
import std.hash_map
import std.json
import std.tuple

class Order
	var lines as Int64[]
	var note as Optional( of String )
	var totals as std.HashMap( of String, Int64 )
	var pair as std.Tuple( of Int64, String )
endclass

function Main( ) as Int32
	var order = std.json.parse( Order, "{\"lines\":[1,2],\"totals\":{\"a\":3},\"pair\":[4,\"b\"]}" )
	std.io.println( std.json.to_string( order ) )    ' {"lines":[1,2],"totals":{"a":3},"pair":[4,"b"]}
	return 0
endfunction
```

## Classes

A class is written as an object of its members, and is read with `T( ...members )`
in the order they are declared. That needs all of its members public and no
constructor of its own. For any other class, say how it is made in a
[`std.json.Mapping` block](#mapping-a-type-you-cannot-change) with a
`construct` function.

A class with private members is refused until it says that it can be written:
`@std.json.reflect` writes its public members, `@std.json.reflect_all` all of
them, and any `std.json` annotation on a member opts it in too.

`@std.json.strict` on a class makes a key that it has no member for an error.

## Member Annotations

| Annotation                     | What it does                                               |
|--------------------------------|------------------------------------------------------------|
| `@std.json.name( "key" )`      | the JSON key                                               |
| `@std.json.ignored`            | neither written nor read                                   |
| `@std.json.default_value( v )` | what reading uses when the object does not have the member |
| `@std.json.write_null`         | an empty nullable is written as `null`, not left out       |

```basic
import std.json

class User
	@std.json.name( "user_name" ) var name = ""
	@std.json.default_value( 1 ) var level = 0
	@std.json.write_null var nickname as Optional( of String )
endclass

function Main( ) as Int32
	var user = std.json.parse( User, "{\"user_name\":\"ada\"}" )
	std.io.println( std.json.to_string( user ) )    ' {"user_name":"ada","level":1,"nickname":null}
	return 0
endfunction
```

### How annotations reach into a member

`name`, `ignored`, `default_value` and `write_null` are about the member.
Everything else is about values, and goes on into arrays, maps, tuples and
nullables to whatever it applies to, so `@std.json.quoted` on an `Int64[]`
quotes each number. A member can have several, such as a layout for a map and
an option for its numbers. It is a compile error for two of them to apply to the
same type.

## Numbers

Each option is an annotation of its own

| Annotation                                        | What it does                                                |
|---------------------------------------------------|-------------------------------------------------------------|
| `quoted`                                          | written in quotes, and read from them                       |
| `number_or_quoted`                                | written as a number, and read from either                   |
| `allow_nan`, `allow_infinity`, `allow_non_finite` | NaN and infinity as `"NaN"`, `"Infinity"` and `"-Infinity"` |
| `scientific`, `scientific( n )`                   | with an exponent                                            |
| `decimal`, `decimal( n )`                         | without one, with `n` digits after the point                |
| `significant_digits( n )`                         | no more digits than `n`                                     |
| `negative_zero_as_zero`, `negative_zero_as_real`  | `-0` is written as `0`, or as `-0.0`                        |

All are in `std.json`. An option for floats on a member with none is a compile
error

```basic
import std.json

class Item
	@std.json.quoted var id = 0
	@std.json.decimal( 2 ) var price = 0.0
endclass

function Main( ) as Int32
	var item = std.json.parse( Item, "{\"id\":\"9007199254740993\",\"price\":2.5}" )
	std.io.println( std.json.to_string( item ) )    ' {"id":"9007199254740993","price":2.50}
	return 0
endfunction
```

## Enums

An enum is its number. `@std.json.enum_string` makes it the name of the
enumerator, and `@std.json.enum_string_or_number` also reads the number. Either
goes on the enum or on a member, and `@std.json.name` gives an enumerator other
text

```basic
import std.json

@std.json.enum_string
enum Color
	red
	@std.json.name( "dark green" ) dark
endenum

function Main( ) as Int32
	std.io.println( std.json.to_string( { Color.red, Color.dark } ) )    ' ["red","dark green"]
	return 0
endfunction
```

## Dates, Times, Big Integers and Bit Sets

These need a second import, so that a program without them does not compile
their libraries

| Import               | Types                                 | JSON                                                                      |
|----------------------|---------------------------------------|---------------------------------------------------------------------------|
| `std.json_date`      | [dates, times and durations](time.md) | ISO 8601 text, a number for a duration or a `Year`                        |
| `std.json_time_zone` | zoned times                           | [RFC 9557](time.md#rfc-9557) text                                         |
| `std.json_bigint`    | `std.BigInt`                          | number, or a string with `@std.json.quoted`                               |
| `std.json_bitset`    | `std.Bitset`, `std.DynamicBitset`     | `@std.json.bit_string`, `bit_array` or `bit_number`, which has to be said |

`@std.json.date( pattern )` writes and reads a date with a
[pattern](time.md#patterns-for-dates-and-times)

```basic
import std.bigint
import std.calendar
import std.json
import std.json_bigint
import std.json_date

class Account
	var opened as std.calendar.YearMonthDay
	@std.json.date( "%d/%m/%Y" ) var closed as std.calendar.YearMonthDay
	var balance as std.BigInt
endclass

function Main( ) as Int32
	var text = "{\"opened\":\"2024-02-29\",\"closed\":\"01/03/2025\",\"balance\":123456789012345678901234567890}"
	var account = std.json.parse( Account, text )
	std.io.println( "{}", std.json.to_string( account ) = text )    ' true
	return 0
endfunction
```

## Maps and Pairs

A `std.HashMap` is an object, and the last of a repeated key is used. Its keys
can be strings, numbers, Booleans, characters or enums, which are written by
name. An array of pairs is an array of two element arrays. A pair is a
`std.Tuple` of two, a `std.Entry` or a class with two public members

| Annotation          | JSON                      | For                                                 |
|---------------------|---------------------------|-----------------------------------------------------|
| `@std.json.map`     | `{"a":1,"a":2}`           | an array of pairs, keeping every key                |
| `@std.json.entries` | `[{"key":"a","value":1}]` | a map or pairs. `entries( "k", "v" )` names the two |
| `@std.json.pairs`   | `[["a",1]]`               | a map or pairs                                      |
| `@std.json.set`     | `["a","b"]`               | how a `std.HashSet` is written                      |

```basic
import std.hash_map
import std.json
import std.tuple

class Request
	@std.json.map var headers as std.Tuple( of String, String )[]
	@std.json.entries( "name", "score" )
	@std.json.quoted
	var scores as std.HashMap( of String, Int64 )
endclass

function Main( ) as Int32
	var text = "{\"headers\":{\"a\":\"1\",\"a\":\"2\"},\"scores\":[{\"name\":\"bo\",\"score\":\"5\"}]}"
	std.io.println( "{}", std.json.to_string( std.json.parse( Request, text ) ) = text )    ' true
	return 0
endfunction
```

## Variants

A variant has no layout until one is picked, on a member or for the type

| Annotation                             | JSON                                                               |
|----------------------------------------|--------------------------------------------------------------------|
| `@std.json.untagged`                   | the value alone, when each alternative is a different kind of JSON |
| `@std.json.intrusive( "type" )`        | `{"type":"Circle","x":1}`                                          |
| `@std.json.wrapped( "type", "value" )` | `{"type":"Circle","value":{...}}`                                  |
| `@std.json.tagged( "type" )`           | the tag is another member of the same object. On a member only     |

The tag is the name of the alternative, or what `@std.json.name` gives it

```basic
import std.json

class Point
	var x = 0
	var y = 0
endclass

variant Shape
	Circle as Point
	None
endvariant

@std.json.intrusive( "type" )
customize std.json.Mapping( of Shape )
endcustomize

function Main( ) as Int32
	var shapes = std.json.parse( Shape[], "[{\"type\":\"Circle\",\"x\":1,\"y\":2},{\"type\":\"None\"}]" )
	std.io.println( std.json.to_string( shapes ) )    ' [{"type":"Circle","x":1,"y":2},{"type":"None"}]
	return 0
endfunction
```

## Mapping a Type You Cannot Change

`customize std.json.Mapping( of T )` says how a `T` is written and read, without
changing `T`. It is a [customization point](compile-time-and-generics.md#customization-points)

* `member x` names the member `x` of `T`, to write it and to annotate it. It
  declares no variable. With any member lines, only they are used
* A function of the block gives a computed member, named after the function
* `construct` makes the `T` from the values of the lines, in their order

```basic
import std.json

class Size
	private var w = 0
	private var h = 0

	function Size( )
	endfunction

	function Size( w as Int64, h as Int64 )
		self.w = w
		self.h = h
	endfunction
endclass

customize std.json.Mapping( of Size )
	@std.json.name( "width" ) member w
	@std.json.name( "height" ) member h

	function construct( w as Int64, h as Int64 ) as Size
		return Size( w, h )
	endfunction
endcustomize

function Main( ) as Int32
	var size = std.json.parse( Size, "{\"width\":3,\"height\":4}" )
	std.io.println( std.json.to_string( size ) )    ' {"width":3,"height":4}
	return 0
endfunction
```

A function marked `@std.json.value` makes the whole class one value instead of
an object, and `construct` takes it back

```basic
import std.json

class Money
	var cents = 0
endclass

customize std.json.Mapping( of Money )
	@std.json.value
	function amount( readonly money as Money ) as Int64
		return money.cents
	endfunction

	function construct( cents as Int64 ) as Money
		return Money( cents )
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( std.json.parse( Money[], "[5,7]" ) ) )    ' [5,7]
	return 0
endfunction
```

A second mapping of a type can be named, and picked for one member with
`@std.json.use( of Name )( )`, or for every value of the type by giving it to
`to_string` or `parse`

```basic
import std.json

class Foo
	var x = 1
endclass

customize std.json.Mapping( of Foo ) as Short
	@std.json.name( "f" ) member x
endcustomize

class Both
	var full = Foo( )
	@std.json.use( of Short )( ) var short = Foo( )
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Both( ) ) )          ' {"full":{"x":1},"short":{"f":1}}
	std.io.println( std.json.to_string( Foo( ), Short ) )    ' {"f":1}
	return 0
endfunction
```

## Your Own Mappings

A value mapping is a class with `write`, `parse` or both. An annotation on a
block or a member picks it. `values` maps what is inside, and `takes( T )`,
when there is one, says which types the mapping is for, so that it can reach
into arrays and maps

```basic
import std.json

class Upper
	function takes( T as Type const ) as Boolean
		return T is Boolean
	endfunction

	function write( of O, C )( out as O mutable, value as Boolean, _ as C )
		if value then
			out.write_string( "YES" )
		else
			out.write_string( "NO" )
		endif
	endfunction

	function parse( of R, C )( _ as Type const, reader as R mutable, _ as C ) as Boolean
		return reader.read_string( ) = "YES"
	endfunction
endclass

const yes_no = Upper( )

class Answers
	@yes_no var list as Boolean[]
endclass

function Main( ) as Int32
	var answers = std.json.parse( Answers, "{\"list\":[\"YES\",\"NO\"]}" )
	std.io.println( std.json.to_string( answers ) )    ' {"list":["YES","NO"]}
	return 0
endfunction
```

For a container of your own, give the type a block with the mapping, and say
what it holds with `alias Values`

The mapping is a class like the one above, whose `write` goes through the
elements with `values.write( out, element )`, and `items` is a `const` of it

```basic
@items
customize( of T ) std.json.Mapping( of Bag( of T ) )
	alias Values = T
endcustomize
```

## Writing by Hand

`std.json.Writer( of Out )` writes one value a piece at a time to a sink that it
owns. `std.json.PrettyWriter` indents it

| Function                                                               | What it writes                 |
|------------------------------------------------------------------------|--------------------------------|
| `open_object( )`, `close_object( )`, `open_array( )`, `close_array( )` | the brackets                   |
| `add_key( name )`                                                      | a key, whose value comes next  |
| `write_key_value( name, value )`                                       | both                           |
| `write_value( value )`, `write_array_values( values )`                 | anything `std.json` maps       |
| `write_null( )`, `write_boolean`, `write_number`, `write_string`       | one of each                    |
| `finalize( )`                                                          | closes everything that is open |
| `reset( )`                                                             | starts another value           |

A writer closes what is open when it goes out of scope. Calls that would not make
one JSON value throw a `std.json.Error`

```basic
import std.json

function Main( ) as Int32
	var w = std.json.Writer( of String )( "" )
	w.open_object( )
	w.write_key_value( "name", "Ada" )
	w.add_key( "list" )
	w.open_array( )
	w.write_array_values( { 1, 2, 3 } )
	w.finalize( )
	std.io.println( w.output.out )    ' {"name":"Ada","list":[1,2,3]}
	return 0
endfunction
```

## Reading by Hand

`std.json.Reader` walks a document without a type for it. `kind( )` says what
is next, `read_string`, `read_boolean`, `read_number( T )` and `read_null` take
it, `skip( )` passes over it, and `finish( )` checks that nothing follows

```basic
import std.json

function Main( ) as Int32
	var text = "{\"a\":[1,2,3],\"b\":\"x\"}"
	var reader = std.json.Reader( std.as_bytes( text ) )
	var total = 0
	reader.begin_object( )
	while reader.has_member( )
		if reader.read_key( ) = "a" then
			reader.begin_array( )
			while reader.has_element( )
				total = total + reader.read_number( Int64 )
			wend
		else
			reader.skip( )
		endif
	wend
	reader.finish( )
	std.io.println( total )    ' 6
	return 0
endfunction
```

Arrays and objects can be up to `Reader.max_depth` deep.
