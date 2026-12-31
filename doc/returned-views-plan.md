# Returning Views

**Status:** Proposed 2026-12-31.  [Storing sub-views](#mutable-views) and steps 1 to 4 are built, so functions and methods can return views, and a borrow error shows how the view came to be. Steps 5 to 7 are not

Built stricter than described below, to be loosened later

* What a result views cannot be a temporary, even one used only within the statement, and has to have the parameter's own type
* A constant cannot be returned
* An operator or property cannot return a view
* A `readonly` number, or other value passed by value, cannot be viewed. Make it `MUTABLE`

## Contents

* [Goal](#goal)
* [The rule](#the-rule)
* [Saying what is viewed](#saying-what-is-viewed)
* [At the call](#at-the-call)
* [In the function](#in-the-function)
* [Mutable views](#mutable-views)
* [Objects that hold views](#objects-that-hold-views)
* [Customization points](#customization-points)
* [Error messages](#error-messages)
* [Stricter than needed](#stricter-than-needed)
* [Corners](#corners)
* [Implementation steps](#implementation-steps)
* [Open questions](#open-questions)

## Goal

Let a function give its caller a view, without copying. Today none can be returned: `A View or a value that holds one cannot be returned from a function`, so a caller has to pass a callback in

```basic
function trimmed( readonly s as String ) as std.Char8View
	var units = std.Char8View( s )
	' find the start and count
	return std.Char8View( s, start, count )
endfunction

var t = trimmed( name )      ' name cannot be changed while t is in use
```

The built in `.view( )` and `.mutable_view( )` can do this because the compiler knows what they borrow. The work is to let the signature of a user's function say the same

## The rule

**A view cannot outlive what it views.**

A view lives no longer than the allocation it points into. The objects it was passed through on the way do not matter

```basic
var a = std.Char8View( text )     ' text's allocation
var b = trimmed( a )              ' still text's
var c = Cursor( b ).name( )       ' still text's, though the Cursor is gone
```

The compiler does not follow allocations. It follows which object owns the one that is viewed, and protects that object for as long as the view is in use

| What happens to the owner       | Its allocation                                     | While a view exists        |
|---------------------------------|----------------------------------------------------|----------------------------|
| Its scope ends                  | freed                                              | the view cannot outlive it |
| It is appended to or reassigned | may be moved or freed                              | rejected                   |
| It is moved elsewhere           | goes with it, or is copied if stored in the object | rejected                   |

Everything is checked when compiling. Nothing is counted or checked when the program runs

## Saying what is viewed

The signature alone decides, so a caller never needs the body

| Signature                     | The result views  |
|-------------------------------|-------------------|
| A method                      | its object        |
| A function with one candidate | that parameter    |
| Anything else                 | what `from` names |

A function's candidate is its one `mutable` parameter, or if it has none, its one `readonly` or view parameter. Plain values, such as an `Int64` position, are not candidates. A plain parameter is not either, as the function may change its own copy of it

`from` follows the result type and names parameters, or members of the object

```basic
function common_prefix( readonly a as String, readonly b as String ) as std.Char8View from a, b
```

* **Naming what owns storage,** such as a `String`: the result points into it
* **Naming a view,** a parameter or a member: the result points into whatever that view does
* **Naming several:** the result cannot outlive any of them, and all are locked while it is used

There are no lifetime names to declare or carry in types

A parameter the result views is always passed by reference, and so is an object it views. A read-only parameter, or a small object in its own method, may otherwise be a copy, and a view of it would point into the function

## At the call

```basic
var a = make_samples( ).window( 0 )       ' rejected: a outlives the temporary
return make_samples( ).window( 0 )        ' rejected: leaves its life
total( make_samples( ).window( 0 ) )      ' fine: a temporary lasts to the end of its statement
var b = local_samples.window( 0 )         ' fine, until local_samples ends
return local_samples.window( 0 )          ' rejected
```

Returning a view of your own object or of a parameter that `from` allows passes the borrow on to your caller

## In the function

Every `return` has to view what the signature says: it, its members, elements of them, or a view of those. A view of a local, a temporary or anything not named is an error. A constant or literal views nothing that ends, and can always be returned

## Mutable views

A `MutableView` has to come from a `mutable` parameter or from the object. A method that returns one changes its object, so it cannot be called on a `readonly` variable or parameter

**What a mutable view was reached through stays locked too**, or there would be two ways to write the same elements

```basic
var w = samples.window( 32 )
var sub = w.mutable_view( 2, 4 )
sub[0] = 42                       ' samples.values[34]
```

While `sub` exists only `sub` can be used, and `w` and `samples` are locked.  `w` is usable again after `sub` ends. This is built for the built in views, and a returned view follows it.  `foreach` over part of a mutable view locks that view in the same way

## Objects that hold views

A function may return an object that holds a view, with the same rules. A range over a document needs this

```basic
function elements( T as Type const, readonly text as String ) as std.json.Elements( of T ) from text

function load( readonly text as String ) as Foo[]
	var items = std.json.elements( Foo, text )    ' items borrows text
	var result as Foo[]
	foreach foo in items                          ' foo is a new Foo, with its own data
		result.append( foo )
	next
	return result                                 ' nothing here borrows
endfunction
```

A method of such an object can name its view member, so that what it gives outlives the object

```basic
class Cursor
	var text as std.Char8View

	function name( ) as std.Char8View from text      ' not from the cursor
		return std.Char8View( text, 0, 4 )
	endfunction
endclass
```

An object with several view members borrows from all of their sources at first

## Customization points

The point says what is viewed and every block repeats it, so generic code is checked without knowing the type

```basic
namespace std
	customizable class AsBytes( of T )
		function bytes( readonly value as T ) as View( of Byte[] ) from value
	endclass
endnamespace

customize std.AsBytes( of String )
	function bytes( readonly value as String ) as View( of Byte[] ) from value
		return std.as_bytes( value )
	endfunction
endcustomize

function count_spaces( of T )( readonly text as T ) as Int64
	var bytes = std.AsBytes( of T )( ).bytes( text )      ' borrows text
	' ...
endfunction
```

`from` is needed here, as the method would otherwise view the block's object, which is empty and temporary

A type that builds its bytes when asked would be returning a view of a local, so it uses `std.Source` and its callback instead

## Error messages

The error shows how the view reaches what it views, and where its use ends

```
main.bas:9: error: Cannot change text while view c is active
 9 | 	text = "new"

  c views text:
    main.bas:4   a = std.Char8View( text )
    main.bas:5   b = trimmed( a )              ' from value
    main.bas:6   c = Cursor( b ).name( )       ' from text
  c is in use until its scope ends at main.bas:12
```

Where a call might have kept a view the step says so, as `list may keep a view of text`. The compiler has to record for each borrow the line that made it and what it was made from

## Stricter than needed

Safe code never has a dangling view. The price is that some harmless code is rejected

| Rejected, though harmless                                          | What to do                                     |
|--------------------------------------------------------------------|------------------------------------------------|
| Using the owner after a view's last use, but before its scope ends | add a `scope` block                            |
| Changing something a call might have kept a view of                | end the holder's scope first                   |
| Two mutable views of parts that do not overlap                     | one at a time, or pass each straight to a call |
| An object with several view members after one source has ended     | split the object, or copy the data             |

A rule can be loosened later without breaking a program, but not tightened, so start strict

## Corners

| Corner                                                            | Rule                                                                             |
|-------------------------------------------------------------------|----------------------------------------------------------------------------------|
| A read-only parameter, or an object, that is passed as a copy     | pass whatever the result views by reference                                      |
| An element from a class's own `[]` and `[]=`, passed as `mutable` | it is a copy, written back after the call.  A view of it cannot outlive the call |
| A temporary as the object of a method, `make( ).data( )`          | the view lasts to the end of the statement                                       |
| Storage inside the object, such as a fixed array                  | moving the object is refused while viewed                                        |
| Several `return`s                                                 | each has to view something the signature names                                   |
| A view stored by a call, such as `list.add( v )`                  | assume a changing method may keep any view it is given, as now                   |
| Function values and lambdas                                       | cannot return views, as their type does not say what is viewed                   |
| Generic code where only some types give a view                    | checked for each type used                                                       |
| A view made from a raw handle, `std.sys.view`                     | its author's promise                                                             |
| A returned `MutableView` of a member                              | the caller can change it without contracts being checked again                   |

The copied element and the stored view look ordinary in the source, and a mistake in either leaves a dangling view. Changing a signature's `from` can break callers, so it is part of a library's interface

## Implementation steps

1. **Signatures.**  Built. Parse `from`, apply the defaults, accept view result types: `View`, `MutableView`, `std.Char8View`, `std.CStringView`, `std.BitView` and `std.MutableBitView`. Pass named parameters by reference
2. **Bodies.**  Built. Check that each `return` views what the signature names.  `check/analysis_views.cpp` already follows what a view is of
3. **Calls.**  Built. Treat the call as a view of what is named: lock it, and check temporaries and copied elements
4. **Errors.**  Built, without the line where a scope ends. Record where each borrow was made, and show the path
5. **Customization points.**  Require a block to repeat the point's `from`
6. **Objects that hold views.**  Return them, and name view members in `from`
7. **Docs and tests.**  `doc/arrays.md` and `doc/functions-and-operators.md`, and a test for every row in the tables above

A missed check is a memory safety bug, so each error needs a test, run under AddressSanitizer as well

## Open questions

* A class that holds a view of its own member can change that member while the view is used. This is so for the built in views too, and predates returned views
* How `from` is spelled when a member and a parameter have the same name
* Whether a plain parameter can be named in `from`, which would mean the function cannot change it
* Whether a view member of an element, such as a `std.Char8View` name in a parsed object, can borrow from the text rather than the range
* Whether borrows should end at a view's last use rather than the end of its scope. It only accepts more programs, so it can wait
