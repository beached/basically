# Packaging `basically`

This guide describes how to build a redistributable, relocatable package of the `basically` compiler (compiled with `-O3 -g`), its runtime/standard libraries, documentation, examples, and tests using CMake and CPack.

## Quick start (generic x86-64, static non-libc dependencies)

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
| `BASICALLY_STATIC_LIBS=ON` | Statically links non-libc dependencies (`libstdc++`, `libgcc`, `zlib`, `zstd`) into `basically` and `libstdc++`/`libgcc` into `libbasically_runtime.so`, leaving only glibc (`libc.so.6`, `libm.so.6`, dynamic loader) dynamically linked. Requires static archives (`libz.a`, `libzstd.a`, `libstdc++.a`, `libgcc.a`) to be installed. |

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
│       ├── libstdc++.a           # Bundled so linking user programs only needs cc
│       ├── LICENSE
│       └── utf8proc-LICENSE.md
└── share/
    ├── doc/
    │   └── basically/
    │       ├── doc/              # Language & library reference (*.md)
    │       ├── readme.md
    │       └── LICENSE
    └── basically/
        ├── examples/             # Example .bas programs
        └── tests/                # Test suite (.bas files and CMake runners)
```

## Verification

Check dynamic dependencies (should only show glibc libraries and `linux-vdso`):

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

## Portability note on glibc

Because `libc` and `libm` remain dynamically linked, binaries built on a newer glibc will require at least that glibc version on target machines. If you need compatibility with older Linux distributions, run the build inside a container with an older baseline glibc (e.g. Ubuntu LTS or Debian stable).
