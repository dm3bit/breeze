# Breeze

Breeze is a lightweight, standalone behavior tree library written in C17,
designed primarily for game AI.

The project emphasizes simplicity, correctness, predictable execution,
explicit memory ownership, and a convenient C API.

> **Project status:** Early development. The public API and implementation
> are not yet stable.

## Design Goals

- Native, idiomatic C17.
- No external production dependencies.
- Simple and expressive public API.
- Explicit memory ownership.
- Shared, immutable behavior tree definitions.
- Independent execution instances.
- Deterministic execution semantics.
- Allocation-free tree ticking.
- Support for running actions, reactive behavior, and interruption.
- Portable across Linux, Windows, and macOS.
- Straightforward integration with game engines and ECS frameworks.

## Project Structure

```text
breeze/
├── include/       # Public API
├── src/           # Library implementation
├── tests/         # Unit tests
├── benchmarks/    # Performance benchmarks
├── examples/      # Example applications
└── vendors/       # Development dependencies
```

## Requirements

- C17-compatible compiler
- CMake 3.20 or newer
- Git

Development dependencies:

- [Unity](https://github.com/ThrowTheSwitch/Unity) — unit testing
- [ubench](https://github.com/sheredom/ubench.h) — benchmarking

Development dependencies are managed through Git submodules and are not
required to build the production library.

## Getting Started

Initialize development dependencies:

```sh
git submodule update --init --recursive
```

### Building

CMake 3.20+ and a C17 compiler are required. From the repository root:

```sh
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/examples/breeze_guard
```

### Integration

Breeze can be integrated into an existing CMake project:

```cmake
set(BREEZE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BREEZE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BREEZE_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/breeze)
add_executable(game main.c)
target_link_libraries(game PRIVATE breeze::breeze)
```

Include `<breeze.h>`. See [examples/minimal.c](examples/minimal.c) for a complete three-tick action and [examples/guard.c](examples/guard.c) for a shared-tree simulation.

### Running Tests

```sh
cmake -S . -B build/debug \
    -DCMAKE_BUILD_TYPE=Debug \
    -DBREEZE_BUILD_TESTS=ON

cmake --build build/debug --parallel

ctest --test-dir build/debug --output-on-failure
```

### Running Benchmarks

```sh
cmake -S . -B build/benchmark-release \
    -DCMAKE_BUILD_TYPE=Release \
    -DBREEZE_BUILD_TESTS=OFF \
    -DBREEZE_BUILD_BENCHMARKS=ON

cmake --build build/benchmark-release --parallel

./build/benchmark-release/benchmarks/bench_breeze
```

### Sanitizer Testing

```sh
cmake -S . -B build/sanitizers \
    -DCMAKE_BUILD_TYPE=Debug \
    -DBREEZE_BUILD_TESTS=ON \
    -DBREEZE_ENABLE_SANITIZERS=ON

cmake --build build/sanitizers --parallel

ctest --test-dir build/sanitizers --output-on-failure
```

## CMake Options

| Option | Description | Default |
|---|---|---|
| `BREEZE_BUILD_TESTS` | Build unit tests | ON when standalone |
| `BREEZE_BUILD_BENCHMARKS` | Build benchmarks | OFF |
| `BREEZE_BUILD_EXAMPLES` | Build examples | OFF |
| `BREEZE_ENABLE_SANITIZERS` | Enable AddressSanitizer and UndefinedBehaviorSanitizer | OFF |
| `BREEZE_ENABLE_LTO` | Enable link-time optimization | OFF |

## Development Philosophy

Breeze follows a correctness-first engineering approach.

- Prefer simple solutions over unnecessary abstractions.
- Establish clear execution semantics before implementation.
- Maintain deterministic and reproducible tests.
- Measure performance before introducing optimizations.
- Favor maintainability and API usability over speculative improvements.
- Keep the core library independent of application-specific functionality.

See [PROJECT_GUIDELINES.md](PROJECT_GUIDELINES.md) for the project charter
and engineering guidelines.

## License

Breeze is licensed under the MIT License.

See [LICENSE](LICENSE) for details.