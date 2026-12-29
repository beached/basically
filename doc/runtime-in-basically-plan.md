# Moving `basically_runtime` from C++ to Basically

**Status:** Phase 1 complete (`basically_allocation`, `basically_time`, and `basically_files` moved out of C++). Phase 2 is done: sanitizers, atomics, global and thread-local words, and moving a `T` to and from a `Handle`. Phase 3 is done: leap seconds and time zones. Phase 4 has started: `time_after` and signals are ported.

**Falling back (decided 2026-12-29):** from Phase 4, when a section is ported its C++ stays in the runtime, and the old `declare` lines stay commented out in the `.bas` file, until testing is clear. Both are then removed, as they have been for `time_after` and signals.

## 1. Goal

Compiled Basically programs currently link `basically_runtime` (`libbasically_runtime.a` / `libbasically_runtime.so`), a C++20 static/shared library in `runtime/`. Whenever a compiled program references *any* symbol from `basically_runtime`, [emit.cpp](../src/daw/basically/emit.cpp) also links the host C++ standard library (`libstdc++` or `libc++`) and `-pthread`.

Moving these runtime functions into Basically (calling OS/C APIs directly where needed) has three benefits:

1. **No C++ runtime dependency** in compiled Basically binaries—only `libc`, `-lm`, `utf8proc` (when using Unicode text), and `-pthread` (only when using concurrency).
2. **Better code generation**: generic runtime structures (like channel rings) can be specialized for `T` instead of crossing a `void *` / `memcpy` FFI boundary, and target constants can be folded at compile time.
3. **Dogfooding**: the standard library exercises Basically's own FFI, `unsafe`, and systems programming facilities.

The C++ is not only replaced by calls to the OS. **The abstractions it provided are written in Basically**: what the runtime got from the C++ standard library or daw-header-libraries (a memory mapping, a mutex, a thread) becomes a type in the prelude or `lib/std`, which owns its resource and is moved rather than copied. Only that type knows how systems differ, and features are built on the type, not on the OS calls.

| Type | Replaces | Used by | Phase |
|---|---|---|---|
| `__MemoryMap` (done) | `daw::filesystem::memory_mapped_file_t` | `std.io.MappedFile` | 1 |
| Mutex, condition variable | `std::mutex`, `std::condition_variable` | time zone caches, channels, tasks, signals | 3 |
| Atomic | `std::atomic` | caches, channels, tokens, tasks, signals | 2 |
| Thread, thread-local word | `std::thread`, `thread_local` | thread pool, signal dispatcher | 4 |
| Lazy process-wide value | function-local `static` | caches, scheduler, pool, signal registry | 3 |

The names beyond `__MemoryMap`, and which of these become public `std` types, are not decided.

### Platform layering

What differs between operating systems is under `std.platform`, and the types above are built on it:

```
features            std.io.MappedFile, std.task, channels, signals, time zones
abstractions        __MemoryMap, mutex, condition variable, thread, atomic
std.platform        posix          open, mmap, munmap, clock_gettime, pthread_*
                    linux, macos   only what differs from posix: errno's location, clock ids
                    windows        CreateFileA, CreateFileMappingA, MapViewOfFile, SRWLOCK, ...
```

* **Internal**: these are raw, `unsafe` bindings for the standard library, so their signatures can change. A program that needs an OS call declares it itself.
* **The same functions on each side**: where `posix` and `windows` do the same job, such as `map_file` and `unmap_file`, the names and signatures match. An abstraction only picks one, and holds no flags, error codes or struct layouts.
* **Choosing**: `when std.target.os = "windows"` in the method that needs it. `when` cannot be at namespace level yet, so there is no single `std.platform.current` alias.
* **Other targets**: a `declare` that nothing uses is not linked, so the Windows ones do no harm on Linux, and their callers are still type-checked there.
* **Kinds of memory mapping**: `__MemoryMap` is for files only (`mmap` of a descriptor, `CreateFileMapping` + `MapViewOfFile`). Pages of memory (`MAP_ANONYMOUS`, `VirtualAlloc`), if ever needed, would be a separate type.
* **Windows paths**: `CreateFileA` reads a path in the ANSI code page, so a UTF-8 path that is not ASCII can fail. `std.platform.windows` should convert to UTF-16 and call `CreateFileW`.

The layer is `lib/prelude/platform.bas`. It has what `__MemoryMap`, the clocks and `errno` need; the rest of the prelude's C calls are still declared where they are used.

## 2. Current C++ Runtime Inventory (37 exported functions)

| File | Exports | Consumers | Main C++ dependency |
|---|---:|---|---|
| `runtime/basically_tasks.cpp` | 37 | `lib/std/task.bas`, `lib/std/channel.bas`, `lib/std/signal.bas`, `lib/std/time.bas` (`sleep`), compiler (`intrinsics.cpp`, `generate_code.cpp`) | `std::atomic`, `std::mutex`, `std::condition_variable`, `std::thread`, `thread_local` |

