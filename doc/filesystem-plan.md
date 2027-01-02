# Basically — `std.fs` design and implementation plan

**Status:** Design draft for review — revision 4  
**Scope:** Portable native filesystem operations, opaque paths, resource ownership, generic filesystem algorithms, and future providers. Version 1 is a small Linux subset (see below).  
**Target platforms:** Linux/POSIX first, Windows second; macOS and other POSIX targets with appropriate platform-specific implementation.

All Basically declarations and examples below are proposed interfaces, not compiler-validated source. Exact borrowing, mutation, generic, enum and iteration syntax must be reconciled with the current language implementation.

**Naming convention:** All Basically functions, methods, predicates and customization functions use snake_case. Classes, structs, enums and other named types use PascalCase. Type construction uses the PascalCase type name (e.g. Path("file.txt")); this is not a function name. Native FFI symbols retain their exact platform spelling. Enum members and data fields retain their proposed spelling until separately specified.

## Version 1

Version 1 is Linux only and needs no new language features:

| In version 1                                                                                                                           | Later, each area with its own plan where it is large                   |
|----------------------------------------------------------------------------------------------------------------------------------------|------------------------------------------------------------------------|
| Owning Path, both lexical grammars internally                                                                                          | Borrowed path views                                                    |
| FileSystemError                                                                                                                        | Windows and macOS backends                                             |
| Files: open, read, write, positional I/O, seek, resize, sync, close                                                                    | Directory handles and relative operations (§7)                         |
| Metadata: get_info, try_get_info, exists and the type predicates, same_file                                                            | Confined roots (§7.1), providers (§12)                                 |
| Directory listing with entries                                                                                                         | walk, glob, copy, move, remove_tree, write_atomic, temporary resources |
| create_directory, remove_file, remove_file_if_exists, remove_directory, remove_directory_if_exists, rename, replace, current_directory | Links, space information, standard locations, watch, mapping, locking  |
| Application discovery (optional final step if reusable native process support is ready)                                                | Application discovery otherwise; bundle metadata                       |

Sections below describe the whole design. Anything not in the left column is later work. The optional application discovery step must not delay the rest of version 1.

### Decisions

- **Decided: one File type (§6).** std.io.File stays and gains the useful parts of the std.fs design. There is no std.fs.File.
- **Done: std.io throws FileSystemError (§10)**, which is in the prelude.
- **Revision 4:** define logical file-position and buffering invariants, terminal close semantics, append-mode positional I/O restrictions, type-specific conditional removal, directory range states, allocation-free path predicates, and an optional application discovery step.

## 1. Design objectives

- Paths are opaque owning values, not necessarily Unicode text or existing filesystem objects.
- A programmer can use ordinary UTF-8 strings without knowing the native pathname encoding.
- Names returned by the OS must round-trip losslessly, including invalid UTF-8 on POSIX and isolated UTF-16 surrogates on Windows.
- Pure path operations do not access the filesystem.
- Opened files and directories are owning resources with deterministic cleanup.
- Metadata is an observation, not a guarantee that later operations will see the same state.
- Operations that require atomicity or containment must enforce those properties using suitable native primitives, not check-then-act sequences.
- Use Basically's typed error propagation, rather than separate throwing and error-code overloads.
- Integrate with generic `std.io` algorithms and the process/pipe resource model.
- Allow compile-time filesystem customization without mandatory type erasure, virtual dispatch or heap allocation.
- Prefer portable semantics over pretending every native operation has an exact cross-platform equivalent.

### Prior art

| Library                  | Ideas worth adopting                                                                                                  |
|--------------------------|-----------------------------------------------------------------------------------------------------------------------|
| C++ std::filesystem      | Dedicated path abstraction, portable operation vocabulary; avoid implicit path replacement and unclear cache behavior |
| Rust std::path / std::fs | Owned and borrowed paths, lossless OS strings, explicit errors                                                        |
| Python pathlib           | Pure lexical path operations and independent pathname dialects                                                        |
| Go os.Root / io/fs       | Directory-rooted operations and small composable filesystem capabilities                                              |
| C# System.IO             | Discoverable whole-file convenience operations                                                                        |
| Java NIO                 | Alternative filesystem providers                                                                                      |

## 2. Public namespace structure

```text
std.fs
    Path, PathName, PathComponent
    Directory, DirectoryRoot
    DirectoryEntry, DirectoryRange, WalkRange
    FileInfo, FileIdentity, FileType, SpaceInfo
    FileSystemError, OpenOptions, CopyOptions, WalkOptions, RootOptions
    TempFile, TempDirectory
    Native filesystem functions
    Generic filesystem algorithms

std.fs.posix       # Native extensions and FFI
std.fs.windows     # Native extensions and FFI
std.fs.watch       # Change notifications
std.fs.mapping     # Memory mappings
std.fs.locking     # File and region locks
std.fs.memory      # In-memory providers (later)
std.fs.overlay     # Overlay providers (later)
```

| Type           | Responsibility                                                           |
|----------------|--------------------------------------------------------------------------|
| Path           | Owning opaque pathname                                                   |
| PathName       | Owning validated single filename component                               |
| PathComponent  | Name, root, current/parent marker or other grammatical component         |
| std.io.File    | Move-only owning native file handle, in the prelude (§6)                 |
| Directory      | Move-only owning directory handle                                        |
| DirectoryRoot  | Restricted resolution context                                            |
| FileInfo       | Metadata snapshot, no hidden I/O                                         |
| DirectoryEntry | Observed name and optional enumeration metadata                          |
| FileIdentity   | Opaque platform-specific identity, comparable but not permanently unique |

## 3. Path API

The portable API deliberately does not expose native code units. Construction from UTF-8 is supported, but paths obtained from enumeration and other native queries remain opaque.

```vb
class Path
    function empty() as Boolean
    function is_absolute() as Boolean
    function is_relative() as Boolean
    function has_root() as Boolean
    function has_filename() as Boolean
    function has_extension() as Boolean
    function has_extension(extension as String) as Boolean
    function filename_equals(name as String) as Boolean
    function starts_with(prefix as Path) as Boolean
    function ends_with(suffix as Path) as Boolean

    function root() as Path
    function parent() as Path
    function filename() as Path
    function stem() as Path
    function extension() as Path
    function components() as PathComponent[]

    function join(other as Path) as Path
    function append_name(name as PathName) as Path
    function with_filename(name as PathName) as Path
    function with_extension(extension as String) as Path
    function without_extension() as Path
    function normalize_lexically() as Path
    function relative_to(base as Path) as Path
    function resolve_against(base as Path) as Path

    function to_string() as String
    function try_to_string() as Optional(Of String)
    function to_display_string() as String
endclass
```

Every inspection that gives part of a path returns a new owning Path. There is no PathView in version 1: a class holding a view cannot be returned from a function today (see "Objects That Hold Views" in returned-views-plan.md). Borrowed views can be added later if allocation measurements justify them.

Retain PathName as a distinct owning type in version 1. It has a single-component invariant: nonempty, no native separators or NUL, and not dot or dot-dot. Native names that meet this lexical invariant remain representable even when they are not valid Unicode. Validation is lexical and is not a guarantee that a particular filesystem will accept the name. PathName supports lossless comparison, extension/stem inspection and explicit conversion. A filename-less Path returns an empty Path from filename, stem and extension.

#### Allocation-free predicates

The extra predicates avoid constructing temporary owning path fragments:

```vb
if path.has_extension(".bas") then
    compile(path)
endif

if path.filename_equals("main.bas") then
    ...
endif
```

has_extension(extension) and filename_equals(name) compare against native code units without allocating a temporary Path; use direct comparisons for ASCII and incremental UTF-8 decoding on Windows when needed. An empty extension argument compares to the empty extension of a path with a filename; a filename-less path returns false. Inputs containing embedded NUL are invalid. starts_with and ends_with compare complete parsed path components using lexical, case-sensitive comparison; roots are significant, no dot/dot-dot collapsing is performed, and neither predicate is a filesystem containment check. For example, /foo/bar is not a component prefix of /foo/barn. Specify separator handling for each dialect consistently with component parsing. Empty prefix/suffix match all paths. A rooted suffix must match the whole path's component sequence, including the root. These functions do not promise the same results as raw byte-prefix comparisons or filesystem identity.

```vb
var path = std.fs.Path("/home/darrell/project/main.bas")
std.io.print(path.filename().to_string())
std.io.print(path.stem().to_string())
std.io.print(path.extension().to_string())

var output = path.with_extension(".o")

if path.extension() = ".bas" then
    compile(path)
endif
```

Support direct comparisons with UTF-8 strings without allocating where possible. ASCII comparisons on Windows can compare code units directly. Ordinary equality is lexical representation equality, including dialect where relevant, not file identity. Hashing must follow equality. No implicit Unicode normalization or case folding.

### 3.1 Conversion contract

| Operation                              | Contract                                                                               |
|----------------------------------------|----------------------------------------------------------------------------------------|
| Path(text as String)                   | Validate UTF-8 as necessary, reject embedded NUL, construct native representation      |
| Path(native as CString or CStringView) | POSIX: copy the bytes as they are, with no UTF-8 validation                            |
| to_string()                            | Valid UTF-8 on success; throws InvalidEncoding on unrepresentable native sequence      |
| try_to_string()                        | Optional empty only for encoding failure; other failures follow normal error semantics |
| to_display_string()                    | Printable escaped or replacement representation, not necessarily reversible            |
| join / filename / parent               | Preserve native code units without decoding Unicode                                    |

A program that must open any filename given on its command line declares `Main( args as std.CString[] )`, which gives the original bytes, and builds paths from them. `Main( args as String[] )` replaces invalid UTF-8 with U+FFFD before the library sees it.

```vb
function Main( args as std.CString[] ) as Int32
    var path = std.fs.Path( args[0] )
    ...
endfunction
```

Two other places take or give text as String today, and matter for non-UTF-8 names:

- std.platform.posix.environment returns a String. Code in std.fs that reads a path from the environment must read the bytes itself.
- std.process.Command takes its arguments as Strings, so such a path cannot be passed to a child process. This is a std.process change, outside this plan.

Display text must not be implicitly converted back to a path for filesystem access. Keep native interop under platform extensions, e.g. std.fs.windows.from_native and native borrowed access, rather than in the portable interface.

### 3.2 Internal representation

```text
Path (owning)
    Native storage, size, capacity
    Extra native NUL terminator
```

The internal storage type is selected at compile time.

| Target                | Storage           |
|-----------------------|-------------------|
| Linux / macOS / POSIX | UInt8 code units  |
| Windows               | UInt16 code units |

Consider small-buffer optimization after measuring path sizes and allocation costs.

A generic internal path implementation can share scanning logic with platform traits:

```text
BasicPath<PathTraits>
    PathStorage<PathTraits.CodeUnit>

PosixPathTraits: UInt8, '/', POSIX root parsing
WindowsPathTraits: UInt16, '\\' and '/', Windows root parsing
```

The traits are internal. They let the Windows grammar be tested on Linux from the start, without deciding whether WindowsPath and PosixPath become public types.

The relevant path syntax characters are ASCII, so lexical scanning rarely needs Unicode decoding. Generic SIMD fast paths are possible but not required for the initial version.

### 3.3 Windows encoding strategy

- Use wide Win32 APIs (W variants).
- Convert UTF-8 input with MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS).
- Convert native path to valid UTF-8 only on explicit request with WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS).
- Never validate or replace isolated surrogate code units when storing a native path obtained from the OS.
- Preserve native names when enumerating, joining, opening, renaming, copying or deleting.
- Native Windows errors are translated, retaining the original code.

```text
UTF-8 String --> strict conversion --> opaque Path (UInt16[])
                                         ^
                                         |
                              Windows enumeration
                                         |
                                         +--> W API calls
                                         +--> explicit to_string() conversion
```

Generated Windows executables may opt into UTF-8 using an activeCodePage manifest (Windows 10 version 1903 and later); this is useful for C FFI. The filesystem library must not depend on this setting, since it is process-wide and valid UTF-8 cannot represent an isolated surrogate. Avoid A APIs for lossless filesystem operations.

### 3.4 POSIX encoding strategy

UTF-8 input is copied into native bytes. Arbitrary non-NUL bytes returned by readdir remain losslessly representable. to_string validates those bytes; to_display_string escapes invalid sequences. Neither encoding conversion nor normalization occurs when passing an already-native pathname to the OS.

### 3.5 Lexical grammar and operations

| Form               | Meaning                                   |
|--------------------|-------------------------------------------|
| /foo/bar           | Absolute POSIX path                       |
| foo/bar            | Relative path                             |
| ../foo             | Relative path containing parent component |
| C:\foo             | Absolute Windows drive path               |
| C:foo              | Drive-relative Windows path               |
| \foo               | Current-drive-rooted Windows path         |
| \\server\share\foo | UNC path                                  |
| \\?\C:\foo         | Extended-length Windows path              |

`join` appends an unrooted operand and rejects rooted operands (including Windows drive-relative operands). append_name accepts exactly one valid nonempty name, excluding separators, NUL, dot and dot-dot. Device names, alternate streams and reparse point behavior must be explicitly specified; do not silently translate namespaces.

```vb
var p = std.fs.Path("/home/darrell")
var a = p.join("project")
var b = p.join("project/src")
var c = p.join("../project")
' p.join("/etc") throws InvalidPath
```

Only widening conversions are implicit in Basically, so a function with a Path parameter does not accept a String. The calls above work because of the path-like customization in §4, which applies to member functions as well as namespace functions.

resolve_against explicitly handles absolute-vs-relative resolution. normalize_lexically never queries the filesystem; collapsing dot-dot can change meaning when symlinks exist. Do not implicitly normalize paths or discard trailing separators. Preserve significant root syntax. Adding/removing Windows extended-length prefixes can change interpretation and must not be unconditional.

Separate named operations: relative_to (lexical), absolute (may consult current working directory), resolve_existing (resolves existing components and links), same_file (observed filesystem identity).

## 4. Namespace-level operations

Proposed signatures; options/defaults and exact generic syntax are subject to review. Path parameters are written as Path; see the path-like rule after the list.

