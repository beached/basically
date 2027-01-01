# Library Private Names Plan

[← Back to README](../readme.md)

Status: proposed 2026-12-31, not started.

A name that starts with `__` can be used only by code in the library that declares it. Today only the std library and the prelude can write such names at all. This gives every library what they have, and leaves std special only in being reserved.

```basic
' in library shapes
namespace shapes
	function area( side as Float64 ) as Float64
		return __square( side )
	endfunction

	function __square( x as Float64 ) as Float64
		return x * x
	endfunction
endnamespace

' in a program that imports shapes
shapes.__square( 2.0 )    ' error: __square is private to library shapes
```

It does not overlap with `private`:

|           | Limits a name by | Whatever the |
|-----------|------------------|--------------|
| `__name`  | library          | namespace    |
| `private` | namespace        | library      |

## Rules

* A `__` name is anything that can be named: a function, class, enum, alias, const, `declare`, member, member function, parameter or local
* It is usable only in its library. It cannot be reached by adding to its namespace
* Two libraries can declare the same `__` name, in the same namespace, and each sees its own
* A library is the outermost directory that is imported, with every directory in it. `art.shapes` and `art` are one library, also when only `art.shapes` is imported
* All of `std` and the prelude are one library, so nothing changes for them. `std.json_bigint` can still use the internals of `std.json`
* The program is a library of its own. It can declare `__` names, and cannot use those of any library, std included
* `export` on a `__` name is a compile error, with or without `alias`
* A `__` name is left out of stack traces, trap messages, the member functions that `std.refl` lists and name suggestions, as std's are today

A thing whose type is a `__` class can still be reached through `std.refl.typeof`. The rule is about writing the name, not about using what it names.

## How

Names in a namespace and members of a type are handled differently.

### Names in a namespace

Outside std and the prelude, the compiler knows a `__` name of a namespace by its library and its path, as a Windows import is a DLL and a symbol, and a debugger writes `module!symbol`:

```
shapes!shapes.__square     library shapes, namespace shapes
art!geo.__area             library art, namespace geo
!__helper                  the program, which has no import name
```

`!` cannot be part of a name, so no source can write this form, and it cannot be confused with a namespace nested in another. A `__` name that code writes is only looked up under its own library. Then:

* Lookup, overloads, generics and the duplicate name errors need no new rules, as the names are different
* Another library's `__square` is not found
* Std's names have no library part, so a library that writes `std.__Maybe` does not find it
* Functions and globals that are not exported have internal linkage already, so symbols cannot collide between libraries

The compiler already puts a namespace in front of a name, and this is one more prefix. It replaces the check in `parser.cpp` that refuses `__` outside std. The unit being parsed is known there (`source_unit`, `is_system`), and `source_unit` needs to give the outermost library's name.

What is shown to a person or a program is the part after the `!`: in messages, `--ast`, `std.refl.typename` and debug information. The C name of a `declare function` is that part too, so `__errno_location` stays that.

### Members

A member is not looked up by a path, so it is not renamed. Instead, using a `__` member, member function or enumerator checks that the code using it is in the library that declares the type. The same applies to reaching one through `std.refl`. `std.json` sees the member's own name, and uses it as the key.

Locals and parameters need nothing, as no other code can name them. A macro needs nothing either: it is checked where it is written and then inlined.

### A better error

When a `__` name is not found, and another library has it, say that it is private to that library. Today's "reserved for the prelude" message goes away.

## Open Questions

* **Names as strings.** `std.refl.has_member( T, "__x" )` has to answer by what a library may use. In generic code the one that wrote the string and the one that declared `T` can be different, and the string should mean what the code that wrote it could name
* **Names the compiler matches.** It matches some by spelling, such as `__array_...`, `__BorrowAt` and `__Runtime...`. Members keep their spelling, so each of these needs to also require a system file
* **Exported `layout c` classes.** A `__` field, such as padding, has to be in the C header for the layout to be right. Proposed: allow it, and write it as `reserved_0` and so on
* **Customization points.** A point's `__` member cannot be written by a block of another library, so one with no default makes the point impossible to customize outside. Should that be an error where it is declared?

## Steps

Each ends with tests in tests/programs/core, with `error_` ones for what must not compile.

1. A library declares and uses `__` names in namespaces. Another library and the program cannot, and two libraries can have the same one. No library part is seen in messages, `std.refl`, debug information or `declare`. Std is unchanged
2. The check for `__` members, also through `std.refl`
3. The compiler's matched names require a system file
4. `export`: the error, and the header for a `__` field
5. The "private to library" error
6. Documentation: [namespaces and libraries](classes-and-modules.md#libraries)
