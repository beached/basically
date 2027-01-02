# std.json Plan

[← Back to README](../readme.md)

What is left to do in `std.json`, and what has been decided. What is built, and how to use it, is in the [user guide](json.md). The code is in `lib/std/json` and the tests in `tests/programs/std/json`. The syntax and names of what is not built are not final.

## Remaining work

In the order suggested.

### 1. Make what is built solid

* Fuzz the reading of classes, where keys come in any order and the reader goes back to earlier values. `json_fuzz_reader.bas` covers `skip` and the reading functions, not this
* Tests of object reading speed against JSON Link
* Shorter compile errors. A type that cannot be read is reported through the `where` of `std.Source`, with the reason at the end of a long message

### 2. Mapping protocol

A value mapping is a class with `write`, `parse` or both, and mappings are to nest: any can be used at the root, on a member or inside another, without the library knowing its class.

* `std.json.array( m )` for other containers than arrays, such as a set or a program's own
* Reading through a `customize` block for an array type, which is a compile error in `__check_no_member_annotations`
* `unsigned`, `real` and `tuple` are not mapping objects. Classes, numbers and the other built-in types are chosen by the type dispatch
* Options of `string` and `boolean`, such as `high_bytes`, `empty_is_null` and `quoted`
* A mapping says its one `std.json.Kind`, which skipping and `untagged` variants can use. `nullable` also accepts `null`, and how a mapping says so is open
* `raw`: JSON text as it is. It has no kind, and what is written is checked to be one whole value
* `converted( representation, converter )`: a mapping made from another one and two conversions, such as a UUID as a string. The converter names its representation type, and a failed conversion is a `ParseError`
* A type with `operator as Byte[]` written as a string, only when `@std.json.string` asks, and read back with a constructor
* Member lines that name an accessor
* `@std.json.path( "a.b" )`: a member in a nested object that has no class. Conflicting paths and keys are compile errors
* Mappings of keys and values for a program's own containers. A member's `enum_string` does not reach the keys of an object
* A value that cannot be copied inside a nullable type, which needs a way for `std.Nullable` to lend it
* A named alternative and a mapping in the same call
* Test a mapping of a program's own, including a write-only one, at the root, in an array, in a nullable, on a member and in a variant

### 3. Speed