```vb
function open(path as Path, options as OpenOptions) as std.io.File
function get_info(file as std.io.File) as FileInfo    ' of an open file
function open_directory(path as Path) as Directory
function open_root(path as Path) as DirectoryRoot

function get_info(path as Path) as FileInfo
function try_get_info(path as Path) as Optional(Of FileInfo)
function exists(path as Path) as Boolean
function is_file(path as Path) as Boolean
function is_directory(path as Path) as Boolean
function is_symbolic_link(path as Path) as Boolean
function same_file(a as Path, b as Path) as Boolean
function get_space_info(path as Path) as SpaceInfo

function create_directory(path as Path)
function create_directory_if_missing(path as Path) as Boolean
function create_directories(path as Path)
function remove_file(path as Path)
function remove_directory(path as Path)
function remove_file_if_exists(path as Path) as Boolean
function remove_directory_if_exists(path as Path) as Boolean
function remove_tree(path as Path)

function rename(source as Path, destination as Path)
function replace(source as Path, destination as Path)
function move(source as Path, destination as Path)
function copy_file(source as Path, destination as Path)
function copy_tree(source as Path, destination as Path)

function create_hard_link(existing as Path, link as Path)
function create_symbolic_link(target as Path, link as Path)
function read_link(path as Path) as Path

function entries(path as Path) as DirectoryRange
function walk(path as Path) as WalkRange

function application_path() as Path
function application_directory() as Path
function application_name() as PathName
function current_directory() as Path
function set_current_directory(path as Path)
function absolute(path as Path) as Path
function resolve_existing(path as Path) as Path

function create_temp_file() as TempFile
function create_temp_directory() as TempDirectory
```

Use a generic path-like predicate or customization to accept String, CString, CStringView, Path and PathName wherever a signature says Path, rather than duplicating every API. A UTF-8 string needs temporary native storage.

Define follow-links options explicitly for metadata and opening. remove_file should remove the file or link itself, not its target. Recursive removal must not follow directory symlinks or junctions by default.

#### Type-specific conditional removal

In version 1, do not provide a type-dispatching remove_if_exists. Keep file and directory removal distinct:

| Operation                  | Expected target                              | Missing target   |
|----------------------------|----------------------------------------------|------------------|
| remove_file                | Non-directory entry, including symbolic link | Throws not_found |
| remove_file_if_exists      | Non-directory entry, including symbolic link | False            |
| remove_directory           | Empty actual directory                       | Throws not_found |
| remove_directory_if_exists | Empty actual directory                       | False            |

The conditional operations perform the removal directly and return true on success, false for not_found and throw for other errors. They must not call exists or query type before removal. Wrong-type, nonempty directory, inaccessible path and invalid intermediate components (including not_directory) are errors, not absence. A dangling final symlink is an entry and can be removed by the file operation. On Linux use unlinkat with flags 0 or AT_REMOVEDIR respectively (or unlink/rmdir for path-based operations). ENOENT for an absent intermediate component also represents not_found; ENOTDIR does not. A future generic remove may be considered separately if its semantics are sufficiently useful.

| Operation | Destination existing | Cross-filesystem               |
|-----------|----------------------|--------------------------------|
| rename    | Fail                 | Fail                           |
| replace   | Explicit replacement | Fail                           |
| move      | Fail by default      | Non-atomic copy/delete allowed |

Native atomic no-replace or replacement guarantees must be enforced natively wherever promised. Return UnsupportedOperation if unavailable, not check-then-act emulation. This means rename throws unsupported_operation when the kernel or underlying filesystem cannot provide an atomic no-replace rename (renameat2 with RENAME_NOREPLACE is not supported everywhere). Detect this from the operation and validated arguments, not a hard-coded filesystem-name list. replace is a separate operation with explicit replacement semantics, subject to its own native support and errors. On network filesystems, an error response does not always prove that the operation did not occur (for example, an NFS server may execute a rename before losing the response). Document that distinction and do not blindly retry a potentially completed mutation. copy_file/copy_tree should default to no overwrite and have structured options for copying links, metadata, overwrite policy, durability and cleanup of partial output. `move` must document partial failure and non-atomic fallback.

## 5. Native backend

```text
Public API
    Common algorithms and policy
        Native backend primitives
            POSIX/Linux
            Windows Win32/NT
```

Prefer a small native interface implemented with Basically's FFI, keeping recursion and higher-level algorithms in Basically.

| Primitive               | POSIX/Linux                                                  | Windows candidates                                                                        |
|-------------------------|--------------------------------------------------------------|-------------------------------------------------------------------------------------------|
| Open                    | open / openat                                                | CreateFileW, NtCreateFile for relative access                                             |
| Close                   | close                                                        | CloseHandle                                                                               |
| Read/write              | read / write                                                 | ReadFile / WriteFile                                                                      |
| Positional I/O          | pread / pwrite                                               | Offset-based ReadFile / WriteFile                                                         |
| Seek                    | lseek                                                        | SetFilePointerEx                                                                          |
| Resize                  | ftruncate                                                    | SetEndOfFile or SetFileInformationByHandle                                                |
| Sync                    | fsync / fdatasync                                            | FlushFileBuffers                                                                          |
| Metadata                | stat / lstat / fstat / fstatat / statx                       | GetFileInformationByHandleEx                                                              |
| Make directory          | mkdirat                                                      | CreateDirectoryW / native relative creation                                               |
| Remove file             | unlinkat                                                     | DeleteFileW / handle-based disposition                                                    |
| Remove directory        | unlinkat(AT_REMOVEDIR)                                       | RemoveDirectoryW / handle-based disposition                                               |
| Rename                  | renameat / renameat2                                         | Windows move or handle-based rename APIs                                                  |
| Enumerate               | fdopendir / readdir                                          | Handle-based directory query or FindFirstFileW / FindNextFileW for path-based enumeration |
| Hard link               | linkat                                                       | CreateHardLinkW                                                                           |
| Symlink                 | symlinkat                                                    | CreateSymbolicLinkW                                                                       |
| Read link               | readlinkat                                                   | Reparse-point query                                                                       |
| Capacity                | statvfs / fstatvfs                                           | GetDiskFreeSpaceExW                                                                       |
| Current directory       | getcwd                                                       | GetCurrentDirectoryW                                                                      |
| Running executable path | Linux: readlink(/proc/self/exe); macOS: _NSGetExecutablePath | GetModuleFileNameW(NULL, ...)                                                             |

These are candidate primitives, not one-to-one portable semantics. Validate Windows sharing modes, append behavior, junction handling, read-only attributes, deletion, replacement, long-path support and error codes. Capture native errors immediately after failure. Do not implement handle-relative operations by reconstructing the original directory pathname; that breaks identity semantics after renames.

## 6. File API and I/O integration

### Existing std.io files

The prelude already has std.io.File (built on native descriptors, see step 1), std.io.MappedFile, open_read, open_write, open_append, read_text, read_bytes, write_text, write_bytes, append_text, file_exists and delete_file. They throw std.fs.FileSystemError.

**There is one File type.** std.io.File stays the type and stays in the prelude, so programs that use it keep working. std.fs does not declare a second File or a second set of whole-file functions. It adds Path overloads of the existing std.io functions (open_read, open_write, open_append and the whole-file ones), and std.fs.open, which takes a Path and OpenOptions and returns a std.io.File.

What comes into std.io.File, and so into the prelude:

- read_some, write_some, read_some_at, write_some_at
- seek, position, size, resize
- sync, sync_data
- an internal constructor from a descriptor, and an internal accessor for it, for std.fs

What stays in std.fs, so the prelude does not grow to hold it:

- OpenOptions and its enums
- FileInfo, FileType, FileIdentity and permissions. FileInfo holds time points, and std.time is not in the prelude. The information of an open file is std.fs.get_info(file), not a method

std.io.File moves from FILE* to a native descriptor with its own buffers, as read_some has to return what is available rather than wait for a full buffer. This has to keep:

- The existing functions and their behaviour, including `File(path, mode)` with a C fopen mode string, which has to be translated to open flags
- open_write making the file empty
- One logical file position, independent of application-level buffering; see the detailed buffering contract below.

### Buffering and logical file position

The native descriptor implementation must preserve the observable behavior of existing std.io functions, including buffered line I/O. Maintain these invariants on seekable files:

