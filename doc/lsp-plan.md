# Language Server Plan

[← Back to README](../readme.md)

Status: proposed 2026-12-30. Stages 1 and 2 of [error recovery](#error-recovery), diagnostics and [completion](#completion) are built (2027-01-02).

## The Server

Built (2027-01-02): `lsp/basically_lsp.bas`, written in Basically, shows diagnostics. See [lsp/README.md](../lsp/README.md), and the `lsp` test.

## Goal

Syntax highlighting and autocomplete for Basically in Vim (9.1, not Neovim).

## Approach

* The server is written in Basically.  Nothing found so far needs a new language feature
* The compiler stays the only thing that knows what source means.  The server runs `basically` and reads JSON back, rather than having a second parser and checker to keep in step
* The changes to the compiler are in C++
* Highlighting is a Vim syntax file, and does not need the server

Writing the server in Basically, with these compiler changes, is the proposal.  It has not been confirmed.

## What the server needs

| Need                                    | Today                                                                                                                                          |
|-----------------------------------------|------------------------------------------------------------------------------------------------------------------------------------------------|
| Read headers from stdin                 | `std.io.read_line` exists, but appears to return empty at end of input too, which looks like the blank line that ends the headers.  Check this |
| Read a body of exactly N bytes          | No wrapper.  `declare` C `read`                                                                                                                |
| Write replies without buffering         | `std.io.out`                                                                                                                                   |
| Read and write JSON                     | `std.json`                                                                                                                                     |
| Open documents, symbol tables           | `String`, `std.HashMap`                                                                                                                        |
| Run the compiler and capture its output | `std.process.run`, which takes the input                                                                                                       |
| Positions                               | LSP counts UTF-16 units by default, the compiler counts bytes.  Convert, or negotiate `positionEncoding` of `utf-8` if the client has it       |

### Registering Handlers

Decided 2027-01-01. The JSON-RPC server takes callables, so that state can be captured:

```basic
server.register( "add", function( l as Int64, r as Int64 ) l + r )
```

* The library reads the signature with `std.refl.overloads`, which takes a callable type (built)
* The callable has exactly one signature, with every parameter typed. More than one, or an untyped parameter, is a compile error. To pick one of several, wrap it in a lambda with types
* Not checked yet: that a lambda that changes what it captures can be stored, as it cannot be copied

## Compiler changes

* **Check mode:** `--check` reports errors and writes no code (built), and `--check=json` gives them as [JSON](#diagnostics) (built). `--stdin-file=path` reads one file's text from standard input (built)
  * The driver is in `src/daw/basically.cpp`.  Errors are `impl::compile_error` (`include/daw/basically/errors.h`), warnings are in `sources::warnings` and `program::warnings`
* **Symbols query:** names, types, members and where each is declared
  * AST nodes (`include/daw/basically/ast/ast_node.h`) record a line and a file, and in `at` where an error about them is, with its column. Nothing records where a node ends
  * Tokens (`LexValue`) do have a line and column
  * Names and types are inside the checker (`src/daw/basically/check/checker.h`)
* **Error recovery:** code being typed is nearly always broken, especially just after `foo.`. See [error recovery](#error-recovery). Until the parser recovers, completion uses the last good result

## Diagnostics

`basically --check=json source.bas` writes one document to standard output, and exits with 1 when there is an error:

```json
{"diagnostics":[{"file":"a.bas","line":5,"column":13,"severity":"error","message":"Unexpected token in expression","notes":[]}]}
```

* `severity` is `error` or `warning`
* `line` and `column` count from 1, and 0 is not known. The column counts bytes
* A type error is at the operator, member name, call or name that is wrong, and one about a whole statement at its start. Errors found by the later analyses often have no column
* `file` is as the compiler opened it, so a relative source path gives relative ones
* A note has `file`, `line`, `column` and `message`. A note whose message is empty only points at a line
* Mistakes in the command line, and an unknown target, are still text on standard error, with no document

For a file with unsaved changes, give its path with `--stdin-file` and its text on standard input:

```
basically --check=json --stdin-file=lib/part.bas main.bas < buffer
```

* The source argument is still the program. The file can be any of the program's or of what it imports, and errors name it as usual
* The file need not exist: it can be a new program, or a new file in a directory that is compiled. A new file that starts a new library's directory is not found
* Only one file can be given. The others are read from disk
* A path that is not one of the program's files gives a warning

## Completion

Built (2027-01-02): `basically --complete=line:column source.bas`, with `--stdin-file` for unsaved text, writes

```json
{"completions":[{"label":"length","kind":"method","detail":"() as Int64"}]}
```

* What is being typed, and what it is a member of, become an expression of a marker name, and the rest of its line goes. `var y = f( a.le` is checked as `_ = a.basically_completion`. So an unfinished line parses, and the parser needs no recovery of its own for it
* When checking reaches the marker, what is known there is listed and checking ends. A statement with an error before it does not keep it from being reached
* A line that starts with `if`, `while` and the like keeps its keyword, unless a plain statement parses better, as when its end has not been typed
* Nothing is written for diagnostics, and the exit status is 0 when there is a document

## Error Recovery

Normal compiles stop at the first error.

1. **One error per function** (built, `--check`). A function with an error is marked failed. What calls it is still checked when the type of its result is known, and otherwise is skipped without a message, to be checked once the error is fixed. Also:
   * A signature with an error is found for every function and class, but then no bodies are checked
   * An error in a `const`, a class's members or another declaration outside a function still stops checking
   * Working out a value that would run a failed function skips what needed it
   * The analyses of throws, changes, moves and views run only when nothing above failed, and stop at their first error
   * When nothing failed, the IR is built and thrown away, as some errors, such as a missing return or a copy of something that cannot be copied, are only found then. It stops at the first. Errors that LLVM finds later are not reported
   * `std.is_valid`, `std.is_hashable` and the like, and a `where`, answer no about something broken, which can give a second error beside the real one. This is accepted (2027-01-02): a broken class is not is_anything
2. **One syntax error per declaration** (built). After one, the parser carries on at the next declaration. With any syntax error, nothing is checked, so that what was skipped is not reported as missing. To find the next declaration:
   * A `class`, `variant`, `enum` or `customize` ends at its own end, if that comes before another of them
   * Otherwise it is the next line that starts a declaration and is indented no further than the broken one. Without indentation, what is inside a broken declaration can be read as top level, which can give more errors
   * An error in the text of a token, such as a string that is not ended, still stops at the first
3. **Finer recovery.**  The parser resumes at the next statement, and the later analyses carry on one function at a time

Completion after `foo.` needs more than these: the parser has to keep the unfinished expression in the tree, and the checker has to type `foo`. That is step 6 below, and stage 2 should be designed with it in mind.

## Steps

1. **Highlighting:** `syntax/basically.vim` and `ftdetect`, overriding Vim's own handling of `.bas`.  The keywords are in `include/daw/basically/lexer.ipp`; they ignore case.  Include comments, strings, `$"..."` holes and numeric suffixes
2. **JSON library:** `std.json` in `lib/std`, with tests
3. **Diagnostics:** the check mode, then a server that shows errors in Vim.  Vim needs an LSP client; `yegappan/lsp` is proposed
4. **Basic completion:** keywords, and names from the open file and libraries
5. **Semantic completion:** the symbols query, for members after `.`, hover and go to definition
6. **Parser recovery:** completion on unfinished code

## Notes

* **Speed**, measured 2026-12-30 with `cmake-build/rel_clang22` on `examples/hello.bas` and `examples/sample.bas`: `--ast` about 40 ms, `--emit-llvm` about 390 ms.  Checking alone was not measured.  This suits checking on save or after a pause
* **Untrusted files:** checking works out constants by running code, so opening a file in the editor could run code from it. Accepted (2027-01-02): no option to turn it off
* `examples/mandelbrot_tasks.bas` failed with that build and the repository's `lib` (`Symbols not found: utf8proc_map, utf8proc_iterate`).  The build may be stale; not investigated
* A build that was made at another path needs `--std-dir lib`

## Open questions

* Is the server in Basically, with C++ compiler changes, as proposed?
* Are the Vim files and the server installed with the compiler? They live in `lsp/` (decided 2027-01-02)
* Does the server only need to run on POSIX at first?
