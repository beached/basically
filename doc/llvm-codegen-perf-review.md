# LLVM Codegen Performance Review

This document summarizes concrete opportunities to improve runtime performance, code size, and register allocation in how `basically` generates LLVM IR and configures the LLVM backend.

The sections from 1 on are the review as written. Where checking them against the code or LLVM found otherwise, the Status section says so, and it is the one to go by.

---

## Status

Last updated 2027-01-02.

| Item                                     | Status                                                       |
|------------------------------------------|--------------------------------------------------------------|
| 1. `inbounds` GEPs                       | Done                                                         |
| 2. `nsw`/`nuw` loop counters             | Done                                                         |
| 3. Lifetime markers                      | Not done.  Smaller gain than described                       |
| 4. `free(NULL)`                          | Not done.  Small gain                                        |
| 5. TBAA                                  | Done.  View fields differently: the recommendation is unsafe |
| 6a. `ALIGN(N)` parameters                | Not done.  Small gain                                        |
| 6b. Array helper attributes              | Not done                                                     |
| 6c. `NoReturn` violation reports         | Done                                                         |
| 6d. `call-inline-cost`, markers          | Rejected.  Wrong                                             |
| 7. `calloc`                              | Rejected.  LLVM already does it                              |
| 8a. IPRA                                 | Not done.  Needs measuring                                   |
| 8b. Calling conventions after optimizing | Rejected                                                     |
| 8c. PIE level                            | Rejected                                                     |

### Unsafe

- **5, view `data`/`count` as `"array field"` or a new `"view field"` tag.**  A view's `__count` and `__target` are ordinary class members (`lib/prelude/optional.bas`).  `__count = __count - 1` is a member store, tagged `"number"`. A load of the same memory under another tag would tell LLVM that the two cannot alias, so it could use a count from before the store. The count is tagged `"number"` instead, and the pointer is not tagged. Any tag for a field has to be used by every access of it.
- **5, element reads through a view call (`ASTNodeExpressionIndex`, the unaligned path).**  Left untagged, as the review cautions for byte-level accesses. No unsound case was shown.

### What 5 tags

- `"array field"`: the extents of a multidimensional array, in `array_extent`, `store_extents` and `.size( dimension )`.
- `"number"`: element reads, SIMD loads and stores (`mark_number` now looks at a vector's lane type), and a view's count in the SIMD paths. Scalar stores already had it.

This relies on no numeric access touching an array's header. Only unsafe code that reads or writes a header as numbers could, which scalar stores already assumed it does not.

### Rejected or overstated

- **3:** LLVM's inliner already adds lifetime markers for the locals of inlined functions, so the gain is only for a function's own. A missed exit path or a view that outlives its temporary would miscompile.
- **4:** `free(NULL)` is cheap, and only on cleanup paths.
- **6a:** the weaker `align` is sound. Only classes of 16 bytes or less are passed in registers, so the local slot half hardly matters.
- **6d:** `call-inline-cost` is a real attribute that LLVM 21 reads. The command line always sets `on_certain_violation`, so removing markers earlier when it is not set changes nothing.
- **7:** at `-O2`, `Int64[n]` and `Float64[n]` already become `calloc`.
- **8b:** functions are `fastcc` before optimizing, so the clones that passes make keep it.
- **8c:** it does not make symbols `dso_local`. At most it changes how the one thread-local variable is read, which the linker usually relaxes anyway.

### Results

`-O3`, x86-64 (i7-1185G7), single core programs pinned to one core, medians in milliseconds.

**1, 2 and 6c together** (15 runs; `mandelbrot_tasks` is wall time of 9 runs on all cores). All 2249 tests pass.

| Program          | Before |  After | Change |
|------------------|-------:|-------:|-------:|
| sieve            |  300.3 |  296.9 |  -1.1% |
| matmul           |  906.0 |  907.1 |  +0.1% |
| sort             |  615.8 |  615.9 |   0.0% |
| strings          | 1553.4 | 1607.3 |  +3.5% |
| mandelbrot       |  509.9 |  506.3 |  -0.7% |
| mandelbrot_tasks |  561.7 |  564.2 |  +0.5% |
| twitter          |  237.1 |  237.2 |   0.0% |
| canada           | 2065.0 | 2049.4 |  -0.8% |

Instruction counts match to within 0.01% for the single core programs, so there is no speedup. Machine code is 0.1-1.1% smaller. Two reruns of 40 put `strings` at about 1.5% slower, spread over its functions, likely code layout (not proven). Since a violation report now traps itself, a debugger should stop inside `basically.violation`, one frame below the failing line.

**5, TBAA** (15 runs, against the build with 1, 2 and 6c). All 2249 tests pass.

With inlining, the machine code of all the benchmark programs is byte for byte the same. Their arrays are locals, so LLVM already knows that the `malloc` buffers are not the headers.

With `-fno-inline`, only `axpy` differs: SIMD loads and stores through the arrays of an object, in a method.

| `axpy`, `-fno-inline`   | Before | After | Change |
|-------------------------|-------:|------:|-------:|
| Time (ms)               | 1321.6 | 998.3 | -24.5% |
| Instructions (billions) |   18.4 |  12.3 | -33.3% |

The sizes and storage pointers are now read once before the loop, not on every iteration. So it helps where a function cannot see where its arrays came from, as with a function too large to inline.

---

## 1. Missing `inbounds` on Array, View, and String GEPs

### Locations

- `element_at`: `src/daw/basically/generate_code/arrays.cpp:218-222`
- `lanes_address`: `src/daw/basically/generate_code/arrays.cpp:266`
- `load_partial_lanes`: `src/daw/basically/generate_code/arrays.cpp:310`
- `units_of`: `src/daw/basically/generate_code/arrays.cpp:612-621`
- `known_string_size`: `src/daw/basically/generate_code/arrays.cpp:637-660`
- `extent_address`: `src/daw/basically/generate_code/arrays.cpp:895-901`
- Vector lane indexing / `BitView` byte offset: `src/daw/basically/generate_code/objects.cpp:360`, `src/daw/basically/generate_code/objects.cpp:605`

### Problem

These helpers use `CreateGEP` / `CreateConstGEP1_64` rather than `CreateInBoundsGEP` / `CreateConstInBoundsGEP1_64`. Without `inbounds`, LLVM must assume pointer arithmetic can wrap around the address space, which weakens:

- **SCEV** (loop trip counts, induction variable analysis, bounds-check elimination)
- **BasicAA / LICM / GVN** (proving pointers derived from a `noalias` or stack object stay within that object and cannot wrap to alias another)
- **Loop Vectorizer & LSR** (proving contiguous non-wrapping memory accesses)

### Soundness

Every call site is either bounds-checked (`index < size`), iterates `0..size`, accesses fixed offsets inside a `String` object, or computes a one-past-the-end / 0-offset pointer (`terminate` at `size` when `capacity > 0` where `capacity + 1` bytes are allocated; `slice_elements` where `start <= size`, and offset `0` on `null` is valid for `inbounds` in LLVM IR).

### Recommendation

Switch these GEPs to `CreateInBoundsGEP` / `CreateConstInBoundsGEP1_64`.

---

## 2. Missing `nsw`/`nuw` on Compiler-Generated Loop Induction Variables

### Locations

- `for_range`: `src/daw/basically/generate_code/arrays.cpp:852-861` (`i + 1`, `i - 1`)
- `ASTNodeStatementLoopForEach::generate_code`: `src/daw/basically/generate_code/statement_loop_for_each.cpp:95-97` (`index + 1`)

### Problem

Both loops increment/decrement their `i64` induction variables with plain `CreateAdd` / `CreateSub`.

- In `for_range`, `i < end` (signed) before `i + 1` and `i > begin` (signed) before `i - 1`, so signed overflow is impossible (`nsw`).
- In `FOREACH`, `n` starts at `0`, `size` is marked non-negative (`[0, 2^63)`), and the loop only executes when `n < size`, so `n + 1` cannot signed- or unsigned-overflow (`nsw` + `nuw`).

### Recommendation

Use `CreateNSWAdd` / `CreateNSWSub` in `for_range` and `CreateAdd(..., /*HasNUW=*/true, /*HasNSW=*/true)` in `FOREACH`. This lets SCEV form `<nsw><nuw>` `AddRecExpr`s, unlocking trip-count computation, bounds-check elimination, and auto-vectorization.

---

## 3. Missing `llvm.lifetime.start` / `llvm.lifetime.end` on Temporaries and Scoped Locals

### Locations

- Currently only emitted for `TRY` error slots in `src/daw/basically/generate_code/statement_try.cpp:139, 250`.
- All other `create_local` allocations (`object_temporary`, `call_with` result/owned slots, `expression_assignment.cpp` `assigned`, `class_element`, `load_partial.buf`, contract `old` slots, and `ASTNodeStatementVar` locals) are hoisted to the function entry block without lifetime markers.

### Problem

Without lifetime markers, LLVM assumes every stack allocation in a function is live from entry to exit—across sequential statements, mutually exclusive `IF`/`SWITCH` branches, and inlined callees. This:

- Prevents **`StackColoring`** from overlapping non-concurrent stack slots, inflating stack frames, hurting D-cache locality, and triggering `probe-stack` (`inline-asm` stack-clash probes, enabled by default in `emit.cpp:866`) earlier.
- Prevents **DSE** and **`MemCpyOpt`** from eliminating dead stores/copies into temporaries and locals at scope exit.

### Recommendation

Emit `CreateLifetimeStart` when a temporary or scoped local is initialized and `CreateLifetimeEnd` in `flush_temporaries` / `emit_cleanups` (and on all exit paths before `return` / `break` / `continue` / `propagate`).

---

## 4. `free_elements` Unconditionally Calls `free(nullptr)` for Empty/Borrowed Arrays

### Location

- `free_elements`: `src/daw/basically/generate_code/arrays.cpp:814-823`

### Problem

```cpp
auto *owned = builder.CreateICmpNE(
  capacity, llvm::ConstantInt::get( capacity->getType( ), 0 ) );
builder.CreateCall(
  free_function( *this ),
  { builder.CreateSelect(
    owned, data, llvm::ConstantPointerNull::get( ptr ) ) } );
```

Every empty or borrowed array (`capacity == 0`, including borrowed `String`/`Char8[]` literals and views) executes a libc `free(NULL)` call at runtime. When `$destroy` is inlined into callers, the unconditional call also clobbers all caller-saved registers and forces spills across the cleanup path.

### Recommendation

Branch on `capacity != 0` and only call `free(data)` in the owned block. When `capacity` is dynamically `0`, the libc call is skipped entirely; when statically `0`, the branch folds away completely.

---

## 5. TBAA Gaps on SIMD, Array Element, Multidimensional, and View Accesses

### Locations

- Array element loads: `src/daw/basically/generate_code/arrays_methods.cpp:416`
- SIMD `load_lanes` / `store_lanes` / `load_partial_lanes` / `load_low_lanes`: `src/daw/basically/generate_code/arrays.cpp:276-415`
- Multidimensional `array_extent` / `store_extents`: `src/daw/basically/generate_code/arrays.cpp:912-926`
- Contiguous view `data` / `count` loads: `src/daw/basically/generate_code/arrays.cpp:249-253`, `src/daw/basically/generate_code/objects.cpp:326-333`

### Problem

`mark_array_field` tags `Data`/`Size`/`Capacity`/`Alignment` with `"array field"`, and `mark_number` tags scalar identifier/member loads and scalar stores with `"number"`. However, array element loads, SIMD vector loads/stores, multidimensional extents, and view header fields have no TBAA metadata.

In particular, an unmarked `store_lanes` into an array can alias the array's `Data`/`Size`/`Capacity` header and force LLVM to reload those fields on every iteration of a hot SIMD loop.

### Recommendation

- Apply `mark_array_field` to `array_extent` / `store_extents` and contiguous view `data` / `count` loads/stores (or a distinct `"view field"` tag).
- Apply `mark_number` to scalar array element loads in `ASTNodeExpressionIndex::generate_code` and to `load_lanes` / `store_lanes` (while being careful that byte-level / `as_bytes` / `read_as` / `write_as` / `unsafe` accesses remain sound with respect to element types).

---

## 6. Parameter & Helper Function Attribute Gaps

### 6a. Over-Aligned `ALIGN(N)` Classes Lose Alignment on Parameters

- **Locations**: `src/daw/basically/generate_code.cpp:984`, `src/daw/basically/generate_code/errors.cpp:693`, `src/daw/basically/generate_code/types_and_abi.cpp:393-401`, `src/daw/basically/generate_code/statement_function_user.cpp:74, 111`.
- **Problem**: Parameter `align` attributes and register-object loads/stores use `layout.getABITypeAlign(pointee)` instead of `llvm::Align(type_align(t))`. Because LLVM struct types do not carry over-alignment (only padding), an `ALIGN(32)` or `ALIGN(64)` class only receives `align 8`/`align 16` in callee signatures, forcing unaligned SIMD loads/stores inside methods.
- **Recommendation**: Use `type_align(t)` when setting parameter `align` attributes and when creating local slots for register-passed `self`/parameters.

### 6b. Array and Fixed-Array Helpers Lack Parameter Attributes

- **Location**: `ensure_object_functions_declared` in `src/daw/basically/generate_code/errors.cpp:718-745`.
- **Problem**: `declare()` is called with `pointee = nullptr` for arrays and fixed arrays, and `$reserve`/`$resize` receive no parameter attributes at all—missing `nonnull`, `noundef`, `align`, `dereferenceable`, `writable`, and `noalias` between `dest`/`src` in `$copy`.
- **Recommendation**: Pass `llvm_type(t)` (with `type_align(t)`) to `declare()` for arrays and fixed arrays, apply the same attributes to `$reserve`/`$resize` arg 0, and mark `$copy` args `NoAlias` (plus `ReadOnly` on arg 1 when `is_deeply_readonly_type(t)`).

### 6c. `basically.violation*` Helpers Are Not `NoReturn` (and Accidentally Get `PreserveMost`)

- **Locations**: `src/daw/basically/generate_code/calls_and_traps.cpp:634-749`, `src/daw/basically/emit.cpp:895-899`.
- **Problem**: `llvm.trap()` is emitted in the caller rather than inside `basically.violation`, `basically.violation.prefixed`, and `basically.violation.numbers`. Because `f.doesNotReturn()` is false, `emit.cpp` assigns them `CallingConv::PreserveMost` (emitting unnecessary register save/restore prologues/epilogues in a function that never returns) and every trap site emits a trailing `ud2`/`brk` after the call.
- **Recommendation**: Emit `llvm.trap()` + `unreachable` inside `basically.violation*` and mark them `llvm::Attribute::NoReturn`. `certain_violation.cpp:116` already recognizes `basically.violation*` directly, so certain-violation analysis remains intact while shrinking every trap block.

### 6d. Non-Existent `"call-inline-cost"="0"` Attribute & Unused Violation Markers

- **Locations**: `src/daw/basically/generate_code/stack_trace.cpp:78, 171`, `src/daw/basically/emit.cpp:160-171`.
- **Problem**:
  1. `"call-inline-cost"="0"` is not a recognized LLVM attribute and is silently ignored by LLVM's inliner.
  2. `throw_marker` and `uncaught_marker` are left in the IR during `optimize()` even when `options.on_certain_violation` is not set, adding call instructions and string-global uses that inflate inline cost and inhibit CFG simplification.
- **Recommendation**: Remove the `"call-inline-cost"` string attribute; when `!options.on_certain_violation`, call `remove_markers(module)` *before* `optimize()` instead of after.

---

## 7. Zero-Initialized Arrays (`T[n]`) Use `malloc` + Store Loop Instead of `calloc`/`memset`

### Location

- `build_array`: `src/daw/basically/generate_code/arrays_functions.cpp:715-731`

### Problem

Default-initializing a non-object array (e.g., `Byte[n]`, `Int64[n]`, `Float64[n]`) calls `allocate_elements` (`malloc`) and then runs a `for_range` loop storing `0` into each element. Because `allocate_elements` has `bytes == 0` / null-check branches and PHIs, LLVM's `LibCallSimplifier` often cannot fold `malloc` + loop-turned-`memset` into `calloc`.

### Recommendation

When `value` is a constant zero (`llvm::Constant::isNullValue()`):

- If `alignment` is statically `0`, allocate with `calloc(count, elem_size)` (or `calloc(bytes + 1, 1)` for `Char8[]`), which allows the OS to supply zero pages lazily for large arrays without faulting/zeroing physical memory.
- Otherwise (over-aligned), emit `CreateMemSet` directly instead of a `for_range` store loop.

---

## 8. Whole-Program Backend Options in `emit.cpp`

### 8a. Interprocedural Register Allocation (`EnableIPRA`)

- **Location**: `make_machine` in `src/daw/basically/emit.cpp:673-683`.
- **Opportunity**: Because `basically` compiles the entire program into a single LLVM module with `InternalLinkage` and `fastcc`, setting `target_options.EnableIPRA = true` at `-O2`/`-O3` allows LLVM's `RegUsageInfoPropagation` to propagate exact per-function clobbered register sets across non-inlined internal calls, directly reducing caller-saved register spills.

### 8b. Calling Conventions Assigned Only Before `optimize()`

- **Location**: `src/daw/basically/emit.cpp:888-906`.
- **Problem**: `fastcc` / `PreserveMost` is assigned only before `optimize()`. Any internal functions created or newly made direct-only/cold by optimization passes (`IPSCCP`, `ArgumentPromotion`, `DeadArgumentElimination`, `FunctionSpecialization`) stay on the C calling convention.
- **Recommendation**: Re-run the local-linkage calling convention assignment pass after `optimize()` as well.

### 8c. Missing `PIELevel` / `PICLevel` on the Module

- **Location**: `src/daw/basically/emit.cpp:679, 789`.
- **Problem**: `make_machine` always uses `llvm::Reloc::PIC_`, but `emit_module` does not set `module->setPIELevel(llvm::PIELevel::Large)` for `OutputKind::Executable` (or `module->setPICLevel(llvm::PICLevel::BigPIC)` for `SharedLibrary`). Setting `PIELevel` for executables allows LLVM to treat external-linkage defined symbols (`main`, `EXPORT FUNCTION`s) as `dso_local` and use PC-relative addressing instead of GOT/PLT indirection.

---

## Suggested Priority Order

1. **Quick, low-risk wins**: `inbounds` GEPs (#1), `nsw`/`nuw` on loop IVs (#2), `free_elements` branch (#4), `type_align` on parameters & array helper attributes (#6a–b), `NoReturn` on `basically.violation*` (#6c), strip markers before `optimize()` when unused (#6d).
2. **Medium effort, high payoff**: `llvm.lifetime.start`/`end` for temporaries and scoped locals (#3), `calloc`/`memset` for zero-initialized arrays (#7), TBAA on SIMD/array/view accesses (#5).
3. **Benchmark & verify**: `EnableIPRA = true` (#8a), post-opt `fastcc`/`PreserveMost` pass (#8b), `setPIELevel`/`setPICLevel` (#8c) — measure with existing benchmarks (`examples/json/*`, `mandelbrot*`) and `--warn-spills`.