- At most one of the input and output buffers is active at a time.
- In input mode, logical position equals the kernel position minus unread buffered bytes. In ordinary output mode, logical position equals the kernel position plus pending output bytes. When neither buffer is active, they agree.
- All sequential operations behave as though they share one logical file position. Positional I/O does not change that position, though it may require flushing pending output or reconciling buffers.
- Before switching from input to output, reconcile the descriptor to the logical position before discarding unread input. Before switching from output to input, flush pending writes.
- A partial native write consumes only the written bytes. On failure preserve the unwritten suffix until recovery or explicit close. Never repeat successfully written bytes.
- Retry interrupted I/O where its platform semantics permit, and do not perform unbounded retries on an operation returning no progress.

For example, after reading 20 bytes from a 4096-byte input buffer:

```text
logical_position = 20
kernel_position  = 4096
unread_input     = 4076
```

A following sequential write starts at offset 20, not at offset 4096.

| Operation        | Buffer and position behavior                                                                                                                                                |
|------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| read_some        | Flush pending output. Return available unread buffered input immediately if any; otherwise perform a native read without waiting to fill the caller's request.              |
| write_some       | Flush previous pending output; reconcile and discard unread buffered input. Perform a native write and return the count actually accepted.                                  |
| read_some_at     | Flush pending output, then perform positional read without changing the logical position.                                                                                   |
| write_some_at    | Flush pending output; reconcile and invalidate input buffering before positional write. Preserve the logical position. Reject append-mode positional writes.                |
| position         | Return logical position, not the raw descriptor offset. For buffered append, flush pending output first to observe the offset after actual native appends.                  |
| seek             | Compute relative-to-current offsets using the logical position; flush output; reconcile/discard input only when successful. Seek may reuse buffered input where equivalent. |
| size             | Flush pending output before querying the size of the opened file. Returned size remains an observation, not a guarantee against concurrent modification.                    |
| resize           | Flush output; reconcile and invalidate input; preserve logical position even when it is beyond the new end of file.                                                         |
| sync / sync_data | Flush application output buffers first, then request the respective native synchronization.                                                                                 |
| close            | Attempt to flush output, then release native ownership even if flushing failed. See closing contract below.                                                                 |

On append-mode files, all sequential writes use native append semantics. Concurrent appenders may change the actual position at which a write is placed, so buffered output cannot promise a definitive logical position until flushed. Opening a file with Append does not make seek change append semantics.

Do not use a shared descriptor seek to emulate positional I/O.

Non-seekable objects (FIFOs, terminals, sockets) have no position, so the invariants above do not apply to them. Their input and output are independent: a write keeps the input buffer and writes through, so reading and then writing works with unread input buffered, and both buffers may hold data. position, seek, resize and positional I/O throw unsupported_operation.

The filesystem metadata query std.fs.get_info(file) observes the opened OS object without implicitly flushing application buffers. Its size can therefore disagree with the effective logical size of pending writes. file.size() explicitly flushes before querying. Neither operation promises that another writer cannot change the file.

### Functions

```vb
class File    ' std.io.File, additions
    function read_some(buffer as Byte[] mutable) as Int64
    function write_some(buffer as Byte[]) as Int64
    function read_some_at(offset as Int64, buffer as Byte[] mutable) as Int64
    function write_some_at(offset as Int64, buffer as Byte[]) as Int64
    function seek(offset as Int64, origin as std.io.SeekOrigin) as Int64
    function position() as Int64
    function size() as Int64
    function resize(size as Int64)
    function sync()
    function sync_data()
    function close()
endclass
```

The `_some` functions may transfer less than the whole buffer and return the count; EOF is zero for a nonempty read request. The existing `write`, `write_line` and `write_bytes` keep writing everything (std.Sink relies on `write`), so a partial write never shares a name with a complete one. Bytes are `Byte[]`, as elsewhere in std.io. Counts, offsets and sizes are Int64, as elsewhere in std; a negative offset or size passed in is a precondition violation (a seek offset may be negative). read_some_at/write_some_at do not change the shared logical position. On an append-mode file, write_some_at throws unsupported_operation before writing anything; Linux pwrite on O_APPEND descriptors can append despite the requested offset. read_some_at is allowed if the file has read access. Sequential writes remain append operations even after seek. Retry interrupted operations only where appropriate; do not blindly retry close. Explicit `close` releases ownership and reports errors. Native handles are available only via platform-specific extension APIs.

File is move-only, with exactly one resource owner. Default to non-inheritable handles (including close-on-exec on POSIX), with explicit inheritance through the process API.

**Move-only storage.** Only a class that holds a Handle (or something that cannot be copied) can only be moved. A class with the descriptor in an Int32 is copied by `var b = a`, and both destructors close it. The descriptor must therefore be stored in a Handle. Descriptor 0 would look like a null Handle, so store descriptor + 1 (std.sys.to_handle). Directory needs the same.

**Closing.** Retain the current std.io.File destructor policy: a flush or close failure is fatal because a destructor cannot throw and silently losing written data is worse. Programmers needing to recover must explicitly call close() while they can handle errors.

Explicit close() has terminal resource-ownership semantics:

1. If already closed, it is a precondition violation (`file is closed`), as today. MappedFile does the same.
2. Attempt to flush pending output. Capture any error immediately.
3. Relinquish ownership of the native descriptor and attempt native close even if flushing failed.
4. Report the original flush error if both operations fail; preserve secondary diagnostic information if the error representation supports it. If only native close fails, report that error.
5. The File is closed regardless of success or failure. Subsequent destruction cannot close the same descriptor, and further I/O on it must fail. A failed close does not imply that buffered bytes were written successfully.

For Linux, do not retry close after an error, including EINTR: the descriptor may already have been released and reused. Other backends must implement their own platform-specific close semantics while maintaining terminal ownership. In a destructor, apply the existing fatal policy after attempting cleanup. This is distinct from sync(), which requests OS persistence and does not release ownership.

Common I/O algorithms live in std.io:

```vb
file.read_bytes()    ' exists today
file.read_text()     ' exists today
std.io.read_exactly(file, buffer)
file.write_bytes(data)    ' exists today, writes everything
std.io.copy(source, destination)
std.io.read_lines(file)
```

The same algorithms should compose with process pipes, sockets and memory streams through capabilities. File size can be used as a reservation hint, not as a guaranteed bound on later reads.

### 6.1 Opening options

```vb
enum FileAccess
    Read
    Write
    ReadWrite
endenum

enum FileDisposition
    OpenExisting
    CreateNew
    OpenOrCreate
    CreateOrTruncate
    TruncateExisting
endenum

enum LinkPolicy
    Follow
    NoFollow
endenum

class OpenOptions
    var Access = FileAccess.Read
    var Disposition = FileDisposition.OpenExisting
    var Append = false
    var Links = LinkPolicy.Follow
endclass
```

| Disposition      | POSIX                   | Windows           |
|------------------|-------------------------|-------------------|
| OpenExisting     | No creation flags       | OPEN_EXISTING     |
| CreateNew        | O_CREAT + O_EXCL        | CREATE_NEW        |
| OpenOrCreate     | O_CREAT                 | OPEN_ALWAYS       |
| CreateOrTruncate | O_CREAT + O_TRUNC       | CREATE_ALWAYS     |
| TruncateExisting | O_TRUNC without O_CREAT | TRUNCATE_EXISTING |

