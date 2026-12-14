# splinter

splinter is a small Python interpreter written in C++20. It is intended as an educational project rather than a drop-in replacement for CPython, and it currently supports a focused subset of Python.

## Build

splinter uses CMake. Run the following commands from the project directory:

```sh
cmake -S . -B build
cmake --build build
```

## Run the tests

The lexer and interpreter tests are included in the CMake build. Run them with CTest:

```sh
ctest --test-dir build --output-on-failure
```

## Run Python source

The `splinter` executable accepts Python source through a file or standard input.

Run an existing example:

```sh
./build/splinter examples/hello.py
```

Pipe source directly to the executable:

```sh
echo "print(1 + 2 * 3)" | ./build/splinter
```

## Supported features

- Integer and decimal literals
- Strings, lists, `True`, `False`, and `None`
- Variables and assignment
- Arithmetic, comparison and Boolean expressions
- `print(...)`, `len(...)`, and `range(...)`
- `if`/`elif`/`else` statements
- `while` and `for` loops
- Functions with parameters and `return`
- Numeric list indexing
- Comments

## Current limitations

splinter does not currently support Python modules, classes, dictionaries, exceptions, comprehensions, decorators, generators or asynchronous syntax. It also does not implement the complete CPython standard library. The project does not embed or wrap CPython.