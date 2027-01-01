# Iteration Plan: `std.Iterable` and `std.json.Elements`

[← Back to README](../readme.md)

Status: revised 2027-01-01. `std.Iterable` and `foreach` through it (step 2) are built and described in the [language guide](language.md#foreach-through-stditerable). `std.json.Elements` (step 1) is built and described in the [JSON guide](json.md#one-element-at-a-time). Its speed is [measured](#measured).

`foreach` uses the [customization point](compile-time-and-generics.md#customization-points), `std.Iterable`, to loop over types that support sequential value production. Its default calls `has_more( )` and `pull( )` on the value. This document focuses on `std.json.Elements`, a lazy range over a JSON array; the existing iteration protocol is recorded below for context.

## `std.Iterable`

```basic
namespace std
	customizable class Iterable( of T )
		alias Item = std.refl.typeof( std.refl.value( T ).pull( ) )

		function has_more( from as T mutable ) as Boolean
			return from.has_more( )
		endfunction

		function pull( from as T mutable ) as Item
			return from.pull( )
		endfunction
	endclass
endnamespace
```

* A type of your own needs only `has_more( )` and `pull( )`, and no block
* A type you do not own takes a block
* It is for `foreach` everywhere, so it is in the prelude and needs no import

A block can keep its place in its own `var`, as there is one object of it for each loop:

```basic
customize std.Iterable( of Bag )
	alias Item = Int64
	private var at = 0

	function has_more( from as Bag mutable ) as Boolean
		return at < from.items.size( )
	endfunction

	function pull( from as Bag mutable ) as Int64
		at = at + 1
		return from.items[at - 1]
	endfunction
endcustomize
```

## What `foreach` does

```basic
foreach x in group
	' body
next
```

is, for such a group,

```basic
var it = std.Iterable( of G )( )
while it.has_more( group )
	var x = it.pull( group )
	' body
wend
```

* `pull` does not need a call of `has_more` before it. Calling it when `has_more` would give `false` is an error
* `foreach` calls the two in turn, until `has_more` gives `false`
* `x` is a value of the loop's own. It can be changed and moved out, neither of which touches `group`, and it is destroyed at the end of each turn. It need not be copyable
* `foreach readonly x` does not allow `x` to be changed
* `group` is passed as `mutable`, so a `readonly` one is a compile error. A temporary, such as a call's result, is kept until the loop ends, as now
* `break` stops. Nothing more is pulled

### Which one a type uses

1. Arrays and views: built in, as now
2. A class with a `std.Iterable` block: the block
3. A class with `size( )` and `operator []`: as now, with elements changed in place
4. A class with `has_more( )` and `pull( )`: the point's default
5. Anything else is a compile error that names both ways to make it work

3 comes before 4 so that no program that compiles today changes its meaning. `std.HashMap` and `std.HashSet` keep their own path.

## `std.json.Elements`

```basic
import std.json

var total = 0
foreach order in std.json.Elements( of Order )( bytes.view( ) )
	total = total + order.price
next

' an array further in
foreach order in std.json.Elements( of Order )( std.as_bytes( text ), "result.orders" )
	' ...
next
```

The constructor places the iterator at the first element. `has_more( )` only checks whether it is at the end, and parses nothing. `pull( )` requires that it is at the start of an element, parses it, then cleans up, which leaves it at the next element in the index or at the end.

It follows the single-pass intent of JSON Link's `json_array_iterator_once`. Unlike a C++ positional iterator, it need not preserve equality between iterator copies or separate dereferencing from advancement. `pull` produces a value and advances the reader in one operation.

### Structural traversal

`Elements` holds a `std.json.SimdReader` and a borrowed view of the input through that reader. The input cannot change while the range is alive.

* The authoritative traversal cursor is an index into the reader's structural elements, or an equivalent cursor into the structural scanner's current block. It is not a byte position in the document, nor the ordinal of an array element.
* Structural entries can provide byte offsets when the parser needs to access the source text, such as when parsing a number or string. The scanner may retain its own input position, but the range does not maintain a separate byte cursor.
* The reader's structural information may be produced incrementally. Iteration does not require a full-document structural index, an array of element boundaries, or an initial scan to count the elements.
* The structural position following a value is a result of parsing that value, not something independently discovered by the iterator.

For example, in `[10, {"x":[20,30]}, 40]`, the reader visits the structural entries for `10`, the opening brace of the object, and `40` as the starts of the three outer array elements. The ordinary value parser consumes the nested object and its array using the same reader. The range does not separately search for the matching brace or the next outer comma.

### Reader position invariant

After successful construction and after every successful `pull( )`, the reader is positioned at the first structural element of the next array value, or at the logical end of the array.

Construction locates the requested array, consumes its opening bracket and establishes this invariant. An empty array establishes the logical end immediately.

* `has_more( )` is a constant-time, non-consuming, non-validating query of whether the logical end has been reached. It does not scan input, consume a comma or parse a value. Repeated calls return the same result until `pull( )` advances the reader.
* A `true` result from `has_more( )` does not guarantee that another syntactically valid value exists. It only means that iteration has not reached its logical end.
* `pull( )` has a precondition that the reader is at the start of an element, so it has not reached the logical end. `has_more( )` need not have been called; no record of a prior call is needed.
* `pull( )` uses `std.json.auto.parse( T, reader )`, taking the same paths as `from_json` for classes, numbers, strings and other supported types. Parsing advances the existing structural cursor through the entire value, including nested values.
* Before returning the parsed value, `pull( )` performs the enclosing array's structural cleanup: consuming the separator or closing bracket as appropriate and restoring the reader position invariant. Separator handling belongs to this operation, not `has_more( )`.
* Whether the end has been reached is the reader's state, as `SimdReader.has_element( )` consumes what it looks at. The reader needs a query for it that consumes nothing

For `[123, 456, 789]`:

| Operation                     | Reader's resting position  |
|-------------------------------|----------------------------|
| Construction                  | Start of `123`             |
| `has_more( )`                 | Start of `123` (unchanged) |
| `pull( )` returns `123`       | Start of `456`             |
| `pull( )` returns `456`       | Start of `789`             |
| `pull( )` returns `789`       | Logical end                |
| `has_more( )` returns `false` | Logical end (unchanged)    |

The table omits the intervening non-consuming `has_more( )` calls for brevity. The comma is never a resting position.

### Single-pass requirements

* Do not pre-scan a value to find its end and then parse it again.
* Do not skip a value that has already been parsed.
* Do not keep a parsed-value cache to support separate retrieval and advancement operations.
* Do not maintain a second traversal cursor in `Elements`; the reader is the source of truth.
* Do not require a complete structural index or full-array scan in order to begin iteration. Incremental SIMD scanning may look ahead by a block or bounded buffer.

These requirements prohibit redundant value traversal by the iterator, not the normal structural scanning and typed parsing work of `SimdReader`.

### Ownership, validation and termination

* Each returned element owns its data and does not view the input. Move-only elements are supported.
* Checking is as `from_json`'s. A trailing comma is refused, where JSON Link allows it.
* A malformed next value may leave `has_more( )` returning `true`; its `pull( )` throws when parsing that value. Values successfully returned earlier remain available.
* The cleanup after the last element checks what follows it, so without a path, text after the closing `]` makes that `pull( )` throw and the element is not returned.
* Errors in a separator or the closing bracket are detected during structural cleanup. Thus, even if the value itself parsed successfully, its `pull( )` can throw before returning it. Physical input exhaustion without the required closing bracket is a `ParseError`, not successful termination.
* Without a path, reaching the logical end checks that only whitespace follows the root array, including when the array is empty. With a path, or after `break` before the logical end, the remainder of the text is not checked.
* `break` does not require consuming, parsing, or validating the remaining elements. Bounded structural lookahead is permitted.
* A path is member names joined by `.`. Members passed over are skipped. A missing member, or a value that is not an array, is a `ParseError`. Path traversal uses the same reader.
* From a `std.io.MappedFile`, the range is made inside `file.read`, which lends the view.

Needed first (if still outstanding): `SimdReader` has no constructor without arguments, so a class cannot hold one.

## Steps

Each ends with tests in `tests/programs`, in `core` or `std/<lib>`, with `error_` ones for what must not compile.

1. **`std.json.Elements`, used with `while`.** Done, in `lib/std/json/elements.bas`, tested by `tests/programs/std/json/json_elements*.bas`. `SimdReader` takes its input in place, by `__set_input`: assigning it a new reader copies its index, which the generated code did one entry at a time, so that one loop took 48 s to compile with `-O2`. The compiler now copies the bytes of any large value (`tests/programs/core/large_class_moves.bas`), and `__set_input` stays to save the copy. Implement the structural cursor invariant and non-consuming `has_more( )`. Test each kind of element, move-only elements, paths, and that the input cannot change while the range lives. Add the structural traversal and validation tests below.
2. **`std.Iterable` and `foreach`.** Done. The point is in `lib/prelude/iteration.bas`. The checker (`lower_foreach`) replaces such a loop with an ordinary one that makes the block's object and calls `has_more` and `pull`, so the analyses and code generation needed no change. Tests are `foreach_iterable.bas` and `error_foreach_iterable_*.bas`. `std.json.Elements` uses it as it is, with no block
3. **Documents.** `foreach` in `language.md`, the point in `stdlib.md`, `Elements` in `json.md`, and what is left in `json-plan.md`
4. **Measure** `Elements` against `from_json` of the whole array and JSON Link's `json_array_range_once` (and `json_array_range` for comparison), with classes and with numbers. Measure throughput, time to first value, early termination and structural-index memory use. Verify there is no redundant traversal between returned elements. Only if number arrays are much slower, add a scanner for them as JSON Link has.

### Array iteration tests

* Empty, one-element and multiple-element arrays, including a root array followed by whitespace or invalid trailing input.
* Repeated `has_more( )` calls do not advance the cursor, consume separators or perform validation.
* `pull( )` works without `has_more( )`, and at the end is a precondition violation.
* Each successful `pull( )` leaves the reader at the next value's structural entry or at the logical end; termination is established by the last successful pull (or construction for an empty array).
* Nested arrays and objects advance to the correct outer sibling. Structural characters inside strings and escaped quotation marks do not affect traversal, including at SIMD block boundaries.
* Values spanning structural scanner blocks are consumed correctly.
* A bad later value gives `true` from `has_more( )` and throws from `pull( )`; prior successfully returned values remain valid.
* Missing or invalid separators, premature input exhaustion, a trailing comma and missing closing brackets are rejected by parsing or cleanup rather than by `has_more( )`.
* Breaking early does not require reading or validating the entire remaining document. Check that a malformed unvisited value is not parsed and that scanning and structural storage are bounded by progress plus lookahead, not total document length.
* Instrument structural traversal or inspect the implementation to confirm that no independent pre-scan or post-parse skip of each value is performed.

## Measured

2027-01-01, i7-1185G7, one core, median of 15 runs, two rounds on a machine with some other load. Basically with `-O3 -march=native`, JSON Link with clang 22 and the same flags. kostya is 524,288 objects of three doubles and members that are skipped (112 MB). The flat array is 1,572,864 doubles, indented (35 MB).

| Reading                           | kostya   | flat doubles |
|-----------------------------------|----------|--------------|
| `std.json.Elements`               | 49-50 ms | 32 ms        |
| `std.json.from_json` of the array | 50 ms    | 33 ms        |
| by hand, `SimdReader`             | 49 ms    |              |
| JSON Link `from_json_simd`        | 49 ms    | 38 ms        |
| JSON Link `json_simd_array_range` | 44-48 ms | 37 ms        |
| JSON Link `json_array_range_once` | 71-80 ms | fails        |

* `Elements` costs nothing over reading the whole array, and arrays of numbers do not need a scanner of their own
* Since the table, `SimdReader`'s short way for a float takes up to 19 digits (it took 16 after the dot, and about a third of kostya's numbers have more), and `__TokenIndex` prefetches the input. Each took kostya from 55 ms to 51, and the two together to 48-49 ms, level with JSON Link's `json_simd_array_range` at 48-49 ms in the same runs
* `json_array_range_once` refuses `[1.5 ,2.5]` and `[1.5,2.5\n]`, with "Unexpected end of data": after a number it does not pass over space. Found at JSON Link fccc8b2a
* Not measured: time to the first value, ending early, and memory

## Decided

2027-01-01:

* A type with both `size( )` with `[]` and `has_more( )` with `pull( )` uses `size( )` and `[]`
* A `readonly` group is refused. Allowing it would need a second, `readonly` pair of functions in the point
* A path is written as `"result.orders"`, with no way yet to name a member with a `.` in it
* Mappings and options for the elements of `std.json.Elements` come after step 1
* JSON iteration uses the reader's structural cursor; value parsing determines the next structural position.
* `has_more( )` only queries termination, and parses nothing. `pull( )` owns parsing and structural cleanup; no equality preservation, cached answer or separate advancement operation is required.

## Not in this plan

* `foreach` over a channel's `Receiver`, which the [channels design](basically-channels-design.md) proposes. The same point serves it
* A range over the members of a JSON object, as a key and a value
* `std.json.each`, with a function for each element, as `foreach` covers its use