Reject invalid combinations. Specify whether NoFollow refers only to the final component (recommended for ordinary open) or all components; full resolution restrictions belong to DirectoryRoot. Additional platform-specific sharing and file-creation permissions should be configurable. open_write keeps what it does today, which is CreateOrTruncate.

## 7. Directory and DirectoryRoot

```vb
class Directory
    function open(path as Path) as std.io.File    ' for reading
    function open(path as Path, options as OpenOptions) as std.io.File
    function open_directory(path as Path) as Directory
    function entries() as DirectoryRange
    function walk(options as WalkOptions) as WalkRange
    function get_info() as FileInfo
    function get_info(path as Path) as FileInfo
    function create_directory(path as Path)
    function remove_file(path as Path)
    function remove_directory(path as Path)
    function remove_tree(path as Path)
    function close()
endclass
```

Additional relative operations mirror the native API, including rename/replace, copy, link creation and whole-file convenience wrappers where useful.

```vb
var project = std.fs.open_directory("project")
var src = project.open_directory("src")

foreach entry in src.entries()
    if entry.Name.extension() = ".bas" then
        var file = src.open(entry.Name)
        compile(file)
    endif
next
```

A Directory owns a handle to a real directory. Ordinary directory-relative operations may resolve outside it, including via dot-dot or links; rooted operands should be rejected.

POSIX uses openat, fstatat, mkdirat, renameat, unlinkat and related APIs. Windows can obtain a directory handle with CreateFileW and FILE_FLAG_BACKUP_SEMANTICS; NtCreateFile accepts OBJECT_ATTRIBUTES.RootDirectory for a relative name. Handle-based enumeration is preferred for an already-opened Directory.

### 7.1 Restricted directory roots

```vb
class RootOptions
    FollowInternalLinks as Boolean = True
    StayOnFileSystem as Boolean = False
endclass

var root = std.fs.open_root("project")
var file = root.open("src/main.bas")
```

DirectoryRoot resembles Directory but promises constrained pathname resolution. Reject rooted operands and any traversal escaping the root. Do not use lexical prefix checks or canonicalize-and-open.

Linux can use openat2 with RESOLVE_BENEATH, RESOLVE_NO_MAGICLINKS and optional RESOLVE_NO_SYMLINKS / RESOLVE_NO_XDEV. Mutation operations also require carefully resolving parents and defining the semantics when a parent moves concurrently. Opening safely does not by itself make every subsequent mutation confined.

Windows needs independent design and validation for reparse points, junctions, NT vs Win32 namespace semantics, alternate streams and concurrent renames. A conservative first implementation may disallow reparse traversal or support fewer operations.

Return UnsupportedOperation where confinement cannot be enforced. This API is not a process sandbox; the meaning of mount boundaries, hard links and directory moves must be documented. Do not expose unrestricted child contexts through a restricted root.

## 8. Directory iteration

```vb
class DirectoryRange
    function has_more() as Boolean
    function pull() as DirectoryEntry
    function close()
endclass

class DirectoryEntry
    Name as PathName
    TypeHint as Optional(Of FileType)
    Info as Optional(Of FileInfo)
endclass
```

Lazy, single-pass, move-only owning ranges close automatically on destruction and loop exit. These are the functions std.Iterable looks for, so foreach works (next is a reserved word). has_more reads one entry ahead, so it does I/O and is where an enumeration error is usually thrown. Skip dot and dot-dot. Default order is native/unspecified, not sorted.

#### Enumeration state machine

```text
NeedEntry --has_more()--> Ready --pull()--> NeedEntry
    |                       |
    |                       +-- repeated has_more() returns true
    +-- end of stream --> Exhausted
    +-- native error ---> Failed

Any active state --close()--> Closed
```

- NeedEntry: has_more() fetches one entry, skipping dot and dot-dot. It stores the owned entry and returns true, returns false on end of stream, or throws on a native error.
- Ready: has_more() returns true without advancing or issuing another native query. pull() transfers the stored entry and returns to NeedEntry.
- Exhausted: has_more() returns false on every call without further enumeration. pull() requires a ready entry and must report an invalid use of the iterator protocol if none exists.
- Failed: the first enumeration error is propagated, and the range does not resume silently. Subsequent requests report the failed state; close remains available.
- Closed: no further native access; close is idempotent. has_more() and pull() on an explicitly closed range report invalid use.

For POSIX readdir, clear errno before each call and immediately check errno on a null result to distinguish normal exhaustion from error. Copy the name out of the returned dirent before the next readdir call. Map DT_UNKNOWN to an absent TypeHint rather than triggering a hidden stat. Use closedir to release the owned DIR*; fdopendir transfers descriptor ownership to the stream on success, so never also close the underlying descriptor separately. On enumeration failure, the range retains cleanup responsibility until close/destruction.

Repeated has_more calls must not skip entries; early exit must release exactly one enumeration resource.

A pulled entry is owned and remains valid when the range advances. TypeHint and Info are observation-only fields; reading them never triggers I/O. Metadata supplied by enumeration varies across platforms.

```vb
foreach entry in std.fs.entries("src")
    std.io.print(entry.Name.to_display_string())
next
```

### 8.1 Recursive traversal

```vb
class WalkOptions
    FollowDirectoryLinks as Boolean = False
    IncludeRoot as Boolean = False
    StayOnFileSystem as Boolean = False
    MaxDepth as Optional(Of Int64)
    Order as WalkOrder = WalkOrder.DepthFirst
    Sort as Boolean = False
endclass
```

`walk` entries carry a relative path, depth, name and optional metadata. `walk` should offer visitor pruning (Continue, SkipSubtree, Stop), useful for skipping .git or build trees. Default errors propagate; optional explicit error policy can permit continuation. If directory links are followed, detect cycles using identities where reliable and handle missing identity safely. Sorting requires buffering; large tree traversals should normally use bounded memory and a documented handle policy.

## 9. Metadata and TOCTOU

```vb
enum FileType
    RegularFile
    Directory
    SymbolicLink
    BlockDevice
    CharacterDevice
    Socket
    Pipe
    Other
endenum

class FileInfo
    Type as FileType
    Size as Optional(Of Int64)
    Identity as Optional(Of FileIdentity)
    Created as Optional(Of TimePoint)
    Modified as Optional(Of TimePoint)
    Accessed as Optional(Of TimePoint)
    StatusChanged as Optional(Of TimePoint)
    HardLinkCount as Optional(Of Int64)
    Permissions as Optional(Of FilePermissions)
endclass
```

Use actual Basically time types; creation time differs from POSIX status-change time, and unavailable fields are empty rather than fabricated. FileIdentity is internally device/inode on POSIX or volume/file ID on Windows. IDs can be reused and have filesystem-specific guarantees.

A FileInfo is explicitly a snapshot; no refresh(), no hidden stat calls. This does not require it to be immune to concurrent modification, which is impossible. Queries supply observations, not preconditions for subsequent operations. Even fresh metadata can become stale immediately.

Use std.fs.get_info(file) on an open file where identity matters: the subsequent operation then targets the same opened object, though its contents and metadata may change.

| Check then act                     | Required operation         |
|------------------------------------|----------------------------|
| exists then create                 | open with CreateNew        |
| exists then remove file            | remove_file_if_exists      |
| exists then remove empty directory | remove_directory_if_exists |
| Check destination then rename      | Atomic no-replace rename   |
| Check containment then open        | DirectoryRoot.open         |
| Check permissions then open        | open with requested access |

Selective metadata can start with a runtime field mask, e.g. get_info(path, FileFields.Type OR FileFields.Size). Later evaluate compile-time specialized structures containing only requested fields.