On twitter.json, in this order. The numbers are under [performance](#performance).

1. Dates. Done in `std.time`, 2027-01-01, see [dates](#dates). Open: `std.json.date` does not reach the compiled reader, as it keeps its pattern in a variable
2. Writing: size the output buffer up front, as copying and page faults are about a quarter of the time, then `write_string`
   * Measured 2027-01-01, µs per twitter write with the heap held by the process and with it returned to the system between writes: today 80 and about 200, 512 KB reserved first 84 and 193, no final copy into a `String` 79 and 143. So sizing the buffer first does not help. Next is a `String` that takes over the buffer instead of copying it
   * Done 2027-01-01: `String` copied its bytes into a temporary array before copying them into itself, as `std.sys.view` kept in a `var` copies. Passing the view directly took a twitter write from about 87 µs to 73 and removed 410 allocations from a read. Measure again whether taking over the buffer is still worth it
3. UTF-8: check only parsed strings and keys, as part of the scan of each string. Text outside strings that is not ASCII is already refused or is in a skipped value. Skipped strings are then not checked, which changes [what reading checks](json.md#errors). Every path that hands text to the program has to check
4. Escaped strings: reserve once, copy the runs between escapes and check once
   * Done 2027-01-01 for string values: `SimdReader` bounds the text by the next token and decodes straight into the `String`, one allocation, 387 fewer on a twitter read and about 3% fewer cycles. `read_text`, keys and the byte-at-a-time `Reader` still build a `Byte[]`
5. Member names: compare with the known name inline instead of calling `String.__IsText`, about 4-5% of reading
   * Done 2027-01-01: `String.__IsText` is inlined where member names are compared, so a constant name folds to a few word comparisons. 4.8% fewer cycles on a twitter read, best time about 409 µs to 375. Class building is what is left
6. Class building: profile it before changing anything, starting with how the 38 members of `User` are moved
   * Profiled 2027-01-01, see [work by section](#work-by-section-reading-twitter). Moving `User` is not the cost. Next is counting instructions by area inside class building, on both sides

Also open: compile time, as the move and throw analyses still walk what an evaluation reaches, and each new function means generating code again.

The structural index, in `index.bas` and `simd_reader.bas`, can be tried further, measuring after each:

1. The bounded conversion that `Int64` has for the smaller integer types, and for fixed arrays to use it
2. Keeping the entries of a class that will be gone back to, if a profile shows classes being indexed again
3. Stepping over an expected member whose value is one entry, without returning to the mapping in between
4. The window size again

Already tried with no measurable gain: `likely` and `unlikely` on the comma, bracket and quote tests, and `flatten_bits_dense`.

### 4. Full checking with `strict`

Decided 2027-01-01, not built. Today `@std.json.strict` only refuses unknown keys.

* `@std.json.strict` on a class or block checks all the structure and validity of its object's text, and everything nested in it, marked or not: skipped values too, UTF-8 included, and no trailing commas
* `@std.json.reject_unknown`, a new annotation on a class or block, makes an unknown key an error. That is what `strict` does today
* The two are independent: `strict` checks an unknown key's value in full and passes over it
* A class that is not `strict` reads as fast as it does now

A way to build it, not tried: before a `strict` object is read, go over it with `Reader.skip( )` and check its bytes are UTF-8, then read it as usual. A reader has to remember how far it has checked, so that `strict` objects inside one another are not each checked again.

To change with it: the `unknown_member` comment in `reader.bas`, the intrusive variant check in `variants.bas`, the compile errors in `classes.bas`, the tests `json_read_strict`, `error_json_strict_member` and `json_variants`, and `doc/json.md`.

### 5. Parsing into an existing object

Read into a value that the program already has, as Glaze does, which works well there. Its arrays and strings can keep their storage, so reading the same kind of document again and again need not allocate, and what the mapping does not cover is kept. The name and signature are not decided, such as `std.json.read_into( value, source )`, with `value` as `mutable`.

Which members the text has is up to the mapping, by the same rules as `from_json`. A member that is in one document and not another has to be nullable, or have a `default_value`, and any other missing member is an error. So an absent member never silently keeps its old value: a nullable one is emptied. A member that the mapping does not have is left as it is.

To decide:

* Arrays: replaced by what is in the text, reusing the elements that are there, so that their storage is kept too
* Maps and sets: emptied first, or added to
* Classes that are made with `construct`: their members cannot be assigned one by one, so they are made anew or refused
* An error part way leaves the object partly changed. Whether that is allowed, and when the `invariant` is checked, with `std.refl.check_class_invariants` as `std.binary` does
* Readonly members, which cannot be assigned

Measure it against `from_json` on twitter.json, read repeatedly into one object.

### 6. Later

* A range over the members of an object, as a key and a value
* Mappings and options for the elements of `std.json.Elements`
* A way to write a path to a member with a `.` in its name
* A function that returns `std.json.Elements`, which needs [objects that hold views](returned-views-plan.md#objects-that-hold-views)
* A document view over the reader: find a member or element, get its offset as a `ValueLocation`, and parse it as a type. A location must not be used with another document
* An optional `json.Value` for documents of any shape, such as for JSON-RPC. It uses the same reader and writer, and tells exact numbers from rounded ones
* Configuration: comments and other nonstandard input, depth and size limits, choosing how much is checked, reading a value from the start of longer text, required nullable members, telling an absent key from `null`, and leaving out default values
* Errors that give the path to the value that was wrong
* A description of a mapping that can be used when compiling, for JSON Schema and the like

## Performance

`examples/json/twitter.bas` and `canada.bas` on an i7-1185G7, clang 21, against JSON Link's test types built with `-O3 -march=native`, measured 2027-01-01.

| Best time     | Basically  | JSON Link (`from_json_simd`) |
|---------------|------------|------------------------------|
| twitter read  | 375-425 us | 200-260 us                   |
| twitter write | 68-75 us   | 41 us                        |
| canada read   | 1.76 ms    | 2.26-2.38 ms                 |
| canada write  | 2.33 ms    | 3.03 ms                      |

The ranges are between runs on a machine with other load. canada is faster than JSON Link both ways, and float reading and writing are not places to look. The work is on reading twitter.

### Work by section, reading twitter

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

### Finding members

The algorithm is JSON Link's: try the expected member in one step, otherwise search forward and note where the values passed over are. On twitter.json, by running the algorithm over the file with the example's classes, 86% of lookups are one step, 5% are already noted and 9% search. There are 27,000 name comparisons in the searches, and 1,079 keys that no class has.

Tried on 2027-01-01, none of which made reading measurably faster:

* Inlining `__TokenIndex.advance`, under 1% fewer instructions
* Parsing directly after a one-step match, no change in instructions, so the compiler was already removing the read back
* No bounds checks on the shortcut's reads of the index, under 1% fewer instructions

Done: space between a key's closing quote and its colon is now walked back over, as in JSON Link, on a branch marked unlikely. Such a key used to be read the slow way, which made a read of twitter written as `"name" :` three times slower (4703k cycles to 1597k). Compact input pays about 1% for it.

Still open: a search tests each member's length in turn, and could pick by length once. The line that compares is about 2.5% of reading, which bounds the gain.

### Earlier findings that still hold

* Checking UTF-8 over the whole input was about 200k cycles. No such check was found in JSON Link's parse path. In `__TokenIndex.fill` LLVM also turns one 32-byte vector into a 256-bit integer and rebuilds it byte by byte; loading both halves before the branch made it slower
* Checking only parsed strings that have non-ASCII bytes, with a second scan of each, saved 100k of 1910k, and 199k with no check
* Class results are built in the caller's memory and nothing is copy-constructed. Moving members into objects costs about the same as in JSON Link
* The token index is never built again for the same text
* Compiling a program that reads mapped classes takes about 2.6 s with an optimized compiler. It was 18 s before the compile-time evaluation work of 2026-12-31. The `-O0` development build is several times slower

### Reading one element at a time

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

### Dates

* A pattern that is a constant is turned into a table of steps while compiling, and the compiler unrolls the loop over it. A function for each element of each pattern was a little quicker, 299 cycles a date against 338, but `calendar_parse.bas` took 21 s to compile instead of 6 s (4.7 s before)
* Names are found by their first three letters as one number, and `resolve` takes an ordinary year, month and day directly
* Formatting gathers the text in a buffer and makes the `String` once
* Reading the twitter pattern went from 564 to 338 cycles a date when constant, and 685 to about 490 when not. Formatting it went from about 1800 to 800
* twitter.json writing went from about 1200k to 1030k cycles (170 to 128 us), and reading about 3% quicker, which is near the noise
* **For later, a language change:** `std.json.date`'s pattern should be a constant, and a program that needs one known only when it runs writes its own mapping. That needs `String` value parameters, `class Date( of Pattern as String const )` where only `Int64` can be one today, and a result type that can use a `const` parameter, so that `std.json.date( "%F" )` returns `std.json.maps.Date( of pattern )`. A library cannot require a constant today: the version for other arguments is checked even when no call uses it, and `where std.refl.can_evaluate( p )` is false even for a literal
* `examples/json/twitter.bas` reads and writes Twitter's dates with a mapping of its own, by fixed position. It writes the same text, and took writing from 123 to 81 us and reading from 460 to 435 us

## Language work noted here

`std.json` does not need the first of these.

* `Boolean` and `enum` generic parameters, as `Int64` ones are now: `class C( of Q as Quoted const = Quoted.never )`. Parameters with defaults come last, and a class whose parameters all have them can be named without `( of ... )`
* A pack of types, for `std.is_callable` to take any number of arguments
* A constant `String` parameter, for [dates](#dates)

## Decisions

2026-12-31:

* Maps follow JSON Link's: an object whose member names are the keys, with other keys than `String` written as strings, or an array of objects with a key and a value member. Either fills a container that the program picks
* A duration is a number, its count. So are a year, a month and a day. Clocks and the other calendar types are strings. A program that wants otherwise picks a mapping
* A variant has no default representation: a mapping says which of the four layouts it has
* An array with more than one size is written as arrays of arrays
* `Writer` keeps track of what is open, and closes it when it goes out of scope, as JSON Link's `json_writer` does

Also decided:

* Writing and reading take nothing from the developer unless the JSON differs from the class. A type needs no member functions or particular constructor, and can be mapped by someone who does not own it
* Reading parses straight into the types, with no document built and no index of the whole text
* What is parsed is fully checked and what is skipped is not, see [errors](json.md#errors)
* Permission to reflect on private members is not permission to construct the class from them
* A type's bytes are never its JSON unless a mapping asks, and classes have no bytes by default
* `std.json.each` is not planned, as `foreach` over `std.json.Elements` does its work
* Streaming input and JSON lines are off the table
* `std.json.Writer` stays close to `json_writer` in JSON Link

## Open questions

* The spelling of accessor member lines, of an explicitly empty object and of a mapping that only writes
* Whether `construct` stays the only way to read a class with private members or a constructor
* How a mapping says that it accepts `null`
* The names of converter operations, and how a conversion gives its kind
* Categories of errors, and whether errors from a class's own functions are wrapped
* Whether keys are lent as other text is, and variant tags with them, to avoid a `String` for each
* Whether containers need customization points that are not only for JSON
