# Compiling and Installing

[← Back to README](../readme.md)

## Contents

- [Compiling](#compiling)
- [Building from Source](#building-from-source)
- [Installing](#installing)

---

## Compiling
`basically hello.bas` compiles `hello.bas` into the executable `hello`.  The compiler uses LLVM to optimize and generate code for any target LLVM supports, then links with the system's C compiler, `cc`

| Option | Effect |
|--------|--------|
| `-o file` | The file to write.  `-` is standard output |
| `--shared`, `-shared` | Links a shared library (`libname.so`, `libname.dylib`, or `name.dll`) |
| `--static` | Archives a static library (`libname.a`) |
| `--emit-header[=file]` | Writes a C/C++ header (`name.h`, or `file`; `-` is standard output) for `export`ed types, constants and functions |
| `-c` | Writes an object file, `hello.o` |
| `-S` | Writes assembly, `hello.s`.  With `-g`, each source line is a comment before its instructions |
| `--emit-llvm`, `-emit-llvm` | Writes LLVM IR, `hello.ll` |
| `-g` | Debug information, to run the program in a debugger.  For a program it is put in a file of its own: `hello.debug` on Linux, `hello.dSYM` on macOS |
| `-gnosplit` | With `-g`, keeps the debug information in the program |
| `-O0` `-O1` `-O2` `-O3` `-Os` `-Oz`, `-O` | How much to optimize, as with clang.  The default is `-O0`; `-O` is an alias for `-O2` |
| `-fasm=att`, `-fasm=intel` | The syntax of the x86 assembly that `-S` writes.  The default is `att`.  `intel` is an error for other targets.  The templates of [`asm`](ffi-and-unsafe.md#assembly) statements are always AT&T, and are written in the syntax asked for |
| `-fverbose-asm`, `-fno-verbose-asm` | Adds LLVM's comments (basic blocks, loops, spills, constant values) to the assembly that `-S` writes, as with GCC and Clang.  The default is `-fno-verbose-asm` |
| `-fno-inline` | Keeps user functions that are not a `macro` from being inlined.  Use `-O2 -fno-inline` in Compiler Explorer to inspect optimized functions separately.  Standard library functions can still inline |
| `-fstack-clash-protection`, `-fno-stack-clash-protection` | Whether a function with a stack frame larger than a page (4 KB) touches each page of it in order.  Running out of stack then always hits the guard page and stops the program; without it, a large frame can step over that page and overwrite other memory.  On by default.  It costs one store for each page, on each call of such a function, and nothing for smaller frames.  Windows targets always probe, whichever is given |
| `-fstack-protector-strong`, `-fno-stack-protector` | Whether a function with a local array, or a local whose address is used, puts a canary before its return address and checks it on return.  If `unsafe` or C code wrote past a local, the program stops with `stack smashing detected` instead of returning to an address that was written over.  Off by default.  It does nothing for WebAssembly |
| `-fhardened`, `-fno-hardened` | Turns on, or off, `-fstack-clash-protection`, `-fstack-protector-strong` and `--check-std-post`.  The last of these is otherwise only on at `-O0`: without it the library's `post` conditions are assumed, so one that is false can become a memory error.  It also runs `std.assert` and makes `std.target.is_debug` true.  The last option given for a check is the one used, so `-fhardened -fno-stack-protector` has the other two |
| `--check-std-post`, `--no-check-std-post` | Whether callee-side `Post` checks in prelude and `std` functions run (also controls `std.target.is_debug`).  Enabled by default at `-O0` and assume-only at `-O1` and higher |
| `-ftrapv`, `-fwrapv` | Whether integer arithmetic that overflows stops the program or wraps (see [Arithmetic](types.md#arithmetic)).  `-fno-trapv` is the same as `-fwrapv`.  The default is to stop it with `-O0`, and to wrap otherwise.  Unlike with C compilers, unsigned integers are included |
| `--target=triple` | The target, such as `aarch64-linux-gnu` or `wasm32`.  The default is the machine the compiler runs on |
| `-march=cpu`, `-mcpu=cpu` | The CPU, such as `znver4`.  `native` is the machine the compiler runs on, with all of its features.  It is the default without `--target`, when LLVM knows the CPU, as it does for x86 and most AArch64.  `generic` makes code that runs on any CPU of the target, for programs that are run elsewhere |
| `-mattr=features` | Target features, such as `+avx2,-sse4.1` |
| `--no-trap-messages` | A precondition violation stops the program without printing what it was and where (see [Errors](errors.md#errors)), which makes the program smaller |
| `--warn-spills`, `--warn-spills=loops`, `--warn-spills=all` | Warns when LLVM's register allocator spills registers in user functions.  `loops` (the default) reports spills inside loops; `all` also reports function-level spills.  Requires `-O1` or higher and machine-code output (not `--emit-llvm`) |
| `--stack-limit=bytes` | The most bytes one variable or temporary can have on the stack; more is a compile error.  The default is 65536, and 0 is no limit |
| `--const-eval-limit=seconds` | The longest working out one constant while compiling can take; more is a compile error.  The default is 10 |
| `--sanitize=address`, `--sanitize=thread` | Checks the program as it runs with [AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html) or [ThreadSanitizer](https://clang.llvm.org/docs/ThreadSanitizer.html).  Only one at a time.  It is linked with `clang` unless `--linker` says otherwise, and with a sanitized runtime library, which a compiler built with clang has.  If a report is not printed, unset `DEBUGINFOD_URLS`, which can crash `llvm-symbolizer` |
| `--linker=program` | Links with `program` instead of `cc` |
| `-I dir` | Also searches `dir` for [libraries](classes-and-modules.md#libraries) to `import` |
| `--std-dir dir`, `--std-dir=dir` | Reads the prelude and the [standard libraries](classes-and-modules.md#standard-library) from `dir/prelude` and `dir/std`, which replace those that come with the compiler.  `dir/prelude/prelude.txt` lists the prelude's files, and the libraries are the `.bas` files and directories in `dir/std` |
| `--embed-dir dir`, `--embed-dir=dir` | Also searches `dir` for files read by `std.compile.read_file` (repeatable) |
| `--embed-no-absolute` | Rejects absolute paths in `std.compile.read_file` |
| `-L dir` | Also searches `dir` for `lib` libraries |
| `-l name` | Also links with a library |
| `-Wl,args`, `-Xlinker arg` | Passes arguments to the linker, as with `cc`, e.g. `-Wl,-rpath,./lib` |
| `--shared-runtime` | Uses the shared utf8proc and runtime libraries that come with the compiler, instead of putting what is needed of them in the program |
| `--allow-reserved` | Allows user code to declare compiler intrinsics and use `__`-prefixed names (intended for testing) |
| `--ast` | Prints the syntax tree as JSON |

* Linking adds a library for each `lib` a program uses, and utf8proc and the runtime library when it needs them.  Those two are linked statically, so the executable runs without them.  With `--shared-runtime` it finds them where they are for the compiler instead (see [Installing](#installing))
* `-l`, `-Wl,` and `-Xlinker` are passed on in the order they are given, before the libraries the program uses.  They have no effect when nothing is linked, e.g. with `-S`
* Source without a `Main` is a library, which cannot be linked yet, so it needs `-c`, `-S` or `--emit-llvm`
* An error says where it is, as `file:line:column`, followed by the line of source.  The column is known for errors in the syntax, and marked with `^`; other errors give the line of the statement.  The compiler stops at the first error and exits with 1.  Warnings are written the same way, and compiling goes on
  ```
  hello.bas:2:13: error: Unexpected token in expression
   2 | 	var x = 1 +
     | 	           ^
  ```
* A program that stops at a [precondition violation](errors.md#errors), or with an error that nothing catches, whatever its arguments and input are gives a warning with its line, e.g. `orders.bas:8: warning: the program always stops at a precondition violation: division by zero`
  * It is found after optimizing, so more is seen with `-O2` than with `-O0`, where a variable's value or what a function does with its arguments is not known
  * There is no warning when the program might not get there: when it can end in another way, has a loop that is not known to end, uses tasks, or calls a `lib` function of its own first.  C functions that the library itself uses are known to return
  * Without the messages of violations (`--no-trap-messages`) it does not say which one
* `-g` adds debug information, so that the program can be run in a debugger such as gdb or lldb, stopping on lines of its source and of the prelude, and showing the calls that led there and the values of variables and parameters
  * Debuggers know no Basically, so values are shown, and written in expressions, as C structs: `p.x` is a member.  A `String`'s text is `name.store.text` for up to 22 units, and `(char *)name.store.heap.memory` for more.  An array is its `elements`, `size` and `capacity`, so `values.elements[0]@values.size` shows all of its elements
  * A member function is shown as `Class::Function`, and `self` is the object
  * gdb's `disassemble /s` shows each source line with the instructions made for it, as `-S -g` does
  * The debugger finds `hello.debug` from the program, which names it, when the two are in the same directory.  So the program can be shipped without it.  On Windows it will be a `.pdb` file, which is not implemented yet

## Building from Source

### Requirements
* **CMake** 4.4 or newer
* **C++26 compiler** (e.g., Clang 19+ / 22 or GCC 15+)
* **C compiler (`cc`)** — required at build time and at runtime to link compiled Basically executables
* **LLVM** — developed with **LLVM 22** (older versions such as LLVM 21 may also work). Requires LLVM development headers, CMake package files (`LLVMConfig.cmake`), target backends, and `lli` (used by the test suite)
* **Git** — used by CMake `FetchContent` to download `utf8proc` (`v2.12.0`) and, if not already installed, `daw-header-libraries` (`v2`)
* **Threads** (e.g., `pthreads` on Linux)
* **Optional:**
  * `gdb` — enables the `debugger` test in CTest
  * Static archives (`libz.a`, `libzstd.a`) — required when configuring with `-DBASICALLY_STATIC_LIBS=ON` (see [packaging.md](../packaging.md))

A [`vcpkg.json`](../vcpkg.json) manifest is included with the compiler's CMake/vcpkg dependencies (`llvm`, `daw-header-libraries`, `zlib`, `zstd`), though using a system LLVM installation is typically much faster than building LLVM from source via vcpkg. `utf8proc` is always fetched and compiled from source by CMake so both static and shared variants can be built with the required visibility and section flags.

### Configure, Build, and Test
```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

Useful CMake options:
* `-DLLVM_DIR=/path/to/lib/cmake/llvm` — select a specific LLVM installation
* `-DBASICALLY_DEFAULT_PRELUDE_DIR=/path/to/prelude` — where a compiler that is not installed reads the prelude from (default `lib/prelude` of the source).  The standard libraries are read from `std` beside it.  An installed compiler uses its own `lib/basically`
* `-DBASICALLY_USE_CLANG_MODULES=ON|OFF` — use Clang implicit modules when available (default `ON`, falls back to PCH)
* `-DBASICALLY_USE_PCH=ON|OFF` — use precompiled headers when Clang modules are not used (default `ON`)
* `-DBASICALLY_GENERIC_X64=ON` / `-DBASICALLY_STATIC_LIBS=ON` — see [packaging.md](../packaging.md)

## Installing
`cmake --install build --prefix /opt/basically` copies what the compiler needs out of its build directory.  Add `--strip` to leave out the compiler's own debug information.  For building redistributable packages with CPack, see [packaging.md](../packaging.md).

| File | Use |
|------|-----|
| `bin/basically` | The compiler |
| `lib/basically/*.a` | utf8proc and the runtime library, which are linked into programs |
| `lib/basically/*.so` | utf8proc and the runtime library, for working out constants while compiling and for `--shared-runtime` |
| `lib/basically/prelude`, `lib/basically/std` | The source of the prelude and of the [libraries that come with the compiler](classes-and-modules.md#standard-library), which the compiler reads, as do debuggers |
| `lib/basically/libraries` | Not made by installing.  [Libraries](classes-and-modules.md#libraries) put here can be imported by any program |
| `share/doc/basically` | `readme.md`, `doc/`, `licenses/`, and `LICENSE` |
| `share/basically` | `examples/` and `tests/` |

* The compiler finds `lib/basically` from where it is itself, so the directory that `bin` and `lib` are in can be moved or renamed.  A symbolic link to the compiler works too
* Linking a program needs a C compiler, `cc`, on the machine
* A program linked with `--shared-runtime` stops working when the directory is moved, as does finding the prelude's source when debugging one compiled before