## 10. Errors

FileSystemError is in the prelude, as std.io is there and throws it. It exists today, with the std.io functions using it. Path operations throw it too, with invalid_path and invalid_encoding.

```vb
class FileSystemError
    var kind as FileSystemErrorKind
    var operation as FileSystemOperation
    var source as String         ' text to show, empty when none
    var destination as String    ' text to show, empty when none
    var native_code as UInt64
    var native_domain as ErrorDomain
    function message() as String
endclass
```

source and destination are display text and not Paths, which keeps Path out of the prelude. A program cannot reopen a file from the path in an error.

Kinds: not_found, already_exists, permission_denied, not_directory, is_directory, directory_not_empty, invalid_path, invalid_encoding, name_too_long, symbolic_link_loop, cross_device, read_only_file_system, no_space, resource_busy, too_many_open_files, sharing_violation, unsupported_operation, path_escapes_root, io_error. Domains: errno, win32, ntstatus (preserve the original bit pattern).

Operations so far: open, close, read, write, map, remove. Step 2 adds parse, for failures of path construction, conversion and joining. std.fs adds others as it adds functions; a switch over every operation then needs the new cases.

| Operation                  | Missing file   | Permission denied |
|----------------------------|----------------|-------------------|
| get_info                   | Throws         | Throws            |
| try_get_info               | Empty Optional | Throws            |
| exists                     | False          | Throws            |
| remove_file_if_exists      | False          | Throws            |
| remove_directory_if_exists | False          | Throws            |

One that escapes Main prints its message().

Define exact classification of missing intermediate components, dangling links and not_directory. Do not convert all errors into false or empty optional. Capture native error before additional calls. Use Basically's existing typed errors; avoid duplicate error-code APIs.

## 11. Convenience operations

The whole-file functions std.io already has (read_text, read_bytes, write_text, write_bytes, append_text) get Path overloads. New ones:

```vb
function write_atomic(path as Path, data as Byte[])
function write_atomic(path as Path, text as String)
function glob(pattern as String) as GlobRange
function match(path as Path, pattern as String) as Boolean
```

Use UTF-8 by default for text, with explicit encoding and invalid-input policy. `match` is purely lexical; `glob` traverses and yields opaque paths even for non-Unicode names. Define wildcard behavior, hidden files, separators and ** recursion consistently rather than delegating the entire grammar to variable OS glob implementations.

A generic copy_file opens the source and exclusively creates the destination by default, then calls std.io.copy. Native backends may customize accelerated copying, cloning or sparse preservation when compatible with requested semantics. Define cleanup on failure and explicit close errors.

Atomic writing creates an exclusive temporary sibling, writes and optionally synchronizes it, atomically replaces the destination and performs any required directory synchronization. Distinguish atomic visibility from crash durability. Report unsupported durability guarantees rather than silently weakening the promise. Preserve metadata according to explicit policy; replacement can change file identity.

### 11.1 Temporary resources

create_temp_file and create_temp_directory return move-only owners with cleanup responsibility. Provide path(), release() and explicit close()/remove() where appropriate. Destructors attempt best-effort cleanup. Use OS-supported exclusive creation with unpredictable names, not a check followed by creation. A temporary directory should not follow links during recursive cleanup and must document concurrent changes.

```vb
var workspace = std.fs.create_temp_directory()
std.io.write_text(workspace.path().join("test.bas"), source)
run_compiler(workspace.path())
```

### 11.2 Standard locations

home_directory, temp_directory_path, user_config_directory, user_data_directory, user_cache_directory, user_state_directory. Respect platform conventions (XDG, Windows known folders, macOS conventions); avoid implicit directory creation.

### 11.3 Running application location and name

```vb
function application_path() as Path
function application_directory() as Path
function application_name() as PathName
```

- std.process already finds the running executable (Linux and macOS) for isolated tasks. Share that code rather than writing it twice; use a low-level native helper that does not require std.fs or lossy String conversion. This is an optional final version 1 step if the helper can be reused without introducing dependency cycles or changing the runtime.
- `application_path()` returns the operating system's reported pathname of the executable image for the current process, using an opaque native Path. It is not the current working directory and is not argv[0]. It is not a promise that the pathname still exists or opens the same executable.
- `application_directory()` derives an owning parent pathname from that observation. This is useful for locating resources distributed alongside the executable.
- `application_name()` returns the native executable filename component, including its actual extension if present. For a name without the final extension, use `application_name().stem()`. The name is not a user-facing product name, a process title, an application bundle name, or a package identifier.
- Use `to_string()` when valid UTF-8 is required and `to_display_string()` for logs or diagnostics. Do not make discovery depend on successful text conversion.
- If executable discovery is unsupported, inaccessible or cannot produce a usable pathname, propagate a typed error; never silently substitute the working directory or argv[0].
- For macOS bundles, the executable directory will normally be the bundle's Contents/MacOS directory. Bundle root, resource directory and localized application display name are distinct facilities; consider a later macOS-specific bundle API.

```vb
var executable = std.fs.application_path()
var name = std.fs.application_name()
var resources = std.fs.application_directory().join("resources")

std.io.print(executable.to_display_string())
std.io.print(name.to_display_string())
```

Typical results:

| OS             | application_path()                                   | application_name() |
|----------------|------------------------------------------------------|--------------------|
| Linux          | /opt/basically/bin/basically                         | basically          |
| Windows        | C:\Program Files\Basically\basically.exe             | basically.exe      |
| macOS (CLI)    | /usr/local/bin/basically                             | basically          |
| macOS (bundle) | /Applications/Basically.app/Contents/MacOS/Basically | Basically          |

#### Backend implementation

| OS          | Primitive                       | Notes                                                                                                                                                                                                                                                                                                                                                                                                                                                              |
|-------------|---------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Linux       | readlink("/proc/self/exe", ...) | Grow buffer if full; readlink does not NUL terminate. Procfs may be unavailable. If the executable was unlinked Linux can append " (deleted)"; do not blindly strip that suffix (it may be part of a real filename). For the initial implementation preserve the exact native observation, including a possible annotation; do not treat it as proof of an accessible path. An application needing an open executable should use a separate handle-based facility. |
| Windows     | GetModuleFileNameW(NULL, ...)   | Query the current process executable, not the DLL containing std.fs. Grow the wide-character buffer on truncation; preserve code units and extended or short pathname format as returned.                                                                                                                                                                                                                                                                          |
| macOS       | _NSGetExecutablePath            | Resize using the required buffer length. This may return a path passing through symlinks; do not promise canonicalization.                                                                                                                                                                                                                                                                                                                                         |
| Other POSIX | OS-specific executable query    | There is no universal POSIX primitive; provide a supported platform implementation or report UnsupportedOperation.                                                                                                                                                                                                                                                                                                                                                 |

Perform discovery on request rather than assuming the executable's location is immutable. If caching is later added, distinguish the launch-time observation explicitly. Avoid changing the working directory when resolving the result. Whether to offer a separate open-executable or verified-location API is an open design decision.

## 12. Generic filesystem providers

Provide focused capability predicates rather than a single mandatory interface:

| Capability            | Minimum primitive functionality            |
|-----------------------|--------------------------------------------|
| ReadableFileSystem    | Open for reading                           |
| WritableFileSystem    | Open/create for writing                    |
| EnumerableFileSystem  | Enumerate directory                        |
| InspectableFileSystem | Query metadata                             |
| MutableFileSystem     | Required creation/removal/rename abilities |
| LinkFileSystem        | Inspect/create links as supported          |

