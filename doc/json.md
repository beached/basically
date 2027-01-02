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
- [Making a Type Look Like a Value](#making-a-type-look-like-a-value)
- [Your Own Mappings](#your-own-mappings)
- [Mappings at the Call](#mappings-at-the-call)
- [Writing by Hand](#writing-by-hand)
- [Reading by Hand](#reading-by-hand)

---

## Reading and Writing

`std.json.to_json( value )` gives the JSON of a value, and
`std.json.from_json( T, source )` reads a `T` back. A class whose members are all
public needs nothing else

```basic
import std.json

class Point
	var x = 0
	var y = 0
endclass

function Main( ) as Int32
	var text = std.json.to_json( { Point( ), Point( ) } )
	std.io.println( text )                              ' [{"x":0,"y":0},{"x":0,"y":0}]

	var point = std.json.from_json( Point, "{\"y\":2,\"x\":1}" )
	std.io.println( "{} {}", point.x, point.y )         ' 1 2
	return 0
endfunction
```

* The source of `from_json` is a `String`, a `Byte[]`, a `View( of Byte[] )` or
  `MutableView( of Byte[] )`, a `Char8[]` or a `std.io.MappedFile`. It has to hold one value and nothing else.
  A view reads part of a larger buffer without copying it
* A type of your own is a source with a `read( work )` function, and a sink with
  `write( bytes )`. A type you cannot change takes a `customize` block for
  `std.Source` or `std.Sink`
* `std.json.write( sink, value )` writes to a sink, such as a `String`, a
  `Byte[]`, a file or `std.io.out`, without building the text first
* Members can be in any order. A key that the class has no member for is passed
  over, and when a key is repeated the first one is used
* `to_json`, `write` and `from_json` can be given
  [mappings and options](#mappings-at-the-call) for the value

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
		_ = std.json.from_json( Point, "{\"x\":1}" )
	catch( e as std.json.ParseError )
		std.io.println( "{} at byte {}", e.reason, e.offset )     ' missing_member at byte 7
	endtry
	return 0
endfunction
```

What is read is checked in full, which for a string includes that it is UTF-8.
What is passed over, such as the value of a key that no member has, is only
looked at enough to find where it ends:

* A string, number, `true`, `false` or `null` is passed over by its first byte,
  which has to be one that a value can start with
* An array or object is passed over to its matching close, counting `{` and `[`
  alike

Nothing else in it is checked: not commas, colons, keys, the spelling of numbers
and literals, escapes, control characters or UTF-8. A program cannot rely on any
of those being refused there. The text ending before the value does is refused.
To check all of a text, go through it with `std.json.Reader`, whose `skip( )`
checks what it passes over.

Once every member of a class has been read, the rest of its object is passed
over in the same way, so a trailing comma is accepted there: `{"x":1,"y":2,}`
reads as a class with members `x` and `y`. It is refused in an array, in an
object that ends with a member still not found, and on a class marked
`@std.json.strict`.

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

Integers can be up to 128-bit. A `Char8` above 127 cannot be written. The rows
of an array with several sizes have to be the same length, and a `std.Tuple`
has to have as many elements as it has places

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
	var order = std.json.from_json( Order, "{\"lines\":[1,2],\"totals\":{\"a\":3},\"pair\":[4,\"b\"]}" )
	std.io.println( std.json.to_json( order ) )    ' {"lines":[1,2],"totals":{"a":3},"pair":[4,"b"]}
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

A member has to be in the object unless it is nullable or has a
`default_value`. An initializer, such as `var port = 8080`, does not make it
optional. An `ignored` member that the constructor needs takes its value from
`default_value` too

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
	var user = std.json.from_json( User, "{\"user_name\":\"ada\"}" )
	std.io.println( std.json.to_json( user ) )    ' {"user_name":"ada","level":1,"nickname":null}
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
	var item = std.json.from_json( Item, "{\"id\":\"9007199254740993\",\"price\":2.5}" )
	std.io.println( std.json.to_json( item ) )    ' {"id":"9007199254740993","price":2.50}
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
	std.io.println( std.json.to_json( { Color.red, Color.dark } ) )    ' ["red","dark green"]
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

Without one, a date is `"2024-02-29"`, a `std.time.SystemClock` time
`"2024-02-29T13:14:15Z"`, a `YearMonth` `"2024-02"`, a `MonthDay` `"02-29"` and
a `Weekday` `"Thu"`. Times of other clocks have no `Z`. A `bit_array` has bit 0
first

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
	var account = std.json.from_json( Account, text )
	std.io.println( "{}", std.json.to_json( account ) = text )    ' true
	return 0
endfunction
```

## Maps and Pairs

A `std.HashMap` is an object, and the last of a repeated key is used. Its keys
can be strings, numbers, Booleans, characters or enums, which are written by
name, or a class that converts to and from `String`. An array of pairs is an array of two element arrays. A pair is a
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
	std.io.println( "{}", std.json.to_json( std.json.from_json( Request, text ) ) = text )    ' true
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
	var shapes = std.json.from_json( Shape[], "[{\"type\":\"Circle\",\"x\":1,\"y\":2},{\"type\":\"None\"}]" )
	std.io.println( std.json.to_json( shapes ) )    ' [{"type":"Circle","x":1,"y":2},{"type":"None"}]
	return 0
endfunction
```

## Mapping a Type You Cannot Change

`customize std.json.Mapping( of T )` says how a `T` is written and read, without
changing `T`. It is a [customization point](compile-time-and-generics.md#customization-points)

* `member x` names the member `x` of `T`, to write it and to annotate it. It
  declares no variable. With any member lines, only they are used
* A public function of the block gives a computed member, named after the
  function, unless the block is [`as_value`](#making-a-type-look-like-a-value)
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
	var size = std.json.from_json( Size, "{\"width\":3,\"height\":4}" )
	std.io.println( std.json.to_json( size ) )    ' {"width":3,"height":4}
	return 0
endfunction
```

A second mapping of a type can be named, and picked for one member with
`@std.json.use( of Name )( )`, or for every value of the type by giving it to
`to_json` or `from_json`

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
	std.io.println( std.json.to_json( Both( ) ) )          ' {"full":{"x":1},"short":{"f":1}}
	std.io.println( std.json.to_json( Foo( ), Short ) )    ' {"f":1}
	return 0
endfunction
```

## Making a Type Look Like a Value

A class is written as an object, `{"number":7}`. Often a class is there for the
program's sake, such as a `UserId` that cannot be mixed up with other integers,
and in JSON it should look like the plain value it holds, `7`.
`@std.json.as_value` on the class does that

```basic
import std.json

@std.json.as_value
class UserId
	var number = 0
endclass

class Order
	var user as UserId
	var total = 0
endclass

function Main( ) as Int32
	var order = std.json.from_json( Order, "{\"user\":7,\"total\":30}" )
	std.io.println( std.json.to_json( order ) )    ' {"user":7,"total":30}
	return 0
endfunction
```

The class has to have exactly one member that would be written. It is written
without its key or braces, and reading makes the class from that value. The
member's annotations for how a value is written, such as `@std.json.quoted`, a
`date` or `enum_string`, work as usual. Those about a key, `name`, `write_null`
and `default_value`, are compile errors

For a type you cannot change, or a value that has to be worked out or checked,
`as_value` goes on a block, which has to name exactly one thing: one member
line or one public function. It can also have `construct`, private functions and
constants

```basic
import std.json

class Money
	var cents = 0
endclass

@std.json.as_value
customize std.json.Mapping( of Money )
	function dollars( readonly money as Money ) as Float64
		return money.cents as Float64 / 100.0
	endfunction

	function construct( dollars as Float64 ) as Money
		return Money( std.math.round( dollars * 100.0 ) as Int64 )
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_json( Money( 250 ) ) )    ' 2.5
	return 0
endfunction
```

* With a function, its name is not in the JSON, and the type it returns says
  what the value looks like. Reading parses that type and gives it to
  `construct`. A type that is only written needs no `construct`
* A block that names nothing writes the class's one member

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
	var answers = std.json.from_json( Answers, "{\"list\":[\"YES\",\"NO\"]}" )
	std.io.println( std.json.to_json( answers ) )    ' {"list":["YES","NO"]}
	return 0
endfunction
```

A mapping for a number that the library cannot convert can read it with
`reader.read_integer_text( work )`, which gives `work` the text of an integer of
any size.

`std.json.signed`, `std.json.string`, `std.json.boolean`, `std.json.array( m )`
and `std.json.nullable( m )` are mappings that say exactly how a value is
written and read, and can be nested, as in
`std.json.array( std.json.nullable( std.json.signed ) )`. They go on a member or
are given to a call. `array` takes arrays, fixed or not, of one size. Reading
with a mapping of your own can also leave out `values`, with
`parse( T, reader )`.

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

## Mappings at the Call

What annotates a member can be given after the value, and after the source for
`from_json`. It works as it would on a member of that type, and several can be given

```basic
import std.hash_map
import std.json

function Main( ) as Int32
	var scores = std.HashMap( of String, Float64 )( )
	scores["ann"] = 1.5

	std.io.println( std.json.to_json( scores ) )    ' {"ann":1.5}
	var text = std.json.to_json( scores, std.json.entries( "name", "score" ), std.json.decimal( 2 ) )
	std.io.println( text )                            ' [{"name":"ann","score":1.50}]
	var back = std.json.from_json( std.HashMap( of String, Float64 ), text, std.json.entries( "name", "score" ) )
	std.io.println( back["ann"] )                     ' 1.5
	return 0
endfunction
```

* Value mappings, number options, `enum_string` and `enum_string_or_number` can
  be given. Annotations about a member, such as `name`, cannot
* Each is used for what it takes in the value. Everything else is written as its
  type says, so a class inside uses its own annotations and block
* A type in that place, as in `to_json( value, Short )`, is a named
  alternative mapping and not one of these. A call cannot have both
* `write_value`, `write_key_value` and `write_array_values` of a
  [`Writer`](#writing-by-hand) take them too

## One Element at a Time

`std.json.Elements( of T )` reads a JSON array without making an array of it. Each element is parsed as a `T` when it is asked for, as `from_json` would parse it, so only one is held at a time:

```basic
import std.json

var total = 0
foreach order in std.json.Elements( of Order )( std.as_bytes( text ) )
	total = total + order.price
next

' an array further in, as member names with . between them
foreach x in std.json.Elements( of Float64 )( bytes.view( ), "result.values" )
	std.io.println( "{}", x )
next
```

* It takes a `View( of Byte[] )` and reads from those bytes without copying them, so they cannot change while it is alive. A function cannot return it
* It can also be used with `has_more( )` and `pull( )`. `pull` does not need `has_more` first, and with no element left it is a precondition violation
* Only one pass can be made over it
* It costs no more than reading the whole array with `from_json`. No value is scanned twice, and there is no first pass to count or find the elements
* A path cannot name a member that has a `.` in its name
* A bad element throws `std.json.ParseError` when it is reached, after the ones before it were given. The range is not to be used after that
* The `,` or `]` after an element is read with it, so text after the array's `]` is reported before the last element is given
* With a path, or after `break`, the rest of the text is not checked
* From a `std.io.MappedFile`, make it inside `file.read`, and pass `bytes.view( )`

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
| `write_enum_string`, `write_enum_string_or_number`                     | the text of an enumerator      |
| `finalize( )`                                                          | closes everything that is open |
| `reset( )`                                                             | starts another value           |

A writer closes what is open when it goes out of scope. Calls that would not make
one JSON value throw a `std.json.Error`

* A destructor cannot throw, so a sink that fails while a writer closes stops the
  program. Call `finalize( )` first to catch it
* `finalize( )` gives a key that has no value a `null`
* After a value that could not be written, nothing more is written or closed, so
  that the text is not taken to be whole
* A writer can be moved but not copied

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
is next, `read_string` or `read_text`, `read_boolean`, `read_number( T )` and `read_null` take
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

`read_text( work )` is `read_string` without the `String`. It calls `work` with
the text as a `View( of Byte[] )`, with any escapes decoded, and gives what
`work` gives. The view cannot be kept, and `work` cannot move the reader, so
report what is wrong after the call

```basic
var start = reader.position( )
var good = reader.read_text( function( bytes )
	return bytes.size( ) = 3
endfunction )
if not good then
	reader.seek( start )
	throw reader.error( std.json.ParseReason.wrong_size, "Expected three bytes" )
endif
```
