# Packaging `basically`

This guide describes how to build a redistributable, relocatable package of the `basically` compiler (compiled with `-O3 -g`), its runtime/standard libraries, documentation, examples, and tests using CMake and CPack.

## Quick start (generic x86-64, static LLVM/zlib/zstd)

```bash
cmake -B build-package \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBASICALLY_GENERIC_X64=ON \
  -DBASICALLY_STATIC_LIBS=ON

cmake --build build-package --target package
```

This produces `build-package/basically-<version>-Linux.tar.gz`.

> **Note:** If you are reconfiguring an existing build directory that previously found dynamic `libz.so`, clear the cached zlib variables so CMake picks up `libz.a`:
> ```bash
> cmake -B build \
>   -DCMAKE_BUILD_TYPE=RelWithDebInfo \
>   -DBASICALLY_GENERIC_X64=ON \
>   -DBASICALLY_STATIC_LIBS=ON \
>   -UZLIB_LIBRARY -UZLIB_LIBRARY_RELEASE -UZLIB_LIBRARY_DEBUG
> ```

## CMake options

| Option | Effect |
| --- | --- |
| `CMAKE_BUILD_TYPE=RelWithDebInfo` | Compiles `basically` with `-O3 -g -DNDEBUG` (configured in `cmake/test_compiler_options.cmake`). CPack has `CPACK_STRIP_FILES` set to `OFF`, so debug symbols are preserved in the packaged binary. |
| `BASICALLY_GENERIC_X64=ON` | Passes `-march=x86-64 -mtune=generic` to the compiler, runtime libraries (`basically_runtime`, `basically_runtime_static`), and `utf8proc` so the package runs on any x86-64 CPU. |
| `BASICALLY_STATIC_LIBS=ON` | Statically links LLVM, `zlib` and `zstd` into `basically` while keeping the system C/C++ runtime libraries (`libc`, `libm`, `libstdc++`, `libgcc_s`) dynamically linked. Requires static archives (LLVM's, `libz.a`, `libzstd.a`) to be installed.  Without it, `basically` uses the shared `libLLVM` when LLVM has one, which the machine that runs it then needs. |

## Package formats

`TGZ` (`.tar.gz`) is the default CPack generator. You can generate other formats without rebuilding:

```bash
cpack --config build-package/CPackConfig.cmake -G TXZ
cpack --config build-package/CPackConfig.cmake -G ZIP
```

Or pass `-DCPACK_GENERATOR="TGZ;TXZ"` during `cmake` configuration.

## Package layout

The installed/packaged directory is relocatable—`bin/basically` locates `../lib/basically` relative to its own executable path (following symlinks):

```text
basically-<version>-Linux/
├── bin/
│   └── basically                 # Compiler binary (-O3 -g)
├── lib/
│   └── basically/
│       ├── prelude/              # Language prelude (*.bas)
│       ├── std/                  # Standard library (.bas)
│       ├── libbasically_runtime.a
│       ├── libbasically_runtime.so
│       ├── libutf8proc.a
│       ├── libutf8proc.so
│       ├── LICENSE
│       └── utf8proc-LICENSE.md
└── share/
    ├── doc/
    │   └── basically/
    │       ├── doc/              # Language & library reference (*.md)
    │       ├── licenses/         # Third-party licenses (LLVM, utf8proc, zlib, zstd)
    │       ├── readme.md
    │       └── LICENSE
    └── basically/
        ├── examples/             # Example .bas programs
        └── tests/                # Test suite (.bas files and CMake runners)
```

## Verification

Check dynamic dependencies (should only show system runtime libraries and `linux-vdso`):

```bash
ldd build-package/basically
ldd build-package/runtime/libbasically_runtime.so
```

Check that debug info is present:

```bash
readelf -S build-package/basically | grep debug_info
```

Run the relocatable install test:

```bash
ctest --test-dir build-package -R "^install$" --output-on-failure
```

Test the extracted tarball directly:

```bash
tmpdir=$(mktemp -d)
tar -xzf build-package/basically-*-Linux.tar.gz -C "$tmpdir"
"$tmpdir"/basically-*-Linux/bin/basically -O2 -o "$tmpdir/hello" \
  "$tmpdir"/basically-*-Linux/share/basically/examples/hello.bas
"$tmpdir/hello"
rm -rf "$tmpdir"
```

## Portability note on system libraries

Because the system C and C++ runtime libraries (`libc`, `libm`, `libstdc++`, `libgcc_s`) remain dynamically linked, binaries built on a newer distro will require at least those runtime versions on target machines. If you need compatibility with older Linux distributions, run the build inside a container with an older baseline (e.g. Ubuntu LTS or Debian stable).