Generic algorithms require only the capabilities actually used. Define exact operation contracts, associated path/entry/handle types, ownership rules, and customization lookup. Generic fallback operations must NOT advertise native guarantees they cannot implement.

```vb
function read_config(fs as T, path as Path) as Config where is_readable_file_system(T)
    var file = fs.open_read(path)
    return std.json.deserialize(Of Config)(file.read_text())
endfunction
```

The example assumes native-compatible path types; a generic provider may use a different path dialect and should expose its associated path type. Implement native, directory-relative, memory, read-only, ZIP, overlay and remote providers incrementally. Keep dynamic type erasure optional.

An overlay for the Basically compiler/LSP can read unsaved editor documents first, generated files second, and native files last. Define listing, shadowing, writes, deletion and identity semantics before making overlay writable.

## 13. Implementation roadmap

### Version 1 (Linux)

| Step     | Deliverable                                                     | Difficulty |
|----------|-----------------------------------------------------------------|------------|
| 1 (done) | std.io.File moves to a native descriptor, with no new functions | Medium     |
| 2 (done) | Opaque paths and parsing                                        | Medium     |
| 3 (done) | New File functions and std.fs.open                              | Medium     |
| 4 (done) | Metadata                                                        | Medium     |
| 5 (done) | Directory listing                                               | Low–medium |
| 6 (done) | Create, remove, rename                                          | Low–medium |
| 7 (done) | Application discovery using existing executable lookup          | Low        |

**Step 1: descriptors.** Replace FILE* in std.io.File with a native descriptor and its own read and write buffers, keeping every existing function and its behaviour, including `File(path, mode)`. It comes first and adds nothing, so the existing file tests show that nothing changed. Test also that buffered writes reach the file on close and when the File ends, exactly one close, move-only ownership, descriptor 0, close-on-exec, partial writes by the system, interrupted calls, read-ahead followed by a write, output-to-input transitions, terminal ownership on flush/close failures, and destructor failure behavior. Use fault injection to verify that native close still happens after a failed flush and is never retried. Compare large reads, line reading, small and large writes, and mixed seek/read against the existing FILE* implementation before proceeding.

**Step 1 is done.** Compared with FILE* on Linux: small writes about 35% faster, large writes and large reads the same, line reading about 6% slower (the reading code did not change, and it runs no more instructions, so this looks like code layout). Not tested: interrupted system calls, and line buffering on a terminal. Windows and macOS compile but have not been run.

**Decided: no flush at exit.** A File that is never destroyed, such as one of a task still running when Main returns, loses what it has buffered, which C's FILE* did not. Rust's BufWriter does the same, as does Python for a daemon thread. Data that must survive needs flush() or close(). It is documented in stdlib.md.

**Step 2: paths.** No filesystem access. Native storage; conversion from String and CString; root and component parsing; single-component PathName validation; joining; lexical normalization; equality and hash; path-like parameters; allocation-free extension, filename and component-prefix/suffix predicates. Run both grammars' lexical tests on Linux.

Lexical tests: /foo/bar, foo/bar, foo//bar, foo/, .foo, .foo.txt, foo., foo.tar.gz, ../foo, C:\foo, C:foo, \foo, UNC, extended-length paths. Include empty paths, embedded NUL rejection, trailing separators, mixed separators (Windows), invalid native strings, direct comparisons and root mismatches.

**Step 2 is done**, in lib/std/fs/path.bas, documented in stdlib.md. Where it differs from, or settles, the text above:

- Both grammars are `std.fs.private.BasicPath( of 0 )` (POSIX) and `( of 1 )` (Windows). `std.fs.Path` is the POSIX one: an alias cannot yet pick the number from the target. The Windows backend has to solve this.
- Both store bytes, in a std.CString, so step 3 can pass one to open without copying. UInt16 storage belongs with the Windows backend.
- The empty path is allowed. Joining an empty path changes nothing, and it normalizes to itself.
- with_extension takes "" or text starting with `.`, and throws otherwise.
- A Path has no `as String`, as the conversion would be lossy. Text comes from to_string or to_display_string, and println of a Path shows only its type.
- The tests are tests/programs/std/fs/fs_path.bas, which also passes under AddressSanitizer.

**Step 3: new file functions.** std.fs.open with OpenOptions, partial and positional I/O, seek, position, size, resize, sync, and the Path overloads of the std.io functions. Test partial I/O, EOF, large files, exclusive creation, inheritance to subprocesses, and mixing buffered calls with partial, positional and seek calls. Include positional writes overlapping buffered input, reading pending output via read_some_at, append-mode write_some_at rejection without mutation, reading then writing on a terminal or FIFO with unread input, position before and after flush, resize with a position past EOF, size vs get_info(file), and non-seekable objects.

**Step 3 is done**, in lib/prelude/files.bas and lib/std/fs/file.bas, tested by tests/programs/std/fs/fs_file.bas.

- OpenOptions members are access, disposition, append and links, and enum values are lowercase, as elsewhere in std.
- size() finds the end with lseek and puts the position back.
- There is no accessor for the descriptor yet. Step 4 adds it for get_info(file).
- std.fs has no MappedFile for a Path.
- Positional I/O throws unsupported_operation on Windows.
- A seek before the start has the kind io_error.
- Not tested: interrupted calls, inheritance by a subprocess beyond the close-on-exec flag, and 32-bit targets, which only compile (i386 does not compile at all, as before this work).

**Step 4: metadata.** get_info, try_get_info, exists, the type predicates, same_file, link policy. Test missing and inaccessible files, broken links, hard links, sparse files, unsupplied fields and concurrent modification.

**Step 4 is done**, in lib/std/fs/info.bas, tested by tests/programs/std/fs/fs_info.bas.

- Linux only, with statx. Elsewhere the functions throw unsupported_operation.
- FileInfo members are lowercase. size is given for regular files and symbolic links only. FilePermissions has only mode.
- get_info and try_get_info take a LinkPolicy, which follows by default.
- Only a missing entry gives false or an empty result. Other errors, including not_directory, throw.
- FileSystemOperation has get_info.
- There is no hash of a FileIdentity.
- Not tested: concurrent modification, unsupplied fields, and other processors than x86-64, which only compile.

**Step 5: listing.** entries. Test names that are not valid UTF-8, partial enumeration errors, repeated has_more without skipping, exhaust/failed/closed states, retained entries after advancement, early exits, and exactly one closedir (no double-close of a transferred descriptor).

**Step 5 is done**, in lib/std/fs/directory.bas, tested by tests/programs/std/fs/fs_entries.bas and trap_fs_entries_closed.bas.

- Linux only. Elsewhere entries throws unsupported_operation.
- DirectoryEntry has the methods name() and type_hint(), as PathName has no empty value for a member to start with.
- There is no Info member, as Linux gives none while listing. Add it with the Windows backend.
- The directory is closed as soon as the last name is read.
- FileSystemOperation has list.
- Not tested: a readdir that fails part way, and other processors than x86-64, which only compile.

**Step 6: mutation.** create_directory, remove_file, remove_file_if_exists, remove_directory, remove_directory_if_exists, rename, replace, current_directory. Test atomicity, overwrite behaviour, unsupported guarantees, concurrent destination creation, missing intermediate components, wrong target types, dangling symlinks and nonempty directories. Confirm conditional removal performs no preliminary existence or type query.

**Step 6 is done**, in lib/std/fs/mutate.bas, tested by tests/programs/std/fs/fs_mutate.bas. With it, version 1 is complete apart from the optional step 7.

