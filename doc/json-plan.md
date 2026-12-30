# std.json Plan

[← Back to README](../readme.md)

Status: proposed 2026-12-30, not started.  The syntax and names here are not final, and none of the examples compile today.

## Goals

* Writing and reading JSON takes nothing from the developer unless the JSON differs from the class
* A type needs no member functions, default constructor or particular constructor
* A type can be mapped by someone who does not own it
* Mappings are found by the library.  Nothing is registered or passed at the call
* Enough mapping and configuration to handle most JSON
* The parser can take its design from JSON Link

## Use

```basic
import std.json

class Person
	var name = ""
	var age = 0
endclass

var text = std.json.to_string( person )        ' {"name":"Ann","age":42}
var back = std.json.parse( Person, text )
```

## What the developer writes

| Situation | What to write |
|---|---|
| All members public | nothing |
| A class with private members, writing only the public ones | `@std.json.reflect` on the class |
| Rename or skip a member of your class | an annotation on the member |
| A class with private members, writing all of them | `@std.json.reflect_all` on the class |
| Change the mapping of a type you do not own | a `customize` block that names the members |
| The JSON is a different shape from the members | a `customize` block with `to_json` and `from_json` |

A class with only public members needs no opt-in, so each member is written unless marked `ignored`, including one such as a password.  A class with any private member must be opted in, by `reflect`, `reflect_all`, a `std.json` member annotation or a `customize` block; otherwise using it with `std.json` is a compile error.

## Annotations

| Annotation | On | Meaning |
|---|---|---|
| `@std.json.name( "key" )` | member | the JSON key |
| `@std.json.ignored` | member | neither written nor read |
| `@std.json.reflect` | class | opts in a class with private members; public ones are used |
| `@std.json.reflect_all` | class | opts in, and private members are included |
| `@std.json.strict` | class or `customize` block | an unknown key fails, instead of being skipped |
| `@std.json.generated( "key" )` | member function | written as a member, skipped when parsing |
| `@std.json.enum_string` | enum or member | the enumerator's name, not its number |

`map_as`, to say how one member is represented (such as a number in a string, or a date format), is also wanted.  Its form is open.

## Customization points

`std.json.Mapping( of T )` is a customization point, a new language feature that has [its own plan](customization-points-plan.md): declaring points, `customize` blocks, member lines, which block is used, alternatives and generic blocks.

```basic
namespace std.json
	customizable class Mapping( of T )
	endclass
endnamespace
```

What follows is what `std.json` does with a block.

### Changing members

```basic
customize std.json.Mapping( of Foo )
	@std.json.name( "width" ) var x
	@std.json.name( "height" ) var y

	@std.json.generated( "area" )
	function area( f as Foo ) as Int64
		return f.x * f.y
	endfunction
endcustomize
```

* `var x` is `Foo`'s member `x`, so it has no type.  Naming a member `Foo` does not have is a compile error
* Members that are not listed map as usual
* A listed private member is included
* A function without `generated` is a helper, and is not written

### A different shape

```basic
class PositionJson
	var lat as Float64
	var lon as Float64
endclass

customize std.json.Mapping( of gps.Position )
	function to_json( p as gps.Position ) as PositionJson
		return PositionJson( p.latitude( ), p.longitude( ) )
	endfunction

	function from_json( j as PositionJson ) as gps.Position
		return gps.Position( j.lat, j.lon )
	endfunction
endcustomize
```

The library gets the JSON type from `to_json`'s result.  A block has member lines or these two functions, not both.

### Alternative mappings

A block without a name is the type's default.  `as` names an alternative, which is used only where it is asked for:

```basic
customize std.json.Mapping( of Foo ) as ShortFoo
	@std.json.name( "w" ) var x
endcustomize

var text = std.json.to_string( foo, ShortFoo )
var back = std.json.parse( Foo, text, ShortFoo )     ' still a Foo

class Box
	@std.json.use( of ShortFoo ) var contents as Foo
endclass
```

* At the call, it applies to every `Foo` at any depth
* On a member, it applies to that member, including the elements of an array, and wins over the call
* An alternative starts from the class and its annotations, not from the default block, so it repeats any of the default's changes that it wants
* A member marked with `use` keeps that alternative whatever the call names
* Naming an alternative for a type that cannot appear in the value is a compile error
* A block describes both writing and parsing.  The parser uses the alternative named, or the default, and does not guess
* A call names one alternative.  For several types, an alternative for the outer type names the others on its members
* The spelling of `@std.json.use( of ShortFoo )` is open, as an annotation is a value and this one carries a type

### Variants and sum types

A block has to be able to name a variant's alternatives, as it names a class's members, to give them keys or to say which tag member tells them apart.  `to_json` has one result type, so it is not enough on its own.  The syntax is open.

## Constructing values

Parsing cannot assign to an object's members as it goes: `readonly` members cannot be assigned, an `Invariant` can be broken part way, and JSON keys come in any order.  `std.refl.Parts( of T )` holds the members until all are there:

```basic
var parts as std.refl.Parts( of T )
foreach m in std.refl.all_members( T )
	' when the key matches m:
	std.refl.member( parts, m ) = parse_value( std.refl.typeof( m ), state )
next
return parts.build( )
```

* `build( )` makes the object without calling a constructor, sets `readonly` members, and checks the `Invariant`
* A missing required member fails.  An ignored or optional one gets its initializer
* An ignored member with no initializer and no default is a compile error

## Types

| Basically | JSON |
|---|---|
| `Boolean` | `true`, `false` |
| integers and floats | number, read with `std.numeric.from_chars` |
| `String` | string |
| arrays | array |
| `Optional( of T )` | the value, or `null` or absent |
| `std.HashMap( of String, V )` | object |
| class | object |
| enum | number, or string with `enum_string` |
| variant | open |

## Configuration

To be designed, following JSON Link's parse and serialize options:

* unknown keys: skipped, unless the class or `customize` block is `strict`
* comments in the input
* pretty printing
* checked ranges for numbers
* `null` members: written or left out
* large integers as strings

## What exists and what is missing

Tried with a stand-in library on 2026-12-30:

| Need | Today |
|---|---|
| Members and annotations of a program's class, from a library | works |
| Reading private members | works, with `std.refl.all_members` |
| Writing `readonly` members | compile error |
| `Invariant` after writing members through reflection | not checked until a later method call |
| Finding a mapping by overload | does not work: a library calls its own functions |

Missing from the language:

* `customizable` and `customize`
* A member line without a type in a `customize` block, and a way for reflection to give the library its annotations
* Letting a library read the private members a block names
* `std.refl.Parts`

## Steps

1. [Customization points](customization-points-plan.md)
2. What variants need from `customize` and reflection
3. `std.refl.Parts`
4. Writing and parsing classes, arrays, `String`, numbers and `Boolean`, with `std.json.Mapping`
5. Annotations: `name`, `ignored`, `reflect`, `reflect_all`, `strict`, `generated`, `enum_string`
6. `Optional`, maps, enums and variants
7. Configuration and `map_as`
8. Performance, comparing with JSON Link

## Open questions

* Variants: the key as the alternative's name, a tag member, or by the JSON value's kind
* Errors: what `parse` throws, and what it says about where
* Parsing without owning the text, and streaming arrays and JSON lines
* A DOM-like value for JSON with no class
