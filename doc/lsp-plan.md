# Language Server Plan

[← Back to README](../readme.md)

Status: proposed 2026-12-30, not started.

## Goal

Syntax highlighting and autocomplete for Basically in Vim (9.1, not Neovim).

## Approach

* The server is written in Basically.  Nothing found so far needs a new language feature
* The compiler stays the only thing that knows what source means.  The server runs `basically` and reads JSON back, rather than having a second parser and checker to keep in step
* The changes to the compiler are in C++
* Highlighting is a Vim syntax file, and does not need the server

Writing the server in Basically, with these compiler changes, is the proposal.  It has not been confirmed.

## What the server needs

| Need | Today |
|---|---|
| Read headers from stdin | `std.io.read_line` exists, but appears to return empty at end of input too, which looks like the blank line that ends the headers.  Check this |
| Read a body of exactly N bytes | No wrapper.  `declare` C `read` |
| Write replies without buffering | `std.io.out` |
| Read and write JSON | Missing.  A recursive `variant` should suit it |
| Open documents, symbol tables | `String`, `std.HashMap` |
| Run the compiler and capture its output | No process API.  C `posix_spawn` and pipes through `declare`, POSIX only |
| Positions | LSP counts UTF-16 units by default, the compiler counts bytes.  Convert, or negotiate `positionEncoding` of `utf-8` if the client has it |

### Registering Handlers

Decided 2027-01-01. The JSON-RPC server takes callables, so that state can be captured:

```basic
server.register( "add", function( l as Int64, r as Int64 ) l + r )
```

* The library reads the signature with `std.refl.overloads`, which takes a callable type (built)
* The callable has exactly one signature, with every parameter typed. More than one, or an untyped parameter, is a compile error. To pick one of several, wrap it in a lambda with types
* Not checked yet: that a lambda that changes what it captures can be stored, as it cannot be copied

## Compiler changes

* **Check mode:** diagnostics as JSON, with no code generation, able to read unsaved editor text
  * The driver is in `src/daw/basically.cpp`.  Errors are `impl::compile_error` (`include/daw/basically/errors.h`), warnings are in `sources::warnings` and `program::warnings`
  * Only syntax errors have a column.  Other errors have the line of the statement
* **Symbols query:** names, types, members and where each is declared
  * AST nodes (`include/daw/basically/ast/ast_node.h`) record a line and a file, but no column or end
  * Tokens (`LexValue`) do have a line and column
  * Names and types are inside the checker (`src/daw/basically/check/checker.h`)
* **Error recovery:** the compiler stops at the first error, and code being typed is nearly always broken, especially just after `foo.`.  Until the parser recovers, completion uses the last good result

## Steps

1. **Highlighting:** `syntax/basically.vim` and `ftdetect`, overriding Vim's own handling of `.bas`.  The keywords are in `include/daw/basically/lexer.ipp`; they ignore case.  Include comments, strings, `$"..."` holes and numeric suffixes
2. **JSON library:** `std.json` in `lib/std`, with tests
3. **Diagnostics:** the check mode, then a server that shows errors in Vim.  Vim needs an LSP client; `yegappan/lsp` is proposed
4. **Basic completion:** keywords, and names from the open file and libraries
5. **Semantic completion:** the symbols query, for members after `.`, hover and go to definition
6. **Parser recovery:** completion on unfinished code

## Notes

* **Speed**, measured 2026-12-30 with `cmake-build/rel_clang22` on `examples/hello.bas` and `examples/sample.bas`: `--ast` about 40 ms, `--emit-llvm` about 390 ms.  Checking alone was not measured.  This suits checking on save or after a pause
* **Untrusted files:** checking works out constants by running code, so opening a file in the editor could run code from it.  Decide what the check mode does about this
* `examples/mandelbrot_tasks.bas` failed with that build and the repository's `lib` (`Symbols not found: utf8proc_map, utf8proc_iterate`).  The build may be stale; not investigated
* A build that was made at another path needs `--std-dir lib`

## Open questions

* Is the server in Basically, with C++ compiler changes, as proposed?
* Where do the Vim files and the server live in the repository, and are they installed with the compiler?
* Does the server only need to run on POSIX at first?