- Linux only. Elsewhere the functions throw unsupported_operation.
- rename uses renameat2 from the C library, which needs glibc 2.28 or a musl that has it.
- rename throws unsupported_operation for ENOSYS, and for EINVAL unless the destination's bytes are inside the source's.
- create_directory uses mode 0777 less the umask, with no option for another.
- The errno numbers of Linux on MIPS and SPARC are mapped to their kinds.
- Not tested: a file system without RENAME_NOREPLACE, concurrent creation from several tasks, and other processors than x86-64, which only compile.

**Done after version 1:** create_directories, create_directory_if_missing, absolute, resolve_existing, set_current_directory, create_symbolic_link, create_hard_link, read_link, copy_file, copy_tree and move. The last three are in lib/std/fs/tree.bas, the rest in mutate.bas, tested by tests/programs/std/fs/fs_tree.bas.

- Linux only.
- remove_tree was built and then taken out for now. Nothing removes recursively, so move of a directory to another file system throws cross_device.
- CopyOptions has only overwrite. Copies keep permissions, and no times, owners, hard links or holes.
- copy_file reads and writes; there is no copy_file_range or cloning.

**Step 7 and more are done**, in lib/std/fs/places.bas, tested by tests/programs/std/fs/fs_places.bas: application_path, application_directory, application_name, get_space_info, and the standard locations of 11.2.

- Linux only.
- application_path reads /proc/self/exe. std.process uses that name only to start the program again, so there was no code to share.
- The standard locations follow XDG and use the bytes of the environment variables.
- SpaceInfo has capacity, free and available, in bytes, from statvfs.
- Not tested: a home directory from the account differing from HOME, and other processors than x86-64, which only compile.

**Step 7 (optional): application discovery.** application_path, application_directory, application_name. Reuse the existing std.process executable-discovery primitive if it preserves native names and does not create a dependency cycle. Test different working directories, argv[0] manipulation where supported, symlinks, paths with spaces and invalid UTF-8, and renamed/deleted executable observations. Do not delay version 1 to implement this step if native process support needs substantial redesign.

### Later

| Area                                                                                                                                             | Difficulty |
|--------------------------------------------------------------------------------------------------------------------------------------------------|------------|
| Directory handles and relative operations                                                                                                        | Medium     |
| Recursive and convenience algorithms (create_directories, remove_tree, walk, glob, copy_file/copy_tree, move, write_atomic, temporary resources) | Medium     |
| Links, space information, standard locations (application discovery if not in version 1)                                                         | Low–medium |
| Windows and macOS                                                                                                                                | High       |
| Confined roots                                                                                                                                   | High       |
| Generic filesystem providers                                                                                                                     | Medium     |
| Advanced services                                                                                                                                | High       |

Notes for later work:

- **Recursive algorithms:** test error cleanup, collision policies, symlinks and cycles, failure injection and durability distinctions.
- **Application discovery:** test launching from a different working directory, argv[0] manipulation, paths containing spaces or non-ASCII names, symlink launches, long paths, renamed or deleted executables where supported, and Windows calls from a loaded library.
- **Confined roots:** Linux first using supported kernel resolution. Validate every operation separately; mutation may require a different strategy than opening. Independently design and test Windows handle-relative resolution and reparse-point policy. Race tests must include renaming and replacing intermediate components. Document unsupported operations and environment limits.
- **Providers:** NativeFileSystem, MemoryFileSystem and ReadOnlyFileSystem first. Test generic algorithms against native and memory systems with equivalent fixtures. Add overlay for LSP/compiler, ZIP and SFTP later.
- **Advanced services:** watch, mapping, locking, sparse files, reflinks, async integration, platform information and volume enumeration. Watch APIs need explicit overflow and rescan semantics. Mapping and lock types should own their resources and expose explicit lifetime and synchronization requirements.

## 14. Showcase and performance tests

| Integration test                 | Features exercised                                                |
|----------------------------------|-------------------------------------------------------------------|
| Small find utility               | Enumeration, traversal, pruning                                   |
| Small cp utility                 | File I/O, copy, directories, errors                               |
| Disk usage calculator            | Metadata, traversal, hard-link identities                         |
| Copy non-Unicode filename        | Opaque native paths and lossless round-trip                       |
| Atomic JSON configuration writer | Temporary file, replacement, std.json                             |
| Archive extraction               | Restricted roots, native name preservation, security policies     |
| Compiler source discovery        | Globbing, traversal, metadata                                     |
| In-memory compiler input         | Generic provider capabilities                                     |
| LSP overlay                      | Native and memory composition                                     |
| Remote worker workspace          | Directory ownership, temporary resources, std.process integration |

Benchmark path inspection and construction; joining; allocation counts; directory traversal throughput; whole-file I/O; syscall counts per directory entry; Windows conversion overhead. Compare comparable cache/warmth conditions and operation semantics rather than just headline throughput.

## 15. Open design decisions

- Opaque native Path versus alternative internal WTF-8 representation: recommend native storage.
- Windows reserved namespace/stream policy, explicit lexical equality and normalized comparison.
- Representation of path-like arguments and associated types for providers.
- Default Windows sharing and permissions, and backend verification of the version 1 buffering and append/positional I/O contract.
- Exact set of confined-root operations supported on each OS and their guarantees under concurrent directory moves.
- Overwrite and metadata policy, partial failure cleanup and explicit close semantics.
- Time-point, text encoding, std.io and process API integration.
- Whether to add an open-executable or verified-location API for moved/deleted executables and a bundle-specific or application identifier API.
- Whether to support independent public WindowsPath / PosixPath dialects in the first release.

## 16. References

- Rust Path: https://doc.rust-lang.org/std/path/
- Rust Windows native strings: https://doc.rust-lang.org/std/os/windows/ffi/
- Python pathlib: https://docs.python.org/3/library/pathlib.html
- Go io/fs: https://pkg.go.dev/io/fs
- Go traversal-resistant APIs: https://go.dev/blog/osroot
- Java filesystem providers: https://docs.oracle.com/en/java/javase/25/docs/api/java.base/java/nio/file/spi/FileSystemProvider.html
- Microsoft UTF-8 code pages: https://learn.microsoft.com/en-us/windows/apps/design/globalizing/use-utf8-code-page
- Microsoft MultiByteToWideChar: https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-multibytetowidechar
- Microsoft WideCharToMultiByte: https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-widechartomultibyte
- Windows directory handles: https://learn.microsoft.com/en-us/windows/win32/fileio/obtaining-a-handle-to-a-directory
- Windows NtCreateFile: https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntcreatefile
- Windows executable discovery: https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulefilenamew
- Linux executable discovery: https://man7.org/linux/man-pages/man5/proc_pid_exe.5.html
- macOS executable discovery: https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man3/dyld.3.html
- Windows long paths: https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation
- Linux openat2: https://man7.org/linux/man-pages/man2/openat2.2.html
- Linux renameat2: https://man7.org/linux/man-pages/man2/rename.2.html
- Linux pread/pwrite and O_APPEND: https://man7.org/linux/man-pages/man2/pread.2.html
- Linux close and release semantics: https://man7.org/linux/man-pages/man2/close.2.html
- POSIX directory enumeration: https://man7.org/linux/man-pages/man3/readdir.3.html

## Summary

Build around opaque owning Path, owning File and owning Directory, starting with a small Linux version. Keep metadata explicit, make safety-sensitive guarantees part of operations, and implement reusable generic algorithms over a small native backend. Native encodings remain private and ordinary Basically code can stay UTF-8 without losing access to non-Unicode filenames.
