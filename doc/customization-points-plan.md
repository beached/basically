# Customization Points Plan

[← Back to README](../readme.md)

Status: proposed 2026-12-30.  Step 1 is partly built, see [What is built](#what-is-built).  The syntax and names here are not final.

## Goal

Let a library ask "how should I treat this type?", and let anyone answer, including for a type they do not own.  The answer is written once, and nothing is registered or passed at the call.

[`std.json`](json-plan.md) is the first user.  Nothing here is about JSON.  `hash`, text formatting and ordering could use it too.

## Why it needs the language

A library sees only itself, what it imports and the prelude.  A library's generic code calls its own `describe( x )`, not a better match that the program has, so overloads cannot do this.  There is also no specialization of a generic class.

## Declaring a point

A library declares a generic class as customizable:

```basic
namespace std.json
	customizable class Mapping( of T )
	endclass
endnamespace
```

Its body is what a type gets when nobody customizes it, and can say [what a block must have](#required-and-default-members).  In the library, `std.json.Mapping( of T )` is an ordinary type.

## Customizing

```basic
customize std.json.Mapping( of Foo )
	@std.json.name( "width" ) var x
endcustomize
```

* A block is a class that takes the place of the default body.  Only [default members](#required-and-default-members) are taken from that body, and nothing is taken from other blocks
* It can hold what a class can, and member lines
* A **member line**, `var x` with no type, refers to the member `x` of `Foo` and carries annotations.  It adds no storage.  Naming a member `Foo` does not have is a compile error
* What a member line refers to is the point's first type argument
* Names in a block resolve as they would anywhere else where it is written
* There are no static members, so a library calls a block's function on an object of it

### Private members

Naming a private member in a member line lets the library reach that member through the line.  It gives no other access to the type's private members.

### Reading member lines

```basic
foreach line in std.refl.member_lines( M )          ' M is the point's copy, such as std.json.Mapping( of T )
	foreach a in std.refl.annotations( line, std.json.name )
		std.io.println( "{} is {}", line.name, a.value )
	next
	std.io.println( std.refl.member( value, line ) )  ' the member itself, private or not
next
```

* `line` answers as its member does for `name`, `std.refl.typeof`, `std.refl.is_private` and `std.refl.is_readonly`. Its annotations are the line's, not the member's
* `std.refl.member( value, line )` reaches only the member the line names, so it cannot be used to get at another type's members
* A line takes only annotations: no `private`, `readonly` or `cache`

## What a block means to a library

A block can hold anything a class can, and member lines.  The library looks for what it knows, by reflection, and everything it does not require is optional.  So:

* A point can have an empty body
* A block can be empty
* That a type has a block at all can mean something, such as opting it in

```basic
customize std.json.Mapping( of geo.Size )      ' use std.json with geo.Size
endcustomize
```

An alternative is not used unless it is asked for, so it does not opt the type in by itself.  Asking for it does, for that use.

## Required and default members

A function, variable, `const` or `alias` in the point's body says what a block has to have, or what it gets when it says nothing:

```basic
customizable class Hashing( of T )
	function hash( value as T ) as UInt64        ' no body: every block must have it

	function seed( ) as UInt64                   ' has a body: used if a block has none
		return 0
	endfunction
endclass
```

* A function with no body is **required**.  A block without it, or with a different signature, is a compile error at the block that says what is missing
* A function with a body is a **default**.  A block without it gets the library's
* A `macro` follows the same rules, with no body for a required one. A block cannot put a `function` in place of a `macro`, or a `macro` in place of a `function`
* A block can have other members, such as helpers and member lines
* A block's function with the name of one in the point has to match its declaration.  Different parameters are a compile error, not a second overload.  Any leeway comes from generics and [`where`](#where)
* This applies to every block, including alternatives and generic ones
* A point with a required member does not exist for a type with no block.  Using it is a compile error that says to customize it

* A block's member with the name of one in the point, whether a function, variable, `const` or `alias`, has to have the same visibility.  Making a `private` one public would expose what the point keeps internal, and hiding a public one would take away what the library expects to use
* It also has to be of the same kind: a function stays a function, a `var` a `var`, a `const` a `const` and an `alias` an `alias`.  Only what a default gives it, such as its value, can change
* `readonly` cannot be added or dropped, on a variable or a parameter.  Adding it could break a default that assigns to the variable, and dropping it would break what the point promises
* Whether a function changes the object is not declared.  It is worked out from the body in each block, when the library's code is compiled for it
* A `private` member in a point is shared by the defaults and the block.  A `private` required function is supplied by the block and only called inside it
* A block's own members, with names the point does not have, can be either

### where

A `where` in a point is part of the declaration that every block has.  It is **added to the block's function without being written**, and the block cannot write it, change it or remove it.

```basic
customizable class Doubler( of T )
	function twice( of U )( v as U ) as U where is_integer( U )
	function same( v as T ) as T
endclass
```

A block leaves the `where` out.  It still applies:

```basic
customize Doubler( of Int32 )
	function twice( of U )( v as U ) as U          ' where is_integer( U ) is added
		return v + v
	endfunction

	function same( v as Int32 ) as Int32
		return v
	endfunction
endcustomize

var d as Doubler( of Int32 )
d.twice( Int64( 4 ) )      ' 8
d.twice( "a" )             ' error: twice needs is_integer( U ), which is FALSE for U = String
```

These are errors at the block:

```basic
' The WHERE written again, even as it is in the point
function twice( of U )( v as U ) as U where is_integer( U )

' U renamed, when the point's WHERE names it
function twice( of V )( v as V ) as V

' Narrowed to one type.  The point promises any integer
function twice( v as Int32 ) as Int32
```

A block can **add** a `where` to a function that has none in the point.  It limits only that block:

```basic
customize Doubler( of String )
	function same( v as String ) as String where is_integer( String )
		return v                   ' error: is_integer( String ) is FALSE
	endfunction
	' ...
endcustomize
```

* When all of the types are known at the block, an added `where` is checked there, and a false one is an error, as the function would be missing
* For a function with types of its own, such as `( of H )`, it can only fail where the function is used.  It has to work: a call from the library that it excludes is an error
* The names in a point's `where` mean what they mean where the point is written, whatever the program has of the same name
* A `where` on a default stays with it.  A default that no type can call is not an error until it is called

### Generic functions in a point

A required or default function can have its own type parameters, `Type` parameters, untyped parameters and `where`, whether or not it uses the class's `T`.  Member functions of a generic class can do this today.

```basic
customizable class Hashing( of T )
	function feed( of H )( value as T, hasher as H mutable )      ' required

	function mix( of N )( values as N[] ) as UInt64               ' a default that does not use T
		var result = 0 as UInt64
		foreach v in values
			result = result ^ std.hash( v )
		next
		return result
	endfunction
endclass

customize Hashing( of Point )
	function feed( of H )( value as Point, hasher as H mutable )
		hasher.add( value.x )
		hasher.add( value.y )
	endfunction
endcustomize
```

* A default is added to the block as a generic member function
* A generic function's body is only checked when it is used, so a required one is checked by comparing declarations: the same number of type parameters, the same parameter and result types up to their names.  [`where`](#where) has its own rules
* So a block cannot narrow one, such as by taking only `Sha256 mutable` for `H`
* A wider one, such as an untyped parameter, would accept every call the point allows.  It is an error too, at least at first

### Variables

```basic
customizable class Counter( of T )
	private var by as Int64                  ' required
	private var count = 0                      ' default
	private var last = Optional( of T )( )     ' default

	function add( value as T )
		count = count + by
		last = Optional( of T )( value )
	endfunction
endclass

customize Counter( of String )
	private var by = 2
endcustomize
```

* A variable with no initializer is **required**.  A block has to declare it, with the same type, and initializes it as any class would.  This differs from an ordinary class, where such a variable starts with its type's default
* A variable with an initializer is a **default**.  A block without it gets the point's
* A block that declares a default variable replaces its initializer
* A block's variable with the name of one in the point, but another type, is a compile error
* A block can have variables of its own.  It cannot drop a default one, so it carries that storage whether or not it uses it
* A misspelled name declares a new variable and leaves the default in place.  A warning for an unused variable could catch this

### Constants and aliases

```basic
customizable class Codec( of T )
	alias Data                      ' required: each block names a type
	alias Source = T                ' default

	const version as Int64          ' required, with its type
	const limit = 100               ' default

	function encode( value as Source ) as Data
endclass

customize Codec( of Point )
	alias Data = String
	const version = 2

	function encode( value as Point ) as String
		return $"{value.x},{value.y}"
	endfunction
endcustomize
```

* Without a value, a `const` or `alias` is **required**.  With one, it is a **default**
* A block can replace a default `alias` with any type, as choosing a type is what it is for
* A block's `const` has to have the type of the default, or the required one's declared type
* A default that uses one that a block replaces sees the block's
* A point can declare functions with a required `alias`'s type, which each block picks
* A `const` in a point or block can use `T`.  Today a generic class's `const` cannot, as it is shared by all the class's types, but each block has its own

A typed constant, `const version as Int64`, is new syntax.  It does not parse today, even with a value.

### A default can use the block's functions

This has to work:

```basic
customizable class Hashing( of T )
	function hash( value as T ) as UInt64

	function hash_pair( lhs as T, rhs as T ) as UInt64
		return hash( lhs ) ^ hash( rhs )
	endfunction
endclass

customize Hashing( of Point )
	function hash( value as Point ) as UInt64
		return std.hash( value.x )
	endfunction
endcustomize

var both = Hashing( of Point )( ).hash_pair( a, b )     ' calls the block's hash
```

* Defaults are added to the block.  This is unlike C#, where a default interface method is not a member of the implementing class and is only reached through the interface
* A default is a member of the block that takes it, so a member's name in it is that block's member, as in any class
* So a default calls the block's required functions, and the block's own version of another default when it has one
* Its other names are looked for where the point is declared, not where the block is written.  A block cannot change what `std.hash` or a function of the library means in a default
* A name in a default is one of the function's own (a local, parameter or type parameter), one the point declares (its type parameters and members), or one visible where the point is written.  It is never something only a block has, and any other name is a compile error
* A default is checked for each block that takes it, when it is used

## Contracts

`Pre`, `Post` and `Invariant` are not allowed in a point or a block for now, and are compile errors.  `Post` and `Invariant` are wanted later:

* Those in a point apply to every block
* A block can add its own on top.  It asks nothing more of the library by doing so
* A block should not add a `Pre`, as the library cannot know to avoid breaking it

## Which block is used

A block is filed under the point and the exact types.  No namespaces are searched, so where it is written does not matter, and an alias of a type is the same type.

* Anyone can write one, whether or not they own the point or the type
* A second unnamed block for the same point and types, anywhere in the program or its libraries, is a compile error that names both.  Nothing overrides another
* Only blocks in the program and the libraries it imports exist
* Blocks are collected before any generic class is made, so the order of declarations and files does not matter

So two libraries with unnamed blocks for the same types cannot be used in one program.

## Alternatives

A block named with `as` is used only where it is asked for:

```basic
customize std.json.Mapping( of Foo ) as ShortFoo
	@std.json.name( "w" ) var x
endcustomize
```

* The name is an ordinary one, found by namespace and `import` as a class's is.  It cannot be a name that something else has
* It is a type of its own.  It has the point's defaults and what its block says, and nothing from the unnamed block
* A library takes it as a type, `M as Type const`.  `std.refl.customized_type( M )` is the type it is for, and `std.refl.is_instantiation_of( M, std.json.Mapping )` asks which point it is of
* It does not make `std.refl.is_customized` true for the point's copy
* How an alternative is chosen, at a call or on a member, is up to the library

## Generic blocks

A block for many types declares their names, as a function does:

```basic
customize( of T ) std.json.Mapping( of MyType( of T ) )
	@std.json.name( "items" ) var values
endcustomize

customize( of T ) std.json.Mapping( of T[] )
endcustomize

customize( of T, N as Int64 const ) std.json.Mapping( of Ring( of T, N ) )
endcustomize

customize( of V ) std.json.Mapping( of MyMap( of String, V ) )
endcustomize
```

* Every declared name has to be used in the types
* It can have a `where`, which limits the types it matches
* A name that is not declared has to be a type, so a misspelled one is an error and does not become a parameter
* A block for exact types wins over a generic one
* Two generic blocks that both match, with no exact one, is a compile error where the types are used
* The block's names are its own, even when the point uses the same one for something else.  In `customize( of T ) H( of Box( of T ) )` the point's `T` is `Box( of Int64 )` in the point's defaults, and the block's is `Int64` in the block
* A generic block is checked where it is used, as a generic class is.  A missing member or a wrong declaration is not reported until then
* A generic block cannot have `as Name` yet

## Annotations

Annotations are how a user tells a library about a type, as `@std.json.name` does.  The library declares the annotation types and reads them by reflection.

* A `customize` block and its members can have annotations, and the library can reflect on them
* A `customizable class` and its members cannot, so what a library reads always came from the user

## What is built

Built 2026-12-30:

* `customizable class` and `customize Point( of Types )` for exact types
* The [`where` rules](#where)
* Alternatives with `as`, and `std.refl.customized_type( M )`
* [Generic blocks](#generic-blocks), with `where`
* Member lines, and the queries `std.refl.member_lines( M )` and `std.refl.is_customized( M )`
* Required and default functions, variables, `const`s and `alias`es, and index operators as defaults
* Typed `const`s, `const name as Type`, in a point or block only.  Each copy of a point has its own `const`s, which can use `T`
* A `const` is read as `T.name` for a type parameter `T`, or `M.name` for an `alias` `M` of a copy
* The checks on kind, visibility, `readonly`, types and declarations, and one block per point and types
* Defaults cannot use what only a block has.  This is reported when the point is used with such a block, not at the point itself

Not built yet:

* [Contracts](#contracts)
* `when`, constructors and destructors in a point or block
* A warning for a misspelled default variable
* A required function with no result type does not yet stop a block's from returning a value

## Error messages

An error that involves a block has to say which point, types and block it is about, as errors in generic code say what it was made for:

```
counter.bas:14: error: In Hashing( of Point ), customized at point.bas:3:
  hash changes the object, and is called on a readonly one
 14 |     var x = h.hash( value )
```

* A generic block adds what its names stood for, e.g. `customize( of E ) Hashing( of E[] ) with E = String`
* An alternative adds its name, e.g. `as ShortFoo`
* With no block, it says that the point's body was used
* When the error is that a function changes the object, it should also show the line in the block that does so.  Whether the compiler keeps enough to report that has not been checked

## What a library can ask

A library needs to know:

| Question                                                             | For                                                                                                                                                                                                                 |
|----------------------------------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Does this point have a block for these types?                        | such as whether a type has opted in.  `std.refl.is_customized( M )`.  For `Point( of T )` written out, it answers `false` without naming the type, which is an error for a point with required members and no block |
| Which type is this alternative for?  `std.refl.customized_type( M )` | checking what was passed                                                                                                                                                                                            |
| Which member lines does a block have, and their annotations?         | applying changes.  `std.refl.member_lines( M )`                                                                                                                                                                     |
| What functions does it have?                                         | converting, and rejecting ones it does not know.  `std.refl.member_functions( M )`                                                                                                                                  |

A block can hold more than the point's body does, so a misspelled optional function looks like a helper.  A library should reject public functions it does not know, so that helpers have to be `private`.  This needs nothing from the language.

## Compiler changes

* **Parser:** `customizable class` with functions that have no body and `alias`es and `const`s that have no value, typed `const`s, `customize` ... `endcustomize` with `( of ... )` and `as`, and member lines
* **Checker:** collect blocks with the classes.  Generic classes are all made in `checker::instantiate_class` (`src/daw/basically/check/classes.cpp`), which is where a block takes the default's place
* **Diagnostics:** the [error messages](#error-messages)
* **Conformance:** check a block against the point's required members, and add the defaults it does not have
* **Reflection:** the queries above, and access through a member line

This has not been tried.

## Steps

1. `customizable class`, unnamed blocks for exact types, and required and default members
2. Member lines, access through them, and the reflection queries
3. Alternatives with `as`
4. Generic blocks
5. [`std.json`](json-plan.md)

## Open questions

* The keywords `customizable` and `customize`
* Whether a generic block with a `where` wins over one without, as for functions
* Whether one generic block can be more exact than another, such as `MyType( of T[] )` over `MyType( of T )`, instead of being an error
* Whether a point can take numbers, or more than one type
* Constants worked out while compiling that use a point
* [Shared libraries](shared-library-plan.md): a program's block cannot change code already compiled
