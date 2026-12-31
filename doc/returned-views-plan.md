# Returning Views

**Status:** Proposed 2026-12-30. Not started

## Goal

Let a function give its caller a view of an object, without copying, as long as the view cannot outlive the object. Today no view can be returned: `A View or a value that holds one cannot be returned from a function`

```basic
class Samples
	var values as Float64[]

	function window( start as Int64 ) as MutableView( of Float64[] )
		return values.mutable_view( start, 16 )
	endfunction
endclass

var w = samples.window( 32 )      ' samples is locked while w is used
```

The built in `.view( )` and `.mutable_view( )` can already do this because the compiler knows what they borrow. The work is to let a signature of a user's function say the same

## Rules

### 1. What is borrowed

The signature alone decides, so a caller never needs the body

| Function                                | The view borrows from   |
|-----------------------------------------|-------------------------|
| A method                                | its object              |
| A function with one `mutable` parameter | that parameter          |
| A function with none, or two or more    | it cannot return a view |

No new syntax is needed

### 2. In the function

What is returned has to be part of what is borrowed: the object, its members, elements of them, or a view of those. A view of a local, a temporary or another parameter is an error

### 3. At the call

**A returned view cannot outlive the object it borrows from.**

```basic
var a = make_samples( ).window( 0 )       ' rejected: a outlives the temporary
return make_samples( ).window( 0 )        ' rejected: leaves its life
total( make_samples( ).window( 0 ) )      ' fine: a temporary lasts to the end of its statement
var b = local_samples.window( 0 )         ' fine, until local_samples ends
return local_samples.window( 0 )          ' rejected
```

Returning a view of your own object or `mutable` parameter is allowed, and passes the borrow on to your caller

### 4. While the view lives

The object is locked as it is by `.view( )` and `.mutable_view( )`: it cannot be changed, moved or destroyed except through the view

### 5. Views of views

A `MutableView` made from another borrows from it, and from what it borrowed

```basic
var w = samples.window( 32 )
var sub = w.mutable_view( 2, 4 )
sub[0] = 42                       ' samples.values[34]
```

While `sub` exists only `sub` can be used, and `w` and `samples` are locked.  `w` is usable again after `sub` ends. This is built for the built in views, and a returned view follows it

A view lasts to the end of its scope, not to its last use

## Hazards found

Checked against the compiler on 2026-12-30

| Source                                                            | Today    | With returned views                                                              |
|-------------------------------------------------------------------|----------|----------------------------------------------------------------------------------|
| A temporary passed to a `mutable` parameter                       | rejected | safe                                                                             |
| A temporary as the object of a method, `make( ).data( )`          | allowed  | rule 3 applies: usable only within the statement                                 |
| An element from a class's own `[]` and `[]=`, passed as `mutable` | allowed  | it is a copy, written back after the call.  A view of it cannot outlive the call |

The last is the easiest to miss: the callee sees an ordinary `mutable` parameter

## Read-only views

A `mutable` argument is always a reference, but a read-only **parameter** may be passed as a copy, so a view of it could point into the callee. A method's object is not copied. So

* A method may return a `View` as well as a `MutableView`
* A function may return either only of its `mutable` parameter. Read-only parameters are left for later, and would need the parameter passed by reference

A method that returns a `MutableView` changes its object, for the rules on read-only values: it cannot be called on a `readonly` variable or parameter

## Result types

`View`, `MutableView`, `std.Char8View`, `std.CStringView`, `std.BitView` and `std.MutableBitView`. A class that holds a view stays unreturnable at first

## Limits

* Function values and lambdas cannot return views, as their type does not say what is borrowed
* A class that returns a `MutableView` of a member lets callers change it afterwards, without its contracts being checked again. That is its author's choice

## Implementation steps

1. **Signatures.**  Accept a view result type where rule 1 names a source, and record the source on the function. Error messages for the other signatures
2. **Bodies.**  Check that each `return` is rooted in the source.  `check/analysis_views.cpp` already follows what a view is of
3. **Calls.**  Treat the call as a view of the argument or object: lock it, and apply rule 3, including the copied elements
4. **Passing it on.**  A function that returns what such a call gave
5. **Docs and tests.**  `doc/arrays.md`, and a test for every row in the tables above

Each error needs a test, as a missed one is a memory safety bug. Run them under AddressSanitizer as well

## Open questions

* Whether two or more sources are needed, and if so how a signature names the one that is borrowed
* Whether generic functions whose result type is a view only for some types are checked per use (proposed)
* Returning classes that hold views
* Read-only parameters as a source

## What it would simplify

* Accessors that give part of a large member without a copy or a callback
* A class could lend its bytes by returning a view, which bears on whether `std.AsBytes` is needed (see [json-plan.md](json-plan.md#views-of-bytes))
* `std.Source.read( from, work )` could become a method that returns the view, for sources that only lend what they hold
