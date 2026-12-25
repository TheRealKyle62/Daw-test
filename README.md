# DAW for Windows

A native, Pro Tools-style audio workstation in C++20. One `DAW.exe`, nothing to install. In development.

**Download:** the newest test build is under Releases, named `native-latest`. It needs 64-bit Windows 10 or later and a processor with AVX2 (most since 2013). The program is not signed, so Windows may warn before it opens.

This is a clean rewrite. It shares a repository with the browser version on `main`, but no code.

## Build

```sh
cmake -S . -B build -G Ninja && ninja -C build && ./build/daw_tests                                   # tests, on Linux
cmake -S . -B win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake && ninja -C win                    # DAW.exe, needs mingw-w64
```

- [What it has to cover](docs/CHECKLIST.md)
- [Rules for working on it](docs/CONTRACTS.md)
- Third-party code and licences are in `third_party`.