Non-C++ C libraries (`libc`, `-lm`, and `utf8proc`) are outside the scope of this plan.

### Platform support today

Only Linux and macOS can link compiled programs. Windows programs reference `dprintf`, `writev` and `aligned_alloc`, which MSVC does not have. On 32-bit targets the prelude declares C's `size_t` and `off_t` as 64-bit, so file I/O is wrong there, and `i386` does not compile (`Unexpected layout of the prelude's String`). Neither is part of this plan, and Windows code written for it can only be checked as far as compiling an object file.

## 3. Guiding Constraints

* **Preserve "no user-facing global variables"**: Basically intentionally forbids mutable globals in user code ([language.md](language.md)). Any internal static or `thread_local` storage needed by the runtime must be gated behind `ast::is_system( f.file )` intrinsics (the same restriction used for `task_*` and `channel_*`).
* **Don't lose checking**: Basically code is not instrumented by any sanitizer today, so code moved out of C++ loses whatever a sanitizer could have found in it. Instrumentation comes first in Phase 2. There is no ThreadSanitizer build of the C++ runtime either: its targets strip the project's options, and `BASICALLY_USE_SANITIZERS` is AddressSanitizer and UndefinedBehaviorSanitizer only.
* **Use `pthread` sync primitives on POSIX**: ThreadSanitizer understands `pthread_mutex`/`pthread_cond` and LLVM atomics, but not raw `futex` syscalls, nor C11 `<threads.h>`: a small C program using `mtx_t` crashed under it, where the `pthread` one ran clean.
* **Compile-time evaluation**: constants may call `basically_runtime` but no other `lib`. A function moved to `libc` can no longer be used in a `const` unless the compiler allows it.
* **Incremental retirement**: Each phase independently removes C++ files from `runtime/`. A program drops `libstdc++` / `-pthread` once nothing it uses is left in `basically_runtime`.

## 4. Phased Migration Plan

### Phase 1: Immediate moves (done)

1. **`basically_malloc_alignment` → compiler target constant**: 16 on 64-bit targets, 8 on 32-bit, from LLVM `DataLayout`.
2. **Clocks → `lib/std/time.bas`**: `clock_gettime` on Linux and macOS (`__clock_gettime64` on the 32-bit Linux targets whose `time_t` is a `long`), `QueryPerformanceCounter` and `GetSystemTimePreciseAsFileTime` on Windows. On macOS the monotonic clock is `CLOCK_MONOTONIC_RAW`, the one `std::chrono::steady_clock` uses, as the task runtime still waits until times from `std.time`.
3. **File mapping → `lib/prelude/files.bas`**: the `__MemoryMap` class, which `std.io.MappedFile` holds. Under it, `std.platform` uses POSIX `open`, `read`, `lseek`, `mmap` and `munmap`, and `CreateFileA`, `CreateFileMappingA` and `MapViewOfFile` on Windows.

Programs that only use array alignment, the clocks and durations, or `std.io.MappedFile` no longer link `basically_runtime`, `libstdc++` or `-pthread`. `std.time.sleep`, UTC and leap seconds, and time zones still do.

### Phase 2: Internal runtime primitives

Nothing moves out of C++ here. All primitives are `ast::is_system` only, apart from the sanitizer option. Each step lands with its own tests, in this order.

1. **Sanitizer instrumentation** (done):
   * `--sanitize=address` and `--sanitize=thread`, which cannot be combined, or used with `--shared-runtime`.
   * `emit.cpp` gives each function `sanitize_address` or `sanitize_thread`, and runs LLVM's pass after the optimization pipeline. Sanitized programs are linked with `clang`, as the default linker, `cc`, can be gcc.
   * `basically_runtime` is also built as `libbasically_runtime_asan.a` and `libbasically_runtime_tsan.a`, when it is built with clang. ThreadSanitizer cannot see the atomics of C++ that is not instrumented: linking the runtime as built for programs gave 1 to 26 false "data race" reports on each channel and task program tried.
   * Tests: `asan.out_of_bounds` and `tsan.data_race` plant one fault each, and every task, channel and signal program that runs to an exit has an `asan.` and a `tsan.` test.
   * With `DEBUGINFOD_URLS` set, `llvm-symbolizer` crashed and the report was lost, so the tests clear it.
   * For planted faults: the optimizer removes accesses whose results are not used, and ThreadSanitizer only sees a race between two threads whose accesses nothing orders, the runtime's own locks included. The race test exchanges values between its writes for that reason.
   * Allocations go through `malloc`, `aligned_alloc`, `realloc` and `free`, which the sanitizers already replace. Inline `asm` and `std.sys.syscall` are not seen by them.
2. **LLVM atomic intrinsics** (done, in `lib/prelude/atomics.bas`):
   * Load, store, exchange, strong and weak compare-exchange and fetch add/sub/or, on integers of up to 64 bits and `Handle` (no fetch on a `Handle`), as LLVM atomic IR.
   * Two forms: `__AtomicLoad` and so on for a variable, member or element, and `__AtomicLoadAt` and so on at a `Handle`, for the words of step 3. `__Atomic( of T )` is a value with these as methods.
   * Loads take a `__LoadOrder`, stores a `__StoreOrder` and the rest a `__MemoryOrder`, so an order that does not fit cannot be written. Compare-exchange takes a `__MemoryOrder` for success and a `__LoadOrder` for failure.
   * The order is read where the intrinsic is called, so that no version of a function per order is needed. One that is not known when compiling is `seq_cst`, which is only ever stronger.
   * **Meant for unsafe user code later.** The `__Atomic...` functions are unsafe operations, on a variable as well. The methods of `__Atomic( of T )` are `unsafe function`s, which by the language's rules any code can call. Giving them out is then a matter of dropping the `__` and documenting them; the first decision then is whether tasks may share an `__Atomic`.
   * There are no fences, fetch and/xor, or 128-bit atomics.
3. **Internal static and thread-local words** (done):
   * `declare function name intrinsic "global_slot" ( ) as Handle`, or `"tls_slot"`, gives the address of one zero-initialized pointer-sized word. Each declaration has a word of its own, named by it, so there is no name argument.
   * One word is enough: larger state is allocated and published with `atomic_cmpxchg`. A mutex cannot be a zeroed global in any case, as macOS's `PTHREAD_MUTEX_INITIALIZER` is not all zeros.
   * Each program and each shared library has its own, as each has its own copy of the static runtime today.
   * Both are for the standard library only, and unsafe operations: a word is shared by everything in the program, or by the thread, and nothing checks what is done with it.
   * A `const` cannot use one. This also keeps thread-local storage out of the JIT that works out constants.
   * **For the task port:** a thread-local word belongs to the thread, not the task. `std.task.wait` can run a task on the waiting thread, so a current-task word has to be saved and restored around each task, as the C++ runtime does.
4. **Moving a `T` to and from a `Handle`** (done): `__MoveToHandle( at, value )` and `__MoveFromHandle( T, at )`, unsafe, with the compiler's existing object moves. A variable that is not used again is moved in, and otherwise copied, which for a class that cannot be copied is a compile error. The caller provides the memory, of `std.refl.sizeof( T )` bytes aligned to `std.refl.alignof( T )`, and moves each value out once.

A function's address, for `sigaction`, moves to Phase 4, where it can be tested against its use. `pthread_create` can already take a `cfunction` parameter, and the compiler already generates the task entry functions.

### Phase 3: Port data-heavy runtime modules (`leap_seconds` & `time_zone`)

A `const` refuses time zones and leap seconds, as it does every `lib` call: they are data of the machine that compiles, and change. Nothing about compile-time evaluation needs to change for the port.

No mutex is needed. Zones and the leap second list are never changed or removed once loaded, so they go in an append-only list published with compare-and-swap. Reading one in shared memory needs a new primitive, a read-only borrow at a `Handle`.

Steps:
1. (done) The borrow, `__BorrowAt( T, at, count )`, a read-only view of any type for the standard library. On it, an append-only list in `lib/prelude/published.bas`: `__ListFirst`, `__ListNext`, `__ListValue`, `__ListNode`, `__ListPush` and `__ListDiscard`, on a head word that starts as null.
2. A baseline from the C++: every zone's changes, offsets and abbreviations over a wide range of years, and the leap seconds.
3. (done) Leap seconds are in `lib/std/time.bas`, and `basically_leap_seconds.cpp` is deleted. Their output matched the C++'s, with the system's list, with none, and with one that has a later leap second.
4. (done) Zones are in `lib/std/time_zone.bas`, and `basically_time_zone.cpp` is deleted. What `std.platform` gained: `getenv`, `readlink` and directory reading.
5. (done) The output matched the C++'s for every zone from 1800 to 2200, and for 3,984 damaged files. A damaged abbreviation that is not UTF-8, which stopped a program before, is now read with U+FFFD. Tasks loading zones together are tested under TSan and ASan.

Linux and macOS only. Windows, which the C++ serves with `std::chrono`, is left for later, as its programs cannot link today.

For Windows later: [MSVC's STL](https://devblogs.microsoft.com/cppblog/cpp20s-extensions-to-chrono-available-in-visual-studio-2019-version-16-10/) takes time zones from the ICU that ships with Windows 10 19H1 and later, not from zone files, and finds new leap seconds in the registry. ICU's data differs from IANA's in places, so abbreviations in particular need checking. Until then, Windows has only the built-in leap second list. Windows versions without that ICU are not supported.

**`basically_time_zone.cpp` (6 functions) → `lib/std/time_zone.bas`**
   * Port the RFC 9636 TZif binary parser and POSIX TZ rule evaluator directly into Basically, using `libc` `opendir`/`readdir`/`readlink`/`getenv` and the append-only cache.
   * Eliminates the `copy_text` FFI buffer copies between C++ `std::string` and Basically `Char8[]`.

### Phase 4: Port concurrency and OS signals (`tasks`, `channels`, `signals`)

Add an internal `lib/std/__sync.bas` with the thread, mutex and condition variable types of section 1, over OS threads and synchronization (`pthread_create`, `pthread_detach`, `pthread_mutex_*`, `pthread_cond_*` with `CLOCK_MONOTONIC`, `sysconf(_SC_NPROCESSORS_ONLN)` on POSIX; `CreateThread`, `SRWLOCK`, `CONDITION_VARIABLE` on Windows), then port in four testable steps:

**Compiler preparation:**
* (done) The compiler calls no task or channel function itself, apart from turning on deadlock detection in `Main`. Its intrinsics do only what depends on types: `task_layout`, `task_move_in` and `task_take`, and `channel_layout`, `channel_offer`, `channel_offered`, `channel_slot` and `channel_received`. `lib/std/task.bas` and `channel.bas` make the calls, so porting them is library code, and going back is the `declare` lines.
* (done) `call_task_entry` calls the C function pointer that runs a task.
* (done) `is_program` says whether there is a `Main`, so the Basically code turns deadlock detection on itself, on the main thread. The compiler's call of `basically_deadlocks_detect` only happens while the C++ is in use.

**Ported (2026-12-29), C++ still kept:** steps 6 to 8 are in `lib/std/task_runtime.bas`, one file as their structures are shared. It follows the C++ closely; channels still copy bytes. To go back, uncomment the `declare` lines in `task.bas`, `channel.bas`, `time.bas` and `signal.bas` and remove their `import std.task_runtime` lines. POSIX only: Windows is not ported. Remaining: remove the C++ and its `declare` lines, `needs_cxx`, the compiler's call of `basically_deadlocks_detect`, and `--shared-runtime`'s use of the runtime library.

Tasks, tokens, channels and deadlock detection share their structures, so steps 6 to 8 switch over together.

6. **Channels (`basically_channel_*`, 13 functions) → `lib/std/channel.bas`**
   * Port the Vyukov lock-free MPMC ring directly as generic Basically code using Phase 2 atomics and per-channel slow-path mutex/CVs.
   * Specializing the ring on `T` eliminates cross-TU `memcpy` for `16`/`24`/`32`-byte descriptors (`String`, dynamic arrays) and shrinks compiler channel intrinsics to typed move/placement helpers.
7. **Tokens & timed sleeps (`basically_token_*`, 7 functions; `time_after` is done) → `lib/std/task.bas`**
   * Atomic refcounted token tree and sleeper `meeting_place`.
8. **Thread pool, task waits & deadlock detection (`basically_task_*`, `basically_deadlocks_detect`, 14 functions) → `lib/std/task.bas`**
   * Worker pool, replacement-thread spawning outside locks, intrusive global waiter list in a `global_slot`, TLS state in `tls_slot`, and `check_locked` / `report_deadlock`.
   * Update `src/daw/basically/generate_code.cpp` to emit a call to the Basically deadlock-enable hook at `main` entry.
9. **Signals: done**, in `lib/std/signal.bas`.
   * The handler is installed with C's `signal`, which takes a `cfunction`, so no function address or `struct sigaction` layout is needed. `sigaction` only reads what was there before, whose handler is at offset 0 on Linux and macOS, and puts it back.
   * Until tasks are ported it uses three bridges in the task C++: `basically_wait_for_word`, `basically_wake_waiters` and `basically_cancelled_externally`.
   * On arm64 macOS `fcntl` is called through a nine-parameter declare. Signals have not been run on macOS.
10. **Retire `basically_runtime`**
    * Remove `libbasically_runtime` and `needs_cxx` (`libstdc++`/`libc++`) linking from `src/daw/basically/emit.cpp` (keeping `-pthread` only when concurrency is used) and migrate `tests/runtime/task_waits.cpp` cases to Basically white-box tests.

## 5. Verification

* Every phase must keep the full `ctest` suite passing (both JIT/program and native builds).
* Verify with `ldd` / `readelf -d` (or `otool -L` on macOS) that binaries using only Phase 1 features (array alignment, the clocks of `std.time`, `std.io.MappedFile`) no longer depend on `libstdc++`/`libc++` or `libpthread`.
* Run the ported code of Phases 3–4 under Phase 2's ThreadSanitizer and AddressSanitizer options.
