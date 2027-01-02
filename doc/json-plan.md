# std.json Plan — v3

[← Back to README](../readme.md)

Status: 2026-12-31. `import std.json` writes and reads JSON for Booleans, numbers, strings, arrays, nullable types, enums and classes, with mappings. [Status and remaining work](#status-and-remaining-work) is the one place that says what is built and what is left. The rest of this document is the design; the syntax and names of what is not built are not final.

V3 retains V2's demand-driven object parsing, compile-time-sized member locations, shared typed reader and document view, explicit construction of private classes, and reusable customization points. It makes the value-mapping protocol public and extensible, separates mapping resolution from execution, and specifies explicit nested composition and a reusable conversion adapter. The named-alternative semantics of `std.json.use( of Name )( )` are preserved. Exact syntax of the newly proposed APIs is illustrative, not a claim that new compiler facilities are already implemented.

## Status and remaining work

As of 2026-12-31. How to use it is in the [user guide](json.md); this section is what is built and what is left. The code is in `lib/std/json`: `json.bas` (writing, value mappings), `reader.bas`, `classes.bas` (classes, `to_json`, `write`, `from_json`) and `ascii.bas`. The tests are `json_*.bas` and `error_json_*.bas` in `tests/programs/std/json`. `json_fuzz_reader.bas` compares the reader and `skip` with a simple reference reader on generated input, from a fixed seed.

### What works

| Area                      | Built                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       |
|---------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Calls                     | `to_json( value )`, `write( sink, value )`, `from_json( T, source )`. Each takes mappings and options for the value, and the first and last take a named alternative instead                                                                                                                                                                                                                                                                                                                                |
| Types, both ways          | `Boolean`, integers up to 128-bit, floats, `String`, arrays of one size, fixed or not, `std.HashMap` as an object, whose keys can be `String`, integers, `Boolean` or enums, all but `String` written in quotes, nullable types, enums, classes, to any depth                                                                                                                                                                                                                                               |
| Value mappings            | a class with `write` or `parse`, or both, that a block picks with an annotation. `std.HashMap` is one, `std.json.map`, and a program's own works the same way                                                                                                                                                                                                                                                                                                                                               |
| Keys and values           | `std.json.map` (an object), `std.json.entries( "name", "score" )` (objects with a key and a value) and `std.json.pairs` (arrays of two) are for a `std.HashMap` or an array of pairs: a `std.Tuple` of two, a `std.Entry`, or a class with two members, all public. An array keeps duplicates and a map takes the last. In an object, a key is `String`, a number, `Boolean`, `Char8`, `CodePoint`, an enum by its enumerator's name or what `name` gives it, or a class that converts to and from `String` |
| `std.BigInt`              | a number with all of its digits, with `import std.json_bigint`. It is a module beside `std.json` so that other programs do not compile `std.bigint`                                                                                                                                                                                                                                                                                                                                                         |
| Dates and times           | with `import std.json_date`: `std.calendar.YearMonthDay` and `std.time.SysDays` as `"2024-02-29"`, other `SystemClock` times as `"2024-02-29T13:14:15Z"`, read by `std.time.parse_iso8601`. The mapping is `std.json.date`. `std.json.date( "%d/%m/%Y" )` on a member writes and reads by a pattern of `std.time`. `YearMonth` as `"2024-02"`, `MonthDay` as `"02-29"`, `Weekday` as `"Thu"`, times of other clocks without the `Z`. A duration, `Year`, `Month` or `Day` is a number                       |
| Variants                  | only with a layout asked for on a member or a block: `untagged` (the kind of value picks), `intrusive( "type" )` (the tag is in the payload's object), `wrapped( "type", "value" )` (both in an object of their own) and, for a member, `tagged( "type" )` (the tag is another member of the class). A tag is the alternative's name, or `name`'s                                                                                                                                                           |
| Sets                      | a `std.HashSet` is an array, `std.json.set`                                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| Characters and bytes      | `Char8`, `CodePoint` and `std.Char` are strings of one code unit, one code point and one character, so a `Char8` above 127 cannot be written. `Byte` is a number, and a `Byte` array a base64 string                                                                                                                                                                                                                                                                                                        |
| Views                     | `std.View` and `std.MutableView` are written as arrays, `std.Char8View` as a string. None is read                                                                                                                                                                                                                                                                                                                                                                                                           |
| Bit sets                  | with `import std.json_bitset`, and only as asked: `bit_string`, `bit_array` (bit 0 first) or, for a `std.Bitset`, `bit_number`                                                                                                                                                                                                                                                                                                                                                                              |
| Zoned times               | with `import std.json_time_zone`: RFC 9557 text, as `std.time_zone.format_rfc9557` and `parse_rfc9557` have it. Reading is for a `std.time_zone.TimeZone`                                                                                                                                                                                                                                                                                                                                                   |
| Tuples                    | a `std.Tuple` is an array of its elements, in order, and has to have as many                                                                                                                                                                                                                                                                                                                                                                                                                                |
| Arrays with several sizes | any number of them, as arrays of arrays. The rows have to be the same length                                                                                                                                                                                                                                                                                                                                                                                                                                |
| Number options            | each an annotation of its own on a member or block line, for numbers and what holds them (arrays, maps, nullables, `std.BigInt`): `quoted` or `number_or_quoted` (written as a number, read from either); `allow_nan`, `allow_infinity`, `allow_non_finite`; `scientific`, `decimal` and `significant_digits`, the last two taking a count as `decimal( 2 )`; `negative_zero_as_zero`, `negative_zero_as_real`. An option for floats on a member with none is a compile error                               |
| Member mappings           | a value mapping as an annotation on a member or a block line. One with `takes( T )` is used for the first type it takes, going down through nullables, arrays and maps; any other is for the member's own type. A member can have several, with number options, and each is used once, for what it takes: `entries` shapes a map while `date` and `quoted` go on to its values                                                                                                                              |
| Single value types        | `std.json.as_value` on a class or block: the one member or function is written without a key or braces. Its annotations for how it is written apply                                                                                                                                                                                                                                                                                                                                                         |
| Classes                   | all members public with no constructor: nothing to write. Others: `reflect` or `reflect_all` to write, and a `construct` in a block to read                                                                                                                                                                                                                                                                                                                                                                 |
| Annotations               | `name`, `ignored`, `default_value` (reading), `write_null` (writing), `reflect`, `reflect_all`, `use( of Name )( )`, `enum_string`, `enum_string_or_number`, `strict` (reading, on a class or block)                                                                                                                                                                                                                                                                                                        |
| Blocks                    | member lines with their own keys, `construct`, computed output functions, in the order written; `as Name` alternatives                                                                                                                                                                                                                                                                                                                                                                                      |
| By hand                   | `Writer` and `PrettyWriter` for values, enums as text, arrays and objects, which close what is open when they end; `Reader` for every JSON value, with `skip`, `position` and `seek`                                                                                                                                                                                                                                                                                                                        |
| Elements of an array      | `std.json.Elements( of T )` parses one at a time, at the top or at a path of member names. See the [user guide](json.md#one-element-at-a-time)                                                                                                                                                                                                                                                                                                                                                              |
| Sources and sinks         | read from `String`, `Byte[]` and `std.io.MappedFile`; write to `String`, `Byte[]`, `std.io.File` and `std.io.out`                                                                                                                                                                                                                                                                                                                                                                                           |
| Mapping checks            | compile errors for two members with one key, a `std.json` member annotation on a whole class or block, `reflect` on a block, a public field in a block (usually a member line written with a type), two annotations of a member for one type or the same one twice, and an alternative for a type that the value cannot hold                                                                                                                                                                                |
| Reading checks            | structure everywhere, and everything about a value that is parsed. What is skipped follows [what reading checks](#what-reading-checks). Missing members; the first of a duplicated key of a class is used, and the last of a map's; number ranges; at most 512 deep; a `ParseError` with a reason and byte offset                                                                                                                                                                                           |

Reading is demand driven, as [designed](#demand-driven-object-parsing), with no document built. It needed no language change: a function calls itself with one more parsed value as `...args`, which also works for members that cannot be copied.

### Performance

`examples/json/twitter.bas` and `canada.bas` on an i7-1185G7, clang 21, against JSON Link's test types built with `-O3 -march=native`, measured 2027-01-01.

| Best time     | Basically  | JSON Link (`from_json_simd`) |
|---------------|------------|------------------------------|
| twitter read  | 375-425 us | 200-260 us                   |
| twitter write | 68-75 us   | 41 us                        |
| canada read   | 1.76 ms    | 2.26-2.38 ms                 |
| canada write  | 2.33 ms    | 3.03 ms                      |

The ranges are between runs on a machine with other load. canada is faster than JSON Link both ways, and float reading and writing are not places to look. The work is on reading twitter.

#### Work by section, reading twitter

Thousands of cycles and of instructions per read. The totals are from hardware counters. The split is from sampling each event and sorting by function, in heavily inlined code, so take the smaller rows as rough.

| Section                              | Cycles, Basically | Cycles, JSON Link | Gap     | Instructions, Basically | Instructions, JSON Link | Gap      |
|--------------------------------------|-------------------|-------------------|---------|-------------------------|-------------------------|----------|
| Class building, with finding members | 704               | 343               | 361     | 2102                    | 995                     | 1107     |
| Structural index and UTF-8 check     | 418               | 230               | 188     | 1345                    | 516                     | 829      |
| Strings, with copying them           | 223               | 178               | 45      | 526                     | 442                     | 84       |
| Skipping unused values               | 129               | 91                | 38      | 428                     | 439                     | -11      |
| `malloc` and `free`                  | 98                | 130               | -32     | 251                     | 318                     | -67      |
| Kernel and other                     | 13                | 68                | -55     | 9                       | 87                      | -78      |
| **Total**                            | **1587**          | **1040**          | **547** | **4661**                | **2799**                | **1862** |

Instructions are where the difference is: we run 1.66 times as many. Class building and the index are nearly all of it.

#### Finding members

The algorithm is JSON Link's: try the expected member in one step, otherwise search forward and note where the values passed over are. On twitter.json, by running the algorithm over the file with the example's classes, 86% of lookups are one step, 5% are already noted and 9% search. There are 27,000 name comparisons in the searches, and 1,079 keys that no class has.

Tried on 2027-01-01, none of which made reading measurably faster:

* Inlining `__TokenIndex.advance`, under 1% fewer instructions
* Parsing directly after a one-step match, no change in instructions, so the compiler was already removing the read back
* No bounds checks on the shortcut's reads of the index, under 1% fewer instructions

Done: space between a key's closing quote and its colon is now walked back over, as in JSON Link, on a branch marked unlikely. Such a key used to be read the slow way, which made a read of twitter written as `"name" :` three times slower (4703k cycles to 1597k). Compact input pays about 1% for it.

Still open: a search tests each member's length in turn, and could pick by length once. The line that compares is about 2.5% of reading, which bounds the gain.

#### Earlier findings that still hold

* Checking UTF-8 over the whole input was about 200k cycles. No such check was found in JSON Link's parse path. In `__TokenIndex.fill` LLVM also turns one 32-byte vector into a 256-bit integer and rebuilds it byte by byte; loading both halves before the branch made it slower
* Checking only parsed strings that have non-ASCII bytes, with a second scan of each, saved 100k of 1910k, and 199k with no check
* Class results are built in the caller's memory and nothing is copy-constructed. Moving members into objects costs about the same as in JSON Link
* The token index is never built again for the same text
* Compiling a program that reads mapped classes takes about 2.6 s with an optimized compiler. It was 18 s before the compile-time evaluation work of 2026-12-31. The `-O0` development build is several times slower

### What needs to happen

In the order suggested.

**1. Make what is built solid**

* Fuzz the reading of classes, where keys come in any order and the reader goes back to earlier values. `json_fuzz_reader.bas` covers `skip` and the reading functions, not this
* Tests of object reading speed against JSON Link
* Shorter compile errors. A type that cannot be read is reported through the `where` of `std.Source`, with the reason at the end of a long message
* Keep the [user guide](json.md) in step with the library

**2. The mapping protocol in full** ([composition](#mapping-protocol-and-composition))

* The options of `string` and `boolean`
* The `converted` adapter and `raw`, which are left for now
* Arrays, strings, numbers and nullable types as value mapping objects. Only `std.json.map` is one; the rest are built into the type dispatch
* Member lines that name an accessor
* The mappings of keys and values for a program's own containers, which needs [`foreach` over your own ranges](#6a-foreach-over-your-own-ranges). A member's `enum_string` does not reach the keys of an object

**3. Speed**, on twitter.json, in this order

1. Dates. Done in `std.time`, 2027-01-01, see [dates](#dates). Open: `std.json.date` does not reach the compiled reader, as it keeps its pattern in a variable
2. Writing: size the output buffer up front, as copying and page faults are about a quarter of the time, then `write_string`
   * Measured 2027-01-01, µs per twitter write with the heap held by the process and with it returned to the system between writes: today 80 and about 200, 512 KB reserved first 84 and 193, no final copy into a `String` 79 and 143. So sizing the buffer first does not help. Next is a `String` that takes over the buffer instead of copying it
   * Done 2027-01-01: `String` copied its bytes into a temporary array before copying them into itself, as `std.sys.view` kept in a `var` copies. Passing the view directly took a twitter write from about 87 µs to 73 and removed 410 allocations from a read. Measure again whether taking over the buffer is still worth it
3. UTF-8: check only parsed strings and keys, as part of the scan of each string. Text outside strings that is not ASCII is already refused or is in a skipped value. Skipped strings are then not checked, which changes [what reading checks](#what-reading-checks). Every path that hands text to the program has to check
4. Escaped strings: reserve once, copy the runs between escapes and check once
   * Done 2027-01-01 for string values: `SimdReader` bounds the text by the next token and decodes straight into the `String`, one allocation, 387 fewer on a twitter read and about 3% fewer cycles. `read_text`, keys and the byte-at-a-time `Reader` still build a `Byte[]`
5. Member names: compare with the known name inline instead of calling `String.__IsText`, about 4-5% of reading
   * Done 2027-01-01: `String.__IsText` is inlined where member names are compared, so a constant name folds to a few word comparisons. 4.8% fewer cycles on a twitter read, best time about 409 µs to 375. Class building is what is left
6. Class building: profile it before changing anything, starting with how the 38 members of `User` are moved
   * Profiled 2027-01-01, see [work by section](#work-by-section-reading-twitter). Moving `User` is not the cost. Next is counting instructions by area inside class building, on both sides

#### Reading one element at a time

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
* Since the table, `SimdReader`'s short way for a float takes up to 19 digits (it took 16 after the dot), and `__TokenIndex` prefetches the input. Together they took kostya from 55 ms to 48-49 ms, level with JSON Link's `json_simd_array_range` in the same runs
* `json_array_range_once` refuses `[1.5 ,2.5]` and `[1.5,2.5\n]`, as after a number it does not pass over space. Found at JSON Link fccc8b2a
* Not measured: time to the first value, ending early, and memory

#### Dates

* A pattern that is a constant is turned into a table of steps while compiling, and the compiler unrolls the loop over it. A function for each element of each pattern was a little quicker, 299 cycles a date against 338, but `calendar_parse.bas` took 21 s to compile instead of 6 s (4.7 s before)
* Names are found by their first three letters as one number, and `resolve` takes an ordinary year, month and day directly
* Formatting gathers the text in a buffer and makes the `String` once
* Reading the twitter pattern went from 564 to 338 cycles a date when constant, and 685 to about 490 when not. Formatting it went from about 1800 to 800
* twitter.json writing went from about 1200k to 1030k cycles (170 to 128 us), and reading about 3% quicker, which is near the noise
* **For later, a language change:** `std.json.date`'s pattern should be a constant, and a program that needs one known only when it runs writes its own mapping. That needs `String` value parameters, `class Date( of Pattern as String const )` where only `Int64` can be one today, and a result type that can use a `const` parameter, so that `std.json.date( "%F" )` returns `std.json.maps.Date( of pattern )`. A library cannot require a constant today: the version for other arguments is checked even when no call uses it, and `where std.refl.can_evaluate( p )` is false even for a literal
* `examples/json/twitter.bas` reads and writes Twitter's dates with a mapping of its own, by fixed position. It writes the same text, and took writing from 123 to 81 us and reading from 460 to 435 us

Also open: compile time, as the move and throw analyses still walk what an evaluation reaches, and each new function means generating code again.

**4. Full checking with `strict`**

Decided 2027-01-01, not built. Today `@std.json.strict` only refuses unknown keys.

* `@std.json.strict` on a class or block checks all the structure and validity of its object's text, and everything nested in it, marked or not: skipped values too, UTF-8 included, and no trailing commas
* `@std.json.reject_unknown`, a new annotation on a class or block, makes an unknown key an error. That is what `strict` does today
* The two are independent: `strict` checks an unknown key's value in full and passes over it
* A class that is not `strict` reads as fast as it does now

A way to build it, not tried: before a `strict` object is read, go over it with `Reader.skip( )` and check its bytes are UTF-8, then read it as usual. A reader has to remember how far it has checked, so that `strict` objects inside one another are not each checked again.

To change with it: the `unknown_member` comment in `reader.bas`, the intrusive variant check in `variants.bas`, the compile errors in `classes.bas`, the tests `json_read_strict`, `error_json_strict_member` and `json_variants`, and `doc/json.md`.

**5. Later**

* A range over the members of an object, as a key and a value
* Mappings and options for the elements of `std.json.Elements`
* A way to write a path to a member with a `.` in its name
* The document view and `ValueLocation`
* An optional `json.Value`

[Streaming input](#streaming) and JSON lines are off the table.

### Decided

2026-12-31:

* Maps follow JSON Link's: an object whose member names are the keys, with other keys than `String` written as strings, or an array of objects with a key and a value member. Either fills a container that the program picks
* A duration is a number, its count. So are a year, a month and a day. Clocks and the other calendar types are strings. A program that wants otherwise picks a mapping
* A variant has no default representation: a mapping says which of the four layouts it has
* An array with more than one size is written as arrays of arrays
* `Writer` keeps track of what is open, and closes it when it goes out of scope, as JSON Link's `json_writer` does

A mapping for a number that the library cannot convert reads it with `reader.read_integer_text( work )`, which gives `work` the text of an integer of any size. `std.BigInt` does, and writes its digits as they are.

## What reading checks

Reading parses the structure well enough to pass over a value, and fully checks only what is parsed into a value.

**Checked in everything that is parsed**

* The brackets, commas, colons and keys of every object and array that is read
* The spelling and range of every number, `true`, `false` and `null`
* The escapes of every string, and that it is UTF-8, is closed and has no control characters
* Nothing but space follows the value

**Skipped values**, such as the value of a key that no member has

* A string, number, `true`, `false` or `null` is passed over by its first character. The rest of its spelling is not checked, so `01`, `nul`, `"\q"` and a string holding a raw control character or bytes that are not UTF-8 are accepted
* An object or array is passed over to its matching close. Brackets are counted, `{` and `[` alike, so nothing inside is checked: not commas, colons, keys, values or which kind of bracket closes which
* There is no depth limit
* The text ending before the close is an error

**The rest of an object**, once every member of the class has been read

* A `,` or `}` must be next. The rest is skipped to the object's close in the same way, except that the closing bracket must be `}`, so a trailing comma there is accepted, as are later duplicate keys, whatever they hold

A program cannot rely on anything listed as not checked being refused, and a test should not require it. `std.json.Reader` checks all of what it passes over, UTF-8 included. `@std.json.strict` on a class refuses unknown keys, so there is no value to pass over for one

## Goals

* Writing and reading JSON takes nothing from the developer unless the JSON differs from the class
* Mappings are declarative: they say what is in the JSON, and the library does the writing and reading
* A type needs no member functions, default constructor or particular constructor
* A type can be mapped by someone who does not own it
* Default mappings are found by the library. Nothing needs to be registered or passed at the call; callers may explicitly select another representation
* A standard or third-party value mapping can be used at the root, in a member, or inside any compatible composite mapping, without changing the parser or writer
* Reflection, customization points and annotations resolve to the same compile-time representation used for direct mapping selection
* Enough declarative mapping and configuration to handle most JSON
* Parse directly into the desired types without a mandatory DOM, structural index of the entire document, or heterogeneous temporary object storage
* Let the same parsers navigate or extract arbitrary JSON values
* Preserve the construction, ownership and invariant guarantees of Basically

## Use

```basic
import std.json

class Person
	var name = ""
	var age = 0
endclass

var text = std.json.to_json( person )        ' {"name":"Ann","age":42}
var back = std.json.from_json( Person, text )
```

## What the developer writes

| Situation                                                    | What to write                                                                         |
|--------------------------------------------------------------|---------------------------------------------------------------------------------------|
| All members public                                           | nothing                                                                               |
| A class with private members, using only the public ones     | `@std.json.reflect` on the class                                                      |
| A class with private members, using all of them              | `@std.json.reflect_all` on the class                                                  |
| Change the mapping of your own class                         | annotations on its members                                                            |
| Change the mapping of a type you do not own                  | a `customize` block                                                                   |
| Reuse a named alternative for a member                       | `@std.json.use( of Name )( )`                                                         |
| Select an explicit, potentially composed value mapping       | the mapping object itself, such as `@std.json.array( std.json.signed )`               |
| Add a new reusable JSON representation                       | a conversion adapter or a class satisfying the value-mapping protocol                 |
| `T( members... )` is not how to make a `T`                   | a `construct` function in the block                                                   |
| A class with private members is to be parsed                 | an explicit construction customization or opt-in, separate from permission to reflect |
| Omit a public member from JSON but supply it to construction | `ignored` and an explicit `default_value` construction value, or a custom `construct` |

A class with only public members needs no reflection opt-in, so each member is written unless marked `ignored`, including one such as a password. A class with any private member must explicitly opt into its JSON representation, by `reflect`, `reflect_all`, a `std.json` member annotation or a `customize` block; otherwise using it with `std.json` is a compile error.

Permission to reflect is not permission to construct by writing private or readonly fields. A class with private members also needs to explicitly opt into the construction part of its Mapping when parsed. This may be a custom `construct` or an explicit opt-in to a legal existing construction operation. Writing such a class does not require that it can be read.

## Mappings

`std.json.Mapping( of T )` is a [customization point](compile-time-and-generics.md#customization-points) for resolving a type's representation. It is not the interface that every value mapping must implement: individual value mappings are ordinary composable classes, described below. The point declares nothing. A block with no `construct` is made with `T( ...members )`.

```basic
namespace std.json
	customizable class Mapping( of T )
	endclass
endnamespace
```

A block says what is in the JSON:

```basic
customize std.json.Mapping( of Foo )
	@std.json.name( "width" ) member x          ' Foo.x, as "width"
	member y

	function area( f as Foo ) as Int64       ' written as "area", skipped when reading
		return f.x * f.y
	endfunction
endcustomize
```

* A member line, `member x`, names a mapped value of `Foo`. It can name a field or a suitable read-only, zero-argument accessor (accessor spelling is to be finalized). The value is written, read and passed to `construct`. Its JSON key is its name unless renamed.
* A block with explicit member lines describes the complete representation, not a patch to the automatically reflected member list. Adding a public field to the mapped class must not silently change such a mapping. A block that only customizes construction can use the inferred member list; an explicit empty-object mapping needs an unambiguous spelling.
* **Keys are unique.** Two members, or a member and a computed output function, with one key are a compile error. When two members come from one JSON value, the block maps the value once and its `construct` makes both members from it
* A public function in the block makes a value that is only written, under the function's name. A helper is `private`
* `construct` takes the mapped values in the order of the lines (plus explicitly supplied construction-only defaults). A block replaces it when `T( ...members )` is not how to make a `T`. Output-only functions do not become constructor arguments
* With the default `construct`, the lines that name members must be in the order the class declares them, or it is a compile error.  `T( ...members )` would otherwise swap two members of one type without any complaint, such as `member y` listed before `member x`. A block with its own `construct` may list them in any order:

```basic
customize std.json.Mapping( of gps.Position )
	member latitude
	member longitude

	function construct( latitude as Float64, longitude as Float64 ) as gps.Position
		return gps.from_degrees( latitude, longitude )
	endfunction
endcustomize
```

### Construction

The inferred mapping and a default implicit memberwise constructor work together for ordinary public data classes. A user-defined constructor with compatible parameter types is not proof that its parameters mean the same thing as the reflected members; require an explicit construction selection or a custom `construct` when the correspondence is not guaranteed.

For classes with private members, reading requires explicit construction opt-in. The opt-in authorizes a construction operation, not unrestricted field writes. Call a legal constructor or factory; the library does not use reflection to manufacture a class that violates its invariants or ownership rules. Domain validation of untrusted data must occur before calling a constructor whose contracts would otherwise fail; a custom `construct` can do so and throw a recoverable error.

The library also needs to supply values for intentionally excluded public fields when a memberwise constructor expects them. This is done with explicit defaults or a custom constructor mapping, not by treating all member initializers as wire defaults.

### Required members and defaults

A mapped input member is required unless its type has a `std.Nullable` customization or the mapping supplies an explicit default. An initializer does not make it optional: `var port = 8080` still requires `"port"`.

The proposed `default_value( value )` annotation supplies a construction value:

* On a normal mapped member, it is used when the key is absent. If present, the value is parsed normally. It does not make explicit JSON `null` valid for a nonnullable type.
* On an ignored public member that still needs a constructor argument, it supplies that argument. There is no JSON key to read or write. This lets an ordinary memberwise constructor be used even when some public members are excluded.
* An ignored member without a construction default is simply not mapped; a custom constructor or another legal construction mechanism must initialize it if the default memberwise operation cannot do so.
* A missing nullable member without an explicit default uses its empty value. A provided default takes precedence for absence.

```basic
class Connection
    var host as String
    @std.json.default_value( 8080 ) var port as Int32
    @std.json.ignored @std.json.default_value( false ) var processed as Boolean
endclass
```

Reading `{"host":"localhost"}` constructs a `Connection` with port 8080 and processed false. Writing it includes host and port but not processed. Default omission on writing is a separate policy.

Defaults must be valid for the mapped argument type; defaults for move-only types, if needed, can use a custom construction function. The annotation spelling and whether to combine the two default cases in one annotation are provisional.

### Nullable customization point

Nullability is a property customized independently of JSON, not a recognition of the class `Optional`. Introduce a standard-library customization point, provisionally `std.Nullable( of T )`, and a default block for `Optional( of V )`. Third-party nullable types opt in with their own block.

The point declares what a type must supply. All of it is required, so the point exists only for types that have a block:

```basic
namespace std
	customizable class Nullable( of T )
		alias Value                                             ' the contained type
		function has_value( readonly from as T ) as Boolean
		function get_value( readonly from as T ) as Value
		function construct_value( value as Value ) as T
		function construct_empty( ) as T
	endclass
endnamespace

customize( of V ) std.Nullable( of Optional( of V ) )
	alias Value = V

	function has_value( readonly from as Optional( of V ) ) as Boolean
		return from.has_value( )
	endfunction

	function get_value( readonly from as Optional( of V ) ) as V
		return from.value( )
	endfunction

	function construct_value( value as V ) as Optional( of V )
		return Optional( of V )( value )
	endfunction

	function construct_empty( ) as Optional( of V )
		return Optional( of V )( )
	endfunction
endcustomize
```

A library asks whether a type is nullable with:

```basic
when std.refl.is_customized( std.Nullable( of T ) ) then
```

`std.refl.is_customized` answers `false` for a type with no block, without naming the point for it. An `alias` of `std.Nullable( of T )` does name it, and is a compile error for such a type, so ask first. A type with no block is never nullable

`get_value` returns a copy, so it does not work for a value that cannot be copied: `Optional.value` needs a copyable `T`, and its only other way out, `take`, empties it. Writing such a value needs a way to lend it, which is open

Mappings apply the value's mapping to `Value`, and `null` is the empty value. In objects, an empty nullable member is left out by default, or written as `null` with `write_null`; in arrays and at the top level it is written as `null`

Support for a required nullable member and distinguishing absence from explicit null (e.g. for PATCH requests) can be added as explicit policies. Do not assume every nullable type distinguishes three states.

## Mapping protocol and composition

The fundamental abstraction is a value mapping: a compile-time description of how a Basically value is represented in JSON. A mapping may contain other mappings, and a user-defined mapping is usable in the same positions as a built-in mapping when it satisfies the required interface. No inheritance, runtime registry, dynamic dispatch, library modification or special recognition of the user's mapping class is required.

### Resolution versus execution

There are three layers:

1. **Resolution:** deduce the representation of a Basically type, apply its customization block and annotations, incorporate named alternatives and explicit mapping selections, and validate the resulting composition at compile time.
2. **Effective mapping:** a tree of value mappings and, for objects, member and construction descriptors. It may contain lazily resolved references to recursive types; it must not require infinite compile-time expansion of a recursive type.
3. **Execution:** run the resolved mapping against the shared reader or writer. The execution of an array or nullable mapping is independent of how its child mapping was selected.

For example, the following class:

```basic
class Foo
    var name as String
    var values as Optional( of Int64 )[]
endclass
```

resolves conceptually to:

```text
object(Foo,
    member("name", string),
    member("values", array(nullable(signed)))
)
```

This is a conceptual description, not an allocated runtime tree. An effective mapping is represented by mapping objects, which hold their options and children, and by generated code. Options which affect a mapping must be part of its resolved configuration, not hidden global variables. Reader/writer policy (limits, diagnostics, indentation, etc.) is carried separately where appropriate.

The library's type deduction may recognize standard types and capabilities. After resolution, generic execution must not dispatch on a closed list of mapping classes. The same resolved representation is used for parsing, writing, document navigation and any future schema generation.

### Value classes

Each JSON representation has a class implementing the applicable directions, in the namespace `std.json.maps`.  `std.json` has a `const` object of each, with a lowercase name, which is what a mapping is written with:

```basic
namespace std.json.maps
	class Signed ... endclass
	class Array( of E ) ... endclass
endnamespace

namespace std.json
	const signed = std.json.maps.Signed( )
	const array = std.json.maps.MakeArray( )      ' called with the element's mapping
endnamespace
```

Calling an object configures it or composes it, so `array( array( string ) )` writes and parses a `String[][]`, and the element's type is worked out from the argument. The classes for strings and Booleans cannot be named `String` and `Boolean`, which would hide the built-in types inside `std.json.maps`; `JsonString` and `JsonBoolean` are used here. Some mappings are wrappers or transformations, not a new JSON kind.

| Example mapping               | Representation  |
|-------------------------------|-----------------|
| `signed`                      | 42              |
| `string`                      | "hello"         |
| `array( signed )`             | [1,2,3]         |
| `array( array( signed ) )`    | [[1,2],[3,4]]   |
| `nullable( signed )`          | 42 or null      |
| `array( nullable( signed ) )` | [1,null,3]      |
| `nullable( array( signed ) )` | [1,2,3] or null |
| `map( string, signed )`       | {"a":1,"b":2}   |

For objects, member descriptors carry names, aliases, paths, value mappings and input/output presence policies. Construction argument descriptors separately describe how to supply arguments to `construct`, including construction-only defaults. They normally correspond to member lines, but need not be one-to-one: a computed output member has no input or construction argument, and an excluded field may have a construction argument with no member key. Future input-only members and nested paths should fit this distinction.

Member lookup, duplicate handling, required/default logic and positioning belong to the object mapping/reader, not to its individual child value mappings. A child mapping represents one JSON value and has no key of its own. For nested paths, compile-time resolution must reject conflicting path/key definitions (including prefix collisions), unless a deliberately defined policy supports them.

### Kinds

The basic JSON types are an `enum`. Skipping and variants use it; the class chooses the parser:

```basic
enum Kind
	null
	boolean
	number
	string
	object
	array
endenum
```

| Basic type                  | Classes                      |
|-----------------------------|------------------------------|
| `boolean`                   | `boolean`                    |
| `number`                    | `signed`, `unsigned`, `real` |
| `string`                    | `string`, `date`             |
| `object`                    | `object`, `map`              |
| `array`                     | `array( element )`, `tuple`  |
| the value's kind, or `null` | `nullable( value )`          |
| any                         | `raw`, `by_kind`             |

A mapping has at most one kind, given by its `kind( )` function. The kind can depend on the mapping's options, and is worked out while compiling when the mapping is a constant:

```basic
class Signed
	var quoted = Quoted.never

	function kind( ) as Kind
		if quoted = Quoted.always then
			return Kind.string
		endif
		return Kind.number
	endfunction
	' write and parse
endclass
```

* Another form of a type is another mapping, chosen with `as` and `use`
* A wrapper such as `nullable` or a conversion takes the kind of the mapping it holds.  `nullable` also accepts `null`, which is not a second kind. How a mapping says that it does is open
* `raw` has no kind, as it takes anything, so it cannot be an alternative of `by_kind`
* A custom mapping says its kind as a built-in one does; nothing is decided from a list of the built-in classes

### The two functions and their contract

A mapping is given one object, a writer or a reader, and nothing else:

```basic
class Array( of E )
	function write( of O )( out as O mutable, readonly values )
		out.open( "[" )
		var first = true
		foreach v in values
			out.separate( first )
			first = false
			element.write( out, v )
		next
		out.close( "]" )
	endfunction

	function parse( of R )( T as Type const, reader as R mutable ) as T
		var element as E
		var result as T
		reader.begin_array( )
		while reader.has_element( )
			result.append( element.parse( std.refl.typeof( result[0] ), reader ) )
		wend
		return result
	endfunction
endclass
```

`write` is as built, where `element` is the mapping the array was made with.  `parse` is proposed; a stand-in of this shape parses and writes back today.

**As built for a whole type**, a block picks a mapping with an annotation, and the two functions are also given `values`, the mapping for what is inside. That keeps the alternative asked for at the call, and a member's `enum_string`, which a mapping made as a constant would not know:

```basic
class Items
	function write( of O, C )( out as O mutable, readonly bag, values as C )
	function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
endclass

const items = Items( )

@items
customize( of T ) std.json.Mapping( of Bag( of T ) )
	alias Values = T
endcustomize
```

`Values` says what the mapping holds, so that an alternative or `enum_string` that could do nothing is refused. Without it, neither is checked. The block can have no member lines or public functions. A member picks one with the same annotation, such as `@items var bag`, and it cannot also have `use( of )`.

* A value mapping has no key of its own; the key belongs to the member.
* The writer owns the sink and the indent depth. The reader holds the view of the input, the position and the structural index, so a mapping sees none of them
* A readable mapping consumes one complete JSON value, returns the requested type (including a move-only result), and leaves the cursor at the defined end of the value; the enclosing reader handles separators and enclosing delimiters. A previously located value may be parsed from a bounded view with its end known.
* A writable mapping emits one complete JSON value and leaves its enclosing structure intact. It must not emit an object's key or the parent's separators.
* Options are [values of the mapping object](#options-of-a-mapping)
* A composite mapping invokes its child mapping through this same contract; `array` appends as it parses.
* A mapping declares which target types and directions it supports. Validate compatibility with constrained generics/reflection at compile time when the direction is instantiated. Writing need not require a parser or constructor; parsing need not require a writer. The precise predicate syntax is open.
* A mapping can use the shared typed reader/writer operations and other value mappings. A normal extension does not manipulate structural-index internals, private cursor state, or the sink. Raw input/output is exposed only through scoped reader operations and checked raw-value facilities.
* Optional capabilities (e.g. specialized structural skip, reservation estimate, schema information) may be detected independently. The basic protocol does not depend on them. A specialized skip must preserve the active validation guarantees and cannot be used to avoid checking data that the selected policy requires.

The interface should stay small. A converter or mapping author must not reimplement Unicode escaping, number grammar, separators, bounds checks, resource limits, or cursor restoration. Public checked operations must preserve these guarantees for extensions too; unchecked low-level operations are not presented as safe extension points. Error and context propagation follow the common reader's diagnostic model.

### The writer and reader

Writing has two classes. A mapping is given an `Output`, and JSON written by hand uses a `Writer`:

|         | `std.json.Output`, for mappings                               | `std.json.Writer`, by hand                                  | `std.json.Reader`                                                      |
|---------|---------------------------------------------------------------|-------------------------------------------------------------|------------------------------------------------------------------------|
| Values  | `write_null`, `write_boolean`, `write_number`, `write_string` | the same, and `write_value`                                 | `read_null`, `read_boolean`, `read_number`, `read_string`, `read_text` |
| Text    | `write`, several pieces as they are                           |                                                             | `read_text`, lends a `View( of Byte[] )`                               |
| Arrays  | `open`, `separate`, `close`                                   | `open_array`, `close_array`                                 | `begin_array`, `has_element`                                           |
| Objects | `first_member`, `member`, `close`                             | `open_object`, `add_key`, `write_key_value`, `close_object` | `begin_object`, `has_member`, `read_key`                               |
| Other   |                                                               |                                                             | `kind`, `skip`                                                         |

* **Separators:** `Writer` adds commas and newlines itself. A mapping says where they go, with `separate`, `first_member` and `member`, so that a class costs no checks per member.  `has_element` and `has_member` will consume the comma or the closing bracket
* **One value:** `Writer` refuses a second value at the top. A mapping is trusted to write exactly one
* **Misuse:** a value in an object without a key, a key outside one, or closing what is not open, throws `std.json.Error`. So does `close_object` after a key with no value, though `finalize` gives that key a `null`
* **Ending:** a writer closes what is open when it ends. A destructor cannot throw, so a sink that fails then stops the program; `finalize( )` first to catch it. After a value that could not be written, nothing more is written and nothing is closed, so that the text is not taken to be whole
* A writer can be moved and not copied, as two would close the same JSON
* **Lent text:** `read_text( work )` calls `work` with a `View( of Byte[] )` of the string and returns what `work` gives. The view cannot outlive the call, which the compiler checks, and text with escapes is built in a local. `work` cannot move the reader. Built 2027-01-01, and used by the parsers of dates, zoned times, bit sets, base64, quoted numbers, enum names and single characters. Variant tags still make a `String`
* **Object mappings:** the library's parser for classes also uses the saved member locations. They are not part of the public reader
* Both writing classes are generic over their sink and own it, as Basically has no stored references; `std.json.write` swaps the sink in and out. Text produced by a converter is never silently treated as raw JSON

### Options of a mapping

A mapping's options are values of the mapping object, as `enum`s, with defaults. Calling it gives a configured mapping, and that object is what an annotation holds and what `array`, `nullable` and the others are given:

```basic
enum Quoted
	never
	always
endenum

class Signed
	var quoted = Quoted.never

	operator ()( q as Quoted ) as Signed
		return Signed( q )
	endoperator

	function write( of W )( writer as W mutable, readonly value )
		if quoted = Quoted.always then
			writer.write_string( value as String )
		else
			writer.write_number( value )
		endif
	endfunction
	' kind and parse
endclass

class Array( of E )
	var element as E
	' kind, write and parse use element
endclass

class MakeArray
	operator ()( of E )( element as E ) as Array( of E )
		return Array( of E )( element )
	endoperator
endclass

const signed = Signed( )
const array = MakeArray( )
```

```basic
@std.json.signed var a as Int64                                    ' the default
@std.json.signed( std.json.Quoted.always ) var b as Int64          ' configured
@std.json.array( std.json.signed( std.json.Quoted.always ) ) var c as Int64[]

const ids = std.json.array( std.json.signed( std.json.Quoted.always ) )
```

A stand-in of this works today, as an annotation and as a constant.

* Each option has its own `enum`, so a mapping can take several in any order, with a pack
* A mapping of your own works the same way, and its configured object is its annotation
* Named parameters, when the language has them, apply to these calls with nothing to redesign
* `write` and `parse` test options with an ordinary `if`. As the mapping is usually a constant, the optimizer is expected to remove the test, which is not guaranteed. A mapping where measurements show a cost can have a type of its own for that case
* Adding an option with a default breaks no one. Changing a default silently changes the JSON, so defaults are part of the format
* Options do not flow from an outer mapping into its children. Settings for a whole call, such as indentation and limits, belong to the writer or reader

### Skipping

* A known member: check that the first token fits the mapping's kind, or is `null` for a nullable one, then use the matching skip. In structural-only mode, a string needs its closing quote and an object or array its matching bracket.
* An unknown key: the first byte alone decides the skip
* Checking the spelling of numbers and literals in a skipped value is [not promised](#what-reading-checks)
* `by_kind` rejects two alternatives of one kind, when compiling

### Third-party mapping example

The conversion adapter below is usually the simplest way to introduce a representation, but the protocol must also support an independently implemented mapping. As a protocol test, a third-party library might implement a hexadecimal representation of an unsigned integer using semantic string operations:

```basic
class HexUnsigned
	function kind( ) as Kind
		return Kind.string
	endfunction

	function write( of W )( writer as W mutable, readonly value )
		writer.write_string( integer_to_hex( value ) )
	endfunction

	function parse( of R )( T as Type const, reader as R mutable ) as T
		return checked_hex_to_integer( T, reader.read_string( ) )
	endfunction
endclass

const hex_unsigned = HexUnsigned( )
```

The writer and reader calls are proposed, and the two hex functions stand for the library's own, with `T` limited to unsigned integers. Invalid hexadecimal text and overflow produce recoverable errors. The writer and reader still handle JSON syntax. To avoid allocating the text, a mapping can use `read_text`.

Exercise this mapping directly, as an element of an array, inside a nullable mapping, in a reflected object member, and in an unambiguous variant. Also test a purposely write-only mapping and a mapping with an incompatible target. Neither example may add a case to a central mapping-type switch. The reader/writer interface must enforce its value boundary, depth and resource policies without requiring an unconditional pre-scan of well-formed data solely to support extensions.

### Reusable conversion mapping

Most custom representations do not need to interact with the reader or writer directly. A generic adapter, provisionally `converted( representation, converter )`, invokes an existing representation mapping around a user-supplied conversion:

```text
write: T -> Converter.to_representation(T) -> R -> RepresentationMapping.write
parse: RepresentationMapping.parse(R) -> R -> Converter.from_representation(R) -> T
```

The converter declares the intermediate type `R` (or an unambiguous way to derive it for a particular `T`). It supplies the appropriate conversion functions for the directions being used. Conversion failures on untrusted input are recoverable errors with JSON context. The adapter delegates its kind and structural operations to its representation mapping, and validates type and direction compatibility at compile time.

| Domain type           | Representation type      | Child value mapping       |
|-----------------------|--------------------------|---------------------------|
| Money                 | Int64                    | signed                    |
| UUID                  | String                   | string                    |
| Duration              | Float64                  | real                      |
| Colour                | UInt8[3]                 | array( unsigned )         |
| Geographic coordinate | a pair/record of doubles | tuple or object           |
| BigInt                | checked number lexeme    | number/raw-number mapping |

The first examples can be implemented entirely in application code. The BigInt case benefits from the scoped lexical interface below rather than allocating a temporary String just to parse a number.

For example, a third-party library could define a UUID converter and name a composed mapping:

```basic
' Proposed syntax; names of converter operations are illustrative.
class UuidConverter
    alias Representation = String

    function to_representation( readonly value as UUID ) as String
        return value.to_string( )
    endfunction

    function from_representation( text as String ) as UUID
        return UUID.parse( text )
    endfunction
endclass

const uuid_text = std.json.converted( std.json.string, UuidConverter( ) )
const uuid_list = std.json.array( uuid_text )
```

The UUID parser validates the domain value and throws a recoverable error if invalid. It does not parse JSON escaping itself. The same `uuid_text` can be nested in `nullable`, a map value, an object, an array or a variant. A converter can use an object or array representation as readily as a primitive, with ordinary owning intermediate values; the low-level mapping protocol remains available to avoid unnecessary intermediary construction or copying.

Conversion mappings and ordinary mapping classes should not require a `Mapping( of T )` customization just to be used explicitly for a particular representation. A type's single-value customization can resolve to the same adapter automatically.

### A type that is a single value

A class can be made to look like a plain value in JSON, such as a `UserId` written as `7` and not `{"number":7}`.  `@std.json.as_value` says so, on the class or on its block, and exactly one member, member line or public function is then written, without a key or braces. It is a property of the type, so it is not an annotation of the function:

```basic
@std.json.as_value
class UserId
	var number = 0
endclass

@std.json.as_value
customize std.json.Mapping( of Money )
	function cents( readonly money as Money ) as Int64
		return money.cents( )
	endfunction

	function construct( cents as Int64 ) as Money
		return Money( cents )
	endfunction
endcustomize
```

The result type picks the child mapping: signed integers use `signed`, unsigned `unsigned`, floats `real`, `String` `string`. Another can be named on the member or function, such as `@std.json.unsigned` for an `Int64` that is never negative. A compatible explicit composed mapping can also describe an array or object representation. The options of the child mapping still apply. Ordinary owning representation values use the same conversion mechanism as the reusable adapter; the scoped lexical overload below is the lower-level alternative.

To use this for one member only, make it an alternative, `as CentsOnly`, and select it with `@std.json.use( of CentsOnly )( )`.

The parameter type of `construct` says what the class is given, and so who validates:

| `construct` takes             | The class is given                           | Who validates                             |
|-------------------------------|----------------------------------------------|-------------------------------------------|
| `Int64`, `Float64`, `Boolean` | a parsed value                               | the library                               |
| `String`                      | decoded text                                 | the library                               |
| `std.Char8View`               | validated lexical text as it is in the input | library for JSON syntax; class for domain |

```basic
@std.json.as_value
customize std.json.Mapping( of std.BigInt )    ' proposed; std.json_bigint does this with a value mapping
	@std.json.number( )
	function text( readonly value as std.BigInt ) as String
		return value as String
	endfunction

	function construct( readonly text as std.Char8View ) as std.BigInt
		var result as std.BigInt
		var r = std.numeric.from_chars( text, result )
		if r.count <> text.size( ) then
			' throw: the whole number must be used, so 1.5 and 1e9 are refused
		endif
		return result
	endfunction
endcustomize
```

* With `number`, the view is the text of the number. With `string`, it is what is between the quotes, with escapes left in. With `raw`, it is any whole value
* The view points into the input and cannot be kept, so a class that wants the text copies it
* With the default checked reader, the library validates JSON grammar (including number grammar, escape syntax and required Unicode checks) before lending a raw lexeme. The class validates its additional domain constraints, such as refusing fractional syntax for an integer. This is so because the value is one that is parsed. A custom converter cannot silently widen the checked JSON grammar.
* When writing, the library checks a number's text, as a mistake there breaks the whole document
* `from_chars` from a `std.Char8View` into a `std.BigInt` works today. The input is bytes, and `std.Char8View( bytes )` views them as text without copying. It does not promise that they are valid UTF-8, so the reader checks them first

## Annotations

An annotation is a value, so one with no arguments is a `const` in `std.json`, and one that names a type is a generic class with `( )` after it, as `@std.json.use( of ShortFoo )( )`. Both work in the language today.

They go on a class's members, on a `customize` block's lines and functions, or on the class or block as a whole. A library cannot put annotations on the point.

### Agreed

| Annotation                         | On                     | Meaning                                                                         |
|------------------------------------|------------------------|---------------------------------------------------------------------------------|
| `@std.json.name( "key" )`          | member, block function | the JSON key                                                                    |
| `@std.json.ignored`                | member                 | neither written nor read; an explicit default can supply its construction value |
| `@std.json.default_value( value )` | member                 | construction value for an absent key or an excluded member                      |
| `@std.json.reflect`                | class                  | opts in a class with private members; public ones are used                      |
| `@std.json.reflect_all`            | class                  | opts in, and private members are included                                       |
| `@std.json.strict`                 | class, block           | an unknown key fails, instead of being skipped                                  |

### Value mappings, proposed

A member's mapping comes from its type, so none of these is needed to map it. One is written to set options, or to map the value another way.

| Annotation                    | JSON                           | For                                                                | Options                               |
|-------------------------------|--------------------------------|--------------------------------------------------------------------|---------------------------------------|
| `number( ... )`               | number                         | integers and floats; the type picks `signed`, `unsigned` or `real` | `quoted`, `non_finite`, `format`      |
| `signed`, `unsigned`, `real`  | number                         | naming the parser                                                  | as `number`                           |
| `boolean( ... )`              | `true`, `false`                | `Boolean`                                                          | `quoted`                              |
| `string( ... )`               | string                         | `String`                                                           | `high_bytes`, `empty_is_null`         |
| `raw`                         | any                            | JSON text as it is, without materializing it                       |                                       |
| `date( ... )`                 | string                         | a date or time.  Built without the format                          | the format                            |
| `object( ... )`               | object                         | classes                                                            | `strict`                              |
| `array( )`                    | array                          | arrays                                                             |                                       |
| `map( ... )`                  | object, or an array of objects | `std.HashMap`                                                      | the key and value names, for an array |
| `tuple`                       | array                          | a class, with its members in order                                 |                                       |
| `by_kind`                     | any                            | a variant, chosen by the value's kind                              |                                       |
| `tagged( "type" )`            | object                         | a variant, chosen by a tag beside the payload                      | tag/payload names                     |
| intrusive tag (spelling open) | object                         | a variant, chosen by a tag inside the payload                      | tag name                              |

All are in `std.json`.  `default` and `as` are keywords, so the name is `default_value`.  `class` and `variant` are keywords, so the names are `object`, `by_kind` and `tagged`. Names are case sensitive, so `number`, `string` and `boolean` do not hide the built-in types.

Options are values of different `enum`s, so an annotation takes them in any order and each mapping takes only its own. This works today with a pack. In the [mapping's type](#options-of-a-mapping) they are positional:

```basic
@std.json.number( std.json.Quoted.always, std.json.non_finite.both ) var ratio = 0.0
```

| Option       | Values                                                                |
|--------------|-----------------------------------------------------------------------|
| `Quoted`     | `never`, `always`                                                     |
| `non_finite` | `refuse`, `nan`, `infinity`, `both`; requires a representation policy |
| `format`     | `automatic`, `scientific`, `decimal`                                  |
| `high_bytes` | `allow`, `escape`                                                     |

### Explicit nested composition

Retain the convenient inferred annotations. For example, `number( std.json.Quoted.always )` on `Int64[]` quotes each element. These are shorthand for transforming the inferred mapping. A scalar value annotation may descend through the unique compatible value-child path of inferred containers (array elements, nullable contained values and map values), but never implicitly into arbitrary object members, variant alternatives or map keys. A container-level option applies to its selected container. If more than one target is plausible, resolution is a compile error; use explicit composition instead. An annotation that cannot apply is also a compile error.

A mapping object used as an annotation selects that exact mapping, distinct from the existing `use( of Name )( )` for named alternatives. A library knows a mapping annotation by its functions:

```basic
const nullable_integers = std.json.array( std.json.nullable( std.json.signed ) )
const optional_integer_array = std.json.nullable( std.json.array( std.json.signed ) )

class Example
    @nullable_integers
    var elements as Optional( of Int64 )[]

    @optional_integer_array
    var optional_values as Optional( of Int64[] )
endclass
```

The first value is an array containing numbers or nulls. The second is either a whole array or null (or absent under the object's nullable omission policy). Explicit mapping selection is exact at that node: it does not implicitly unwrap containers. Mapping objects can be named with a `const`, reused and composed with third-party types. Options are [values of the mapping object](#options-of-a-mapping); the shorthand annotations and the mapping objects must resolve to the same effective representation.

A class or customization block may also select an explicit value mapping for its whole type; this provides an automatic default or named alternative for a third-party mapping without adding a redundant converter. When used this way, the explicit mapping implements reading/writing of the target type directly, so incompatible member lines, separate object construction or other competing representation declarations are compile errors. A named alternative can therefore select a composed representation while remaining selectable with the existing `use` annotation.

Member annotations (`name`, defaults, omission, aliases, etc.) continue to describe the member, not the representation type. Explicit whole-value selection and a named alternative on the same member are conflicting representation choices; reject them unless a future syntax explicitly composes them. Other value annotations may be combined only when they unambiguously modify a supported component; never silently discard an annotation.

The default writer emits valid JSON. Bare NaN and Infinity are not JSON numbers; enabling non-finite values must select a defined representation (for example quoted strings). A nonstandard literal is a separate explicit extension. For `raw`, validate a single complete JSON value before emitting it, or accept a dedicated validated raw-value type. Arbitrary unvalidated String content must not produce invalid JSON.

### Member annotations, proposed

| Annotation              | On                   | Meaning                                                     |
|-------------------------|----------------------|-------------------------------------------------------------|
| `use( of Name )( )`     | member               | the alternative mapping `Name`                              |
| a mapping object        | member, class, block | that exact value mapping, not a named alternative           |
| `enum_string`           | enum, member         | the enumerator's name, not its number                       |
| `enum_string_or_number` | enum, member         | writes the name; reads either                               |
| `name( "key" )`         | enumerator           | the text for it                                             |
| `write_null`            | member               | an empty nullable member is written as `null`, not left out |
| `path( "a.b" )`         | member               | the value is in a nested object that has no class           |

A date or another text form can be expressed as a [single value](#a-type-that-is-a-single-value), chosen for a member with `use`, or as a reusable conversion mapping object. The common case does not require a separate converter class or annotation.

A library reads an annotation that names a type through a generic function:

```basic
alias A = std.refl.typeof( a )                    ' a is from std.refl.annotations( m )
when std.refl.is_instantiation_of( A, std.json.use ) then
	write_with( A, value )                        ' which uses A.Name
endwhen
```

### Alternative mappings

A block without a name is the type's default.  `as` names an alternative, which is used only where it is asked for:

```basic
customize std.json.Mapping( of Foo ) as ShortFoo
    @std.json.name( "w" ) member x
    ' If Foo needs further arguments, supply defaults or a construct here.
endcustomize

var text = std.json.to_json( foo, ShortFoo )
var back = std.json.from_json( Foo, text, ShortFoo )     ' still a Foo

class Box
	@std.json.use( of ShortFoo )( ) var contents as Foo
endclass
```

* At the call, it applies to every `Foo` at any depth
* On a member, it applies to that member, including the elements of an array under the applicable composition rules, and wins over the call
* An alternative starts from the class and its annotations, not from the default block
* Naming an alternative for a type that cannot appear in the value is a compile error
* A call names one alternative. For several types, an alternative for the outer type names the others on its members
* Resolution: a member's explicit alternative wins over an applicable call alternative; otherwise use the default customization, then the inferred annotated mapping. A named alternative starts from the class, not the default customization.
* Conflicting visible defaults or ambiguous customization selections must be compile-time errors, not import-order-dependent changes to wire format.

Preserve these existing `std.json.use` semantics: `use( of Name )( )` selects a named customization, not an arbitrary value mapping. On an inferred container it applies to the compatible contained type under the existing composition rules; ambiguous placement requires explicit composition. At the call, a named alternative remains a type-wide resolution policy for every occurrence of that type at any depth, unless a member explicitly overrides it. This is different from selecting a value mapping at one node. Named alternatives start from the class and its annotations as in V2, not from the default customization.

### Explicit mappings at the call

Built. Value mappings, number options and the enum annotations follow the value, or the source: `std.json.to_json( scores, std.json.map, std.json.quoted )`. They follow the rules of a member's annotations, so a mapping with `takes( T )` goes down through nullables, arrays and maps. A type in that place is still a named alternative, which is a type-wide choice. A call cannot yet have both.

### Container capabilities

Array and map mappings should be generic over compatible containers, not tied to the implementation of the built-in dynamic array or `HashMap`. Writing requires scoped iteration over values; reading requires a suitable builder or incremental construction operation, with move-only element support. An associative mapping also specifies key conversion. For object representations a key mapping must produce/consume JSON member names (decoded strings); arbitrary JSON-valued keys require a representation such as an array of key/value objects.

Initially implement built-in arrays and `HashMap`. Design the algorithms so that additional containers can provide the required capabilities without implementing JSON syntax or changing the core parser (e.g. a fixed-capacity vector, set, or custom hash table). Whether general non-JSON sequence/associative customization points are justified, and their exact shape, remains future standard-library design. Do not require them before the initial implementations.

## Writing

```basic
var text = std.json.to_json( value )
std.json.write( out, value )                          ' any sink

var w = std.json.PrettyWriter( of String )( "" )      ' indented
w.write_value( value )
```

### Sinks

A sink is where bytes go. It is a customization point in `std`, so that formatting and other formats can use it too. It always takes bytes, as JSON between programs is UTF-8. It takes them as a `View`, so a run of a string between two escapes is passed without copying, and the sink cannot keep it:

```basic
namespace std
	customizable class Sink( of T )
		function write( out as T mutable, readonly bytes as View( of Byte[] ) )
			out.write( bytes )
		endfunction

		function reserve( out as T mutable, count as Int64 )     ' a hint
		endfunction

		' The same bytes, promised to be valid UTF-8, so nothing checks them again
		unsafe function write_utf8( out as T mutable, readonly bytes as View( of Byte[] ), _ as std.optimization.PromiseValidData )
			write( out, bytes )
		endfunction
	endclass
endnamespace
```

* Writing streams: the value classes pass pieces to the sink as they make them, and does not build the whole document first. This is part of the main plan, unlike [streaming input](#streaming)
* Your own type needs only `write( bytes )`. A type you do not own takes a `customize` block
* The library has blocks for `String`, `std.io.File`, standard output and `Byte[]`
* A fixed buffer has to remember its position, so it is a small class with a `MutableView( of Byte[] )` and a count
* A sink that fails or is full throws; a successful write consumes or copies the entire supplied range, handling short writes internally
* Buffer small writes where useful (e.g. a reusable buffered sink for a file or socket). Do not force an extra buffering copy on in-memory sinks.

A `String` must hold valid UTF-8.  `to_json` collects bytes and makes the `String` at the end with the `promise_valid_data` constructor, as the writing side only produces valid UTF-8. Writing into a `String` that already exists has to check, as anyone can call that sink with any bytes. A UTF-8 sequence may be split across general byte-sink writes: either require complete UTF-8 chunks for that particular String sink or maintain incremental validation state. Collecting a byte buffer and making a String once at the end is the preferred `to_json` path.

### Writing by hand

The [value classes](#value-classes) and [`std.json.Writer`](#the-writer-and-reader) are what stand between the library and the sink; there is no separate writer with a method for every Basically type. A custom converter supplies representations, and a custom value mapping uses the writer's operations or delegates to another mapping. Neither needs direct access to the sink. All checked conversions to bytes are the library's work, and ordinary extension mappings need no `unsafe`.  `text as Byte[]` and `text.code_units( )` are not used, as storing what they give copies the text:

| Value                          | How it becomes bytes                                               |
|--------------------------------|--------------------------------------------------------------------|
| `String`, keys                 | `text.read` and `std.as_bytes`, then escaping                      |
| integers and floats            | `std.numeric.to_chars` into a small `Byte[]`                       |
| `Boolean`, `null`, punctuation | fixed bytes                                                        |
| raw JSON                       | validate one complete JSON value, then write its bytes as they are |

### A type that has bytes of its own

A type with `operator as Byte[]` can be written through it, when its mapping asks with `@std.json.string( )`. It is never picked up without asking, as adding the operator for another purpose would silently change the JSON. The bytes are the content of a JSON string: the `string` class escapes them and checks that they are UTF-8. Only the type's own code is used, so nothing reads the object's memory

Reading it back needs the other direction, such as a constructor taking `Byte[]`. Without one, the type can be written but parsing it is a compile error

## Reading

### Sources

A source is where bytes come from. The parser only ever scans a `View( of Byte[] )`. A source lends its bytes to a function, so that it can hold them open for as long as they are read. Input that arrives in pieces is [future work](#streaming):

```basic
namespace std
	' all of the input is in memory
	customizable class Source( of T )
		function read( of F )( readonly from as T, work as F ) where std.is_callable( F, View( of Byte[] ) )
			return from.read( work )          ' work is given a View( of Byte[] )
		endfunction
	endclass
endnamespace
```

* `read` returns what `work` returns, so a parsed value comes straight out, and its type needs no default constructor
* On a successful read, the source calls `work` exactly once with a coherent view of its input. The view cannot escape. A callback may throw and may return a move-only owning result.
* The `where` says that `work` takes a view of bytes. Every block has it too, without writing it. A `work` that does not is an error at the call
* A point's `where` is about the interface, never about how a default does it.  `where std.refl.has_member( T, "read" )` would also apply to a block that replaces `read`, and reject it
* Your own type needs only `read( work )`. A type you do not own takes a `customize` block
* The library has `Source` blocks for `String`, `Byte[]` and `std.io.MappedFile`

The block for `String` lends the text without copying it:

```basic
customize std.Source( of String )
	function read( of F )( readonly from as String, work as F )
		return from.read( function( units ) work( std.as_bytes( units ) ) )
	endfunction
endcustomize
```

Over 20,000 reads of a 1 MB `String`, `read` took 0.005 s, and `var bytes = text as Byte[]` or `text.code_units( )` took 0.65 s, as each copies

### Predicates for calls

For `where`, two predicates in `std`, as C++ has `is_invocable` and `is_invocable_r`:

| Predicate                             | True when                                  |
|---------------------------------------|--------------------------------------------|
| `std.is_callable( F, Args... )`       | an `F` can be called with values of `Args` |
| `std.is_callable_as( R, F, Args... )` | and the result is an `R`, or widens to one |

They can be written in Basically now, for a fixed number of arguments:

```basic
function is_callable( F as Type const, A as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( F )( std.refl.value( A ) ) )
endfunction

function sink( R as Type const, value as R )
endfunction

function is_callable_as( R as Type const, F as Type const, A as Type const ) as Boolean
	return std.refl.is_valid( sink( R, std.refl.value( F )( std.refl.value( A ) ) ) )
endfunction
```

When one is false, the error names the predicate and says why, such as that the argument needs a `String`. An error anywhere in the body of a lambda also makes it false

Any number of arguments needs a pack of types, `...Args as Type const`, which is not supported. Its error today asks for what was written

### Scanning with SIMD

This is safe in the language today. A `UInt8` vector loads from a view of bytes, each load is range checked, and `std.simd.load_partial` handles the end, so the input needs no padding:

```basic
var i = from
while i + 16 <= input.size( )
	var bits = simd.bits( V( input, i ) = quote )
	if bits <> 0 then
		return i + std.math.count_trailing_zeros( bits )
	endif
	i = i + 16
wend
var bits = simd.bits( simd.load_partial( V, input, i, input.size( ) - i ) = quote )
```

A `Reader` can hold the view in a member. The compiler stops it being returned, and stops the array under it being changed. A vector cannot be a `const` yet, so `quote` is a `readonly var`. A vector loads from `Char8[]` too, so the text of a `String` can be scanned without copying today. Bytes are read into a buffer and vectors load from that: a load is one instruction, not a second pass. Whether the range checks are cheap enough is to be measured

### Demand-driven object parsing

Object parsing is driven by the arguments required by `Mapping( of T ).construct`, in the mapping's construction order. It does not first find all members, build a DOM, or parse independently typed values into heterogeneous slots.

The effective mapping determines the number of input members at compile time. Each object parser has a fixed array of locations (one per distinct mapped input member), a forward discovery cursor, and any small presence/state information needed by its policies. Construction-only defaults and output-only values need no slot. The actual storage representation can be just a start byte offset with an unseen sentinel such as -1; an end offset is optional if it makes parsing or bounding a particular value cheaper. Locations are ordinary values, not pointers or borrowed views. They are meaningful only within the input and enclosing reader/object that produced them.

For a mapping that expects a, b, c, d, consider:

```json
{"c":3,"b":2,"a":1,"d":4}
```

| Constructor argument requested | What the reader does                                                                                         |
|--------------------------------|--------------------------------------------------------------------------------------------------------------|
| a                              | Scan forward, locate c and b, note their positions and structurally skip their values, then parse a directly |
| b                              | Parse at its recorded location using a separate/local parse cursor                                           |
| c                              | Parse at its recorded location using a separate/local parse cursor                                           |
| d                              | Resume scanning at the forward discovery cursor, then parse d directly                                       |

The skipped values are not materialized. If the JSON is in construction order, each desired value is parsed immediately at the forward cursor; that value does not need a separate skip pass. A lookup that hits a previously recorded location must not reset or advance the forward discovery cursor. Reading a located member does not make its occurrence unseen again; duplicate policy still applies.

Pseudocode (library operations, not final Basically syntax):

```text
read_object(mapping, input):
    state = open_object(input, mapping.input_member_count)
    return construct_after_finish(
        state,
        expand in order: read_argument(state, mapping.argument)
    )

read_argument(state, argument):
    if construction-only default:
        return default_value
    if location already known:
        return typed_parse_at(input, location)
    while not at end of object:
        read and decode key
        resolve key to mapped member index, if any
        check unknown/duplicate policies
        if this is the requested member:
            record occurrence
            parse value directly, advance discovery cursor
            return value
        else:
            record location if another mapped member
            structurally skip value, advance discovery cursor
    return explicit default, empty Nullable, or throw missing-member

construct_after_finish(state, ...args):
    finish scanning/checking the enclosing object
    return mapping.construct(move ...args)
```

The per-object location table is derived from distinct input member descriptors, not from the number of output descriptors or construction arguments. If later features allow several arguments to refer to one input value, they need an explicit ownership-safe strategy rather than independently moving the same value. Constructor arguments are evaluated in mapping order. The pack expansion must preserve that sequencing. The final discovery scan checks any remaining members and consumes the closing delimiter, even if every requested argument was found early. Prefer completing that check before calling a constructor with observable side effects; the precise lowering (e.g. a helper with already evaluated arguments and a finalization step before forwarding them) must preserve ownership and lifetime rules without requiring default construction. For a checked whole-document parse, trailing non-whitespace input outside the root value is also an error; a separate prefix-parse operation may return its end offset.

The forward scan checks keys, separators, matching delimiters, bounds and structural state. What is inside a value that is skipped follows [what reading checks](#what-reading-checks).

Member dispatch is generated from the effective mapping, including names and any aliases. Try the expected member first when input order matches mapping order. For other keys, choose comparisons, length/character discrimination, a table or hash based on the compile-time key set. Always establish decoded key equality, including escaped member names; a hash alone is not sufficient.

With N mapped input members, this uses O(N) object-specific temporary location storage independent of the size of their values; at eight bytes per start offset, four members need 32 bytes of location storage. Nested readers need their own state. Only out-of-order values require deferred access, aside from necessary validation and skipping; the exact number of scans through nested data depends on the scanner and mapping. Benchmark ordered, reversed, random order, large skipped values and deeply nested structures.

### SIMD structural indexing

The structure follows JSON Link's `from_json_simd`, with Basically's own parts. Built 2027-01-01. Work on speed goes here.

**Use.** `std.json.from_json` reads with it, in all its forms. `std.json.Reader`, which looks at each byte, is still there for reading by hand, and the tests compare the two.

**The parts.**

* `std.json.SimdReader`, in `lib/std/json/simd_reader.bas`, has the same functions as `std.json.Reader`, so the mappings work with either
* It moves from entry to entry of the index. The grammar is checked on the entries, so space is never looked at, and a value ends where the entry after it says
* The expected member is matched as `"name"` and `:` straight from two entries: the colon says how long the name is, and the name is compared by words. Nothing is searched for. Anything else goes to `read_key`
* It holds a `Reader`, which converts a string, number or literal once reading is at it
* `std.json.__TokenIndex`, in `lib/std/json/index.bas`, is the index

**The window.**

* A fixed `UInt32[const 1088]` inside the reader, so nothing is allocated and the size does not depend on the text
* Filled 64 bytes at a time, and only between values: `ensure` is called by `has_element`, `has_member` and each step of a skip, so reading an entry never checks for a refill. Where the text ends, sentinel entries give its size
* When it is refilled, the last 256 entries that were read are kept, so that going back a short way costs nothing
* An entry is the offset of a `{}[],:`, of the quote that opens a string, or of the first byte of a number or literal
* Going back past the window starts the index again at that place. **It may only start at a token**, never inside a string. Starting inside a string was a bug found by `tests/programs/std/json/json_simd_read.bas`

**Trailing commas** are accepted where the rest of an object is skipped, once every member of the class has been read, and `@std.json.strict` refuses them. Possibly later: an option that refuses them without also refusing unknown keys. Not built

**Skipping** counts brackets to the matching close, as [what reading checks](#what-reading-checks) says, so it keeps no stack and has no depth limit. UTF-8 is checked in the strings that are read, not in skipped ones.

**Choosing by CPU**, later: `std.target.has( "avx2" )` inside a function already chooses when compiling, as `find` does, so the scanner needs nothing new for it.

**Measured**, best times on a busy machine, so take differences under 10% as noise:

|              | byte `Reader` | `SimdReader` |
|--------------|---------------|--------------|
| twitter.json | 990 us        | 935 us       |
| canada.json  | 2800 us       | 2950 us      |

**Using where the index says things end.**

* A fixed array of a few numbers, such as `Float64[const 2]`, is checked to be `[`, numbers, commas and `]` from its entries before anything is converted, and then needs no `has_element`. It took canada.json from about 3490 to 3030 us
* An `Int64` or `UInt64` of up to 16 digits with the next entry right after it is converted from the 16 bytes that end there, as JSON Link's `try_whole_integer` does. 100,000 integers went from 1.74 to 1.32 ms
* The float parser converts the digits left over after its groups of 8 in one step, masking off what is not a digit. A small gain on canada.json, 2 to 4%. It is in the prelude, so every float parse has it

**Also learned.**

* Twitter gains from matching names on the entries. Canada has little space, so the index is work `from_json` does not do: finding its tokens took 447 us in a prototype
* `match_key` comparing names by words made the byte reader about 7% and the index reader about 5% quicker on twitter
* `std.optimization.likely` and `unlikely` on the comma, bracket and quote tests made no measurable difference
* Knowing where a string ends does not save its scan, as it is still looked at for escapes and control characters, and that finds the quote
* `flatten_bits_dense` was no quicker than `flatten_bits`. Window sizes of 256, 1024 and 4096 entries were measured early on, and 1024 was best

**To try, in order**, measuring after each:

1. The same bounded conversion for the smaller integer types, and for fixed arrays to use it
2. A `keep` for the entries of a class that will be gone back to, as JSON Link has, if a profile shows classes indexing again
3. Step over an expected member whose value is one entry, without returning to the mapping in between
4. Measure the window sizes again

### Visiting the elements of an array

An array can be processed one element at a time, without making the whole array. Each element is parsed, given to `work` and then destroyed, so the memory used is what one element needs. Sums, counts, searching and filtering cost no array:

```basic
var total = 0
std.json.each( Order, text, function( order )
	total = total + order.price
endfunction )
```

* The names and signatures are proposed
* `each( T, source, work )` takes a JSON array at the top. An array further in is reached by its path or a `ValueLocation`, such as `each( Order, source, work, "result.orders" )`
* `work` is given each element in order, and can move it or keep it, as it owns it
* If `work` returns a `Boolean`, `false` stops early. What follows is then not parsed or checked
* Elements use the type's resolved mapping, a named alternative, or an explicit value mapping, as `from_json` does
* An error in an element is found when it is reached, after `work` has been given the ones before it
* The same walk gives the members of an object, as a key and a value, for maps and aggregates over them
* This is for input in memory. With [streaming](#streaming), `work` and its signature stay the same, and only one element needs to be in the buffer

### Ranges over arrays

Built as `std.json.Elements`, which `foreach` loops over through [`std.Iterable`](language.md#foreach-through-stditerable). See the [user guide](json.md#one-element-at-a-time). `std.json.each` is not planned, as `foreach` covers its use.

### JSON document view

The view is an interface to the same reader operations used to locate, skip and parse values, not a separate DOM parser. A caller can inspect a value's kind, walk object members or array elements, locate a member or element, and parse a located value as a requested type. No values need to be materialized merely to navigate.

The owning source, or a scoped Reader that borrows it, interprets offsets. A navigation operation can return an offset-only `ValueLocation` (optionally a start/end range), which does not hold the document the way a returned view would. Locations must not be used with a different document or after the associated input changes; the API must enforce or explicitly validate that association. A reader can provide callback-based scoped access to raw ranges if needed. An owning document may own a byte buffer and expose the same operations using scoped reads, without keeping self-referential views in movable storage.

```text
source.read(work):
    reader = reader over borrowed input
    loc = reader.find_member("params")
    value = reader.parse_at(RequestParameters, loc)
    return value
```

Expose navigation incrementally as primitive readers and skip operations are implemented, including selective parsing and raw value extraction. Located values use the same resolution and execution path as root parsing, with optional explicit value mapping selection. A separate owning, materialized `json.Value` variant (null, boolean, number, string, array, object) remains useful for editing arbitrary documents and JSON-RPC/LSP, but is optional and should use these same readers/writers. Its number representation should distinguish exact integer/decimal data from intentionally rounded floating-point values; the exact DOM representation is open.

## Views of bytes

`std.as_bytes( value )` is built. It gives a read-only `View( of Byte[] )` of a number, `Boolean`, `Char8`, `Byte` or `CodePoint`, of an array or view of those, of a `String` or of a `std.Char8View`, without copying. Classes are not included, so nothing reads an object's memory.  `std.Char8View( bytes )` goes the other way

**Undecided:** whether a class can say what its bytes are, through a point such as `std.AsBytes( of T )`. A function can now return a view of its parameter, so the point's function could give the bytes back directly. A class that builds them when asked would use `std.Source` and its callback instead.  `std.json` does not need the point to write or read

Padding and unused bytes can leak previous memory, and private storage and addresses can expose how a class works, which is why classes have no default. Byte order and layout of numbers depend on the target, so this is not a portable format. JSON always writes numbers as digits with `std.numeric.to_chars`. Converting bytes back into text requires UTF-8 validation

## Variants and sum types

Support these declarative representations (spelling is proposed):

| Representation                         | Shape and selection                                                                                                                                 |
|----------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------|
| By kind                                | The next JSON value's kind selects the alternative. At most one alternative for each supported kind (string, number, Boolean, object, array, null). |
| Tagged (tag beside value)              | A discriminator member outside the payload selects the alternative; configurable tag/payload names and tag-value mapping.                           |
| Intrusively tagged (tag inside object) | A discriminator within the payload object selects the alternative.                                                                                  |

`by_kind` uses the *effective JSON representation*, not just the Basically payload type. Reject ambiguous alternatives at compile time: e.g. two different integers both represented as numbers, or a single value type and `String` both represented as strings. Null and payload-free alternatives need an explicit, unambiguous representation.

For a tag and payload, select the variant from the tag and parse the selected payload mapping. Each alternative may use any compatible built-in or third-party value mapping, not only the default of its Basically type. An intrusive mapping must have an object representation and a strategy that incorporates the discriminator without double-emitting it or treating it as an unexpected unknown member. For an intrusive tag, use the common location/scan operations to locate the tag even if it appears late, then select the alternative and parse the object; optimize the early-tag case without assuming order. Do not require a DOM. Validate discriminator values, missing tags, conflicting mappings and unknown alternatives. Finalize annotation names and tag mapping/encoding in step 8.

## Error and validation model

Malformed input and data outside the mapping's domain are recoverable typed errors, not programmer contract violations. Include a byte offset and machine-readable reason; expected/actual kind, offending member name and path are useful optional detail. Derive line and column when needed rather than counting them on the hot path. Define whether errors from a class's own functions are propagated or wrapped with context.

* Verify JSON number grammar independently of numeric conversion; report overflow, out-of-range values and non-finite values according to the configured representation.
* Validate UTF-8 and decode escapes, including surrogate pairs. Reject unpaired surrogates when decoding to Basically's Unicode String, including member names. What is skipped follows [what reading checks](#what-reading-checks).
* For class members the first occurrence of a key is used, and later ones are passed over, checked as any skipped value is. A `std.HashMap` takes the last, as assigning does, which needs no second lookup. There is no policy to choose. A document whose duplicates matter is read into an array of pairs with `std.json.map`
* Enforce depth/resource limits, bounds and end-of-input; unknown keys are skipped unless strict mapping rejects them. A checked reader never reads outside an input view.
* Raise mapping errors for missing required members and incompatible token kinds; absent defaults and nullable values follow the mapping. A custom construct must validate data before invoking a class contract that would terminate on invalid input.

Possible categories: unexpected end/token, invalid number, numeric overflow, invalid UTF-8/escape, missing/unknown member, invalid variant/discriminator, invalid domain value, nesting/size limit. Exact error types and diagnostic path representation remain open.

## Types

| Basically                                | JSON                                                                                            |
|------------------------------------------|-------------------------------------------------------------------------------------------------|
| `Boolean`                                | `true`, `false`                                                                                 |
| integers and floats                      | number, read with `std.numeric.from_chars`                                                      |
| `String`                                 | string                                                                                          |
| arrays                                   | array                                                                                           |
| any type with a `Nullable` customization | the contained value, or `null` or absent (in an object)                                         |
| `std.HashMap( of String, V )`            | object                                                                                          |
| class                                    | object                                                                                          |
| enum                                     | number, or string with `enum_string`. A value that is none of its enumerators is a `ParseError` |
| variant                                  | by kind, tagged or intrusively tagged, according to mapping                                     |

## Configuration

To be designed:

* Comments in the input and other explicitly nonstandard extensions
* Pretty printing
* Checked numeric ranges (default), large integers as strings and explicit non-finite representation
* Strict unknown-key checks, selected validation strength, and maximum depth/resource limits
* Optional diagnostics and prefix parsing
* Naming aliases, required nullable members, omission of defaults
* Sink buffering and array reservation hints

Compile-time policy where specialization is useful; avoid multiplying code size unnecessarily for unrelated policies. Runtime policy where appropriate. Defaults must be safe and produce/accept the documented representation.

## Standard library changes

These changes outside `std.json` can also be reused by other libraries.

Built: `std.Sink`, `std.Source`, `std.Nullable` and their blocks, in `import std.sink`, `std.source` and `std.nullable`; `std.is_callable` and `std.is_callable_as`; `String.read` and `MappedFile.read` giving what `work` gives; `std.as_bytes`; and `std.Char8View` from bytes.  `std.File` and standard output write a view, so they need no `Sink` block

Not built, and not needed by `std.json`: the [byte representation point](#views-of-bytes)

## What is missing from the language

### Enum and Boolean generic parameters

A general language task, which `std.json` does not need, as [its options are values](#options-of-a-mapping). Number parameters, `( of N as Int64 const )`, are what it extends.

```basic
class C( of Q as Quoted const = Quoted.never, Upper as Boolean const = false )
```

* The types of value parameters are `Int64`, `Boolean` and any `enum`
* An argument is a literal, an enumerator or a `const`. Equal values give the same type
* A parameter can have a default. Those with defaults come last
* A class whose parameters all have defaults can be named without `( of ... )`
* `customize` blocks can pick an exact value, as they can for numbers, and generic blocks can take the parameter
* Error messages name the values, such as `C( of Quoted.always, false )`
* Types as defaults and named arguments are not part of this

With number parameters, these work today: a `const` as an argument, a `customize` block for an exact value, and a value read from an annotation into a `const` and passed as an argument.

### Others

* [Objects that hold views](returned-views-plan.md#objects-that-hold-views), for returning `std.json.Elements` and for any view type of the library's own
* `foreach` over a class with `has_more` and `pull`, for [ranges](#ranges-over-arrays)
* A pack of types, for std.is_callable and std.is_callable_as to take any number of arguments (fixed arities suffice initially)

## Implementation plan

What of each step is built is in [status and remaining work](#status-and-remaining-work).

Each step ends with something that works and has tests: programs in tests/programs/std/json, with error_ ones for what must not compile. std.json is in lib/std/json. Keep the low-level reader usable before generic construction is complete.

### 1. Customization points

Built. See [customization points](compile-time-and-generics.md#customization-points).

### 2. Mapping protocol, bytes, sinks and value classes

* Define the minimal public value-mapping protocol, effective configuration and each mapping's one kind, directional support and shared safe execution operations. Design compile-time resolution and composition before adding a long list of built-in mappings.
* std.Sink and its blocks for String, std.io.File, stdout and Byte[]
* `Kind`, `std.json.Writer` and its one value check, and the writing side of `boolean`, `signed`, `unsigned`, `real`, `string`, `nullable` and `array`: commas, escaping, numbers with `std.numeric.to_chars`
* Test sink failures, UTF-8 boundaries, checked raw values, and small-write buffering where needed.

Done when JSON can be written by hand to every library sink. Demonstrate the writing side of an external mapping (not just a converter) nested in a standard array/nullable mapping, without modifying std.json.

Writing has two layers.  `std.json.Output( of Out )` writes text, escaped strings and numbers to a sink and keeps no state; mappings, including generated class writing, write to it and add their own punctuation, so a class costs no checks per member.  `std.json.Writer( of Out )` is for writing by hand: it adds commas and checks nesting, and hands values to mappings. A mapping of your own is trusted to write one value

The style of the text is a type with constants `newline`, `indent`, `indent_size` and `space`, so one path writes every style, a program can define its own, and empty constants cost nothing: `std.json.Output` and `Writer` are minified, and `PrettyOutput` and `PrettyWriter` are indented, being aliases of `BasicOutput( of Out, Style )` and `BasicWriter`. A mapping calls `open`, `separate` and `close` around arrays, and `first_member`, `member` and `close` around objects, so minified output costs nothing for the styles.  `first_member` and `member` are given `{"name":` and `,"name":`, built when compiling, and write each at once when minified

The writer's interface is to end up close to `json_writer` in JSON Link:

| JSON Link                                                     | `std.json.Writer`                                                                                     | State |
|---------------------------------------------------------------|-------------------------------------------------------------------------------------------------------|-------|
| `open_array`, `close_array`                                   | the same                                                                                              | built |
| `open_object`, `close_object`                                 | the same                                                                                              | built |
| `write_value( value )`, with a mapping as a template argument | `write_value( value, mapping )`, and `write_value( value )` with the mapping worked out from the type | built |
| `write_null`, `write_boolean`, `write_number`, `write_string` | the same                                                                                              | built |
| `add_key`, `write_key_value`                                  | the same, and either with a mapping                                                                   | built |
| `write_array_values`                                          | the same                                                                                              | built |
| `finalize`, which closes what is open, and `reset`            | the same, and the writer finalizes when it ends                                                       | built |
| `write_enum_string`, `write_enum_string_or_number`            | the same                                                                                              | built |

### 3. Writing classes

* std.json.Mapping, to_json and write; separate resolution from execution and build effective member/output/construction descriptors.
* Implement the writing side of the generic conversion mapping and explicit nested composition; generic array and nullable mappings call their children through the public protocol.
* Implement explicit mapping objects at the root and on members, on the writing side; preserve named `use` resolution semantics.
* Classes, arrays, String, numbers and Boolean at any depth
* name, ignored, default, reflect and reflect_all, and private-class opt-in
* Explicit member lines (complete lists), mapped accessors, and output-only functions
* Precompute escaped static keys and fixed punctuation where profitable.

Done when a class, a third-party class mapped by a block, and nested arrays of both are written as expected.

### 4. Sources, structural indexing and low-level reading

* is_callable and is_callable_as for fixed arities
* std.Source and its String, Byte[] and std.io.MappedFile blocks
* String.read and MappedFile.read return what work returns
* Reader on a chunked SIMD structural index, asking for the next position: token grammar, strings and escapes, UTF-8, numeric conversion, punctuation, nesting, skip and location operations
* Scoped document-view navigation using the same reader; parse a located primitive, iterate members/array elements, and skip unknown values.
* Complete the reading side of the primitive, array/nullable and conversion mapping protocol as their prerequisites become available. Use the same reader operations for third-party mappings; verify both directions with a converter outside std.json.

* Tests of strings, escapes and structural characters across block and chunk boundaries

Done when a function can scan each source without copying, navigate, and return an owning value. Checked malformed/truncated input gives a recoverable error.

### 5. Construction and nullable customization

* Expansion over mapped construction arguments, with defined evaluation order and finalization before invoking construct
* Inferred memberwise constructor for ordinary public classes; explicit construction opt-in/custom construct for private classes or incompatible constructors
* Explicit defaults, including construction-only defaults for exclusions
* std.Nullable point with Optional block; verify external nullable types

Done when the library can construct types without a default constructor and can pass move-only values safely; excluded public fields and private/readonly classes work via legal construction.

### 6. Demand-driven object parsing

* parse(T, input), fixed-size location state and forward discovery cursor per object
* Request each constructor argument in order. Use cached locations, otherwise scan forward, record/skip intervening values and parse the requested value at discovery
* Finish checking the object, including trailing members, before invoking construction where possible; don't disturb discovery cursor while revisiting earlier offsets
* Keys in any order, decoded-name matching, strict/unknown policy, duplicates, missing/default/nullable handling
* Use low-level reader/skip operations for full validation, no mandatory DOM or full indexing pass
* Test ordered, reversed and random keys, late errors, missing arguments, nested objects, large skipped values, move-only fields and cleanup on exceptions.
* Exercise an external mapping within a reflected member, an array of nullable values and a located value. Validate that no core parser or writer changes are needed, and that wrong directions/target types and ambiguous composition are rejected at compile time.

* `each`, to visit the elements of an array one at a time, with early stop. Test that no array is made and that elements before a bad one are given

Done when all bidirectional representations from step 3 round-trip correctly, writing-only mappings are rejected for reading, and malformed or incompatible input produces a structured error.

### 6a. `foreach` over your own ranges

A language task, with nothing about JSON in it.

* `foreach` takes a class with `has_more( )` and `pull( )`, calling them in turn
* Move only values, `break`, `continue`, exceptions and destructors behave as in other loops
* A range that holds a view keeps what it looks into unchanged for the loop
* Decide what a class with both this and `size( )` with `[]` uses

Done when stand-in ranges, including one that holds a view and one of values that cannot be copied, loop correctly.

### 6b. `std.json.Elements`

Done for arrays, 2027-01-01. A range over the members of an object, as a key and a value, is not built.

### 7. Other types and value mappings

* Nullable types, maps and enums
* number, boolean, string, raw, object, array, map and tuple
* [Single value types](#a-type-that-is-a-single-value): `std.json.as_value`, and `construct` from a value or a `std.Char8View`
* Complete alternative mappings, at the call and with `use( of Name )( )`, and explicit root/member value mapping selection across all supported representations.
* Extend already-defined nested composition/annotation rules to the remaining value classes; add container-capability extension tests. The general composition protocol is not deferred until this step.
* Owning dynamic Value if needed for LSP/JSON-RPC; use the existing reader/writer, not a second parsing core.

Each is written and read before the next is started.

### 8. Variants

* By-kind, tagged and intrusively tagged representations
* Compile-time ambiguity checks and correct selection even when a discriminator appears late; include a variant containing a third-party mapped alternative.
* Reuse the location and navigation operations.

### 9. Configuration and performance

* Tune the structural index: chunk size, the fast paths of the walk, range checks
* Remaining configuration policies; limits, full or explicit relaxed validation
* Benchmarks for writing, ordered/out-of-order typed parsing, dynamic navigation, long strings, skipped values, deeply nested documents, numerical conversion, range checks, allocations, compile time and code size

Correctness tests throughout: numeric boundaries (including 128-bit), escapes and UTF-8, equivalent escaped keys, malformed/truncated input, limits, SIMD block boundaries, duplicate keys, default/nullable construction, alternate mappings, and cleanup after exceptions. Fuzz the reader and skip operations, and compare their results and errors with a simple reference reader in the tests.

## Open questions

1. Exact spelling of mapped accessor lines, explicit empty objects and output-only mappings.
2. Whether writing `construct` stays the only opt-in to reading a class with private members or a constructor.
3. How `std.Nullable` lends a value that cannot be copied, and whether there is a byte representation point.
4. Explicit default annotation spelling for missing keys versus excluded constructor arguments; both are planned.
5. Variant annotation/tag-value syntax, exact spelling of explicit nested mapping selection, and how null/payload-free alternatives are encoded.
6. Error type categories, contextual diagnostics, strict-skip definition and validation policy options.
7. Document view/location association API, and the optional materialized Value's exact number representation.
8. Chunk size of the structural index.
9. How a path to an array further in is written, for `each` and `Elements`.
10. How a mapping says that it accepts `null`, and the names of the classes for strings and Booleans.
11. The exact names and signatures of the writer and reader, and whether keys are lent like other text, to avoid a `String` for each.
12. Exact protocol predicates, converter operation names and how a conversion gives its kind; test read-only and write-only mappings.
13. General container construction/iteration capabilities and object-key representation constraints; decide whether to add non-JSON customization points after exercising custom containers.
14. How effective mappings are exposed for introspection without forcing eager expansion of recursive types.

## Future work

### Mapping introspection and tooling

Expose the effective mapping to compile-time consumers, including descriptors for members, construction, kinds, options and presence. Optional structural metadata from third-party mappings can support JSON Schema, API documentation, protocol version comparison, code generation and schema compatibility checks without duplicating the actual wire mapping. A third-party mapping that supplies only the essential execution protocol remains fully usable; schema generation must indicate incomplete/opaque metadata rather than inventing a schema.

Compile-time JSON parsing/validation is also a possible use of the same mapping/reader architecture if the compiler and reader backend support it. These are extension opportunities, not commitments for the first implementation.

### Streaming

A separate piece of work, on top of the contiguous-input readers and mappings. It covers JSON lines, large arrays and input from files that is not all in memory. Incremental SIMD structural indexing of contiguous input is separate from streaming I/O.

`std.StreamSource` is a second customization point. It is not part of `std.Source`, as a default is added to every block: one point with both would give every type both, and the library could not tell which works

```basic
namespace std
	' the input arrives in pieces
	customizable class StreamSource( of T )
		function fill( from as T mutable, into as MutableView( of Byte[] ) ) as Int64
			return from.fill( into )          ' the number of bytes, 0 at the end
		endfunction
	endclass
endnamespace
```

A type of your own needs only `fill( into )`, and the library has blocks for files.  `std` has no sockets yet

There is one parser, for contiguous input. A stream reader collects one whole value in its buffer and gives the parser a view of it:

```basic
' read into the buffer
' find where the next value ends:    a line, or one element of an array
' parse that view:                   the same parser as for a String
' move what is left to the front, and repeat
```

* For JSON lines, the end is the next newline; specify handling of blank lines and EOF without a newline.
* For a large array, the end is the `,` or `]` after the element, tracking the depth of nesting and whether it is inside a string. This scanner can stop and go on between reads, and can use SIMD
* Initially, a single document is read whole and then parsed. The eventual result can be smaller than its input, so a fully incremental parser may still be valuable for selective parsing or transformation of very large documents.
* Use a read/consumption offset and compact the buffer only when necessary instead of shifting the remaining bytes after each element. Locations are relative to the active buffer/view and must not survive compaction or refill.
* The buffer grows when one value does not fit

The parser never runs out of input part way through a value. The costs are that a streamed value is scanned twice, and that one element must fit in memory. A second, incremental parser is only worth it for single values too large to hold

Still to design: how the values of a stream are read, such as a `foreach` over JSON lines
