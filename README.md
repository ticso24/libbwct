# libbwct

libbwct is a generic C++ library used by [BWCT](https://www.bwct.de) software

## Installation

```sh
cmake .
make
make install
```

Assertions and debug checks are enabled by default, to build without them:

```sh
cmake -DBWCT_DEBUG=OFF .
```

## Tests

The tests are not built by default:

```sh
cmake -DBWCT_TESTS=ON -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

With AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
cmake -DBWCT_TESTS=ON -DCMAKE_CXX_FLAGS="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined" -B build-asan
```

GitHub runs them for each push and pull request with g++ and clang++, and
with the sanitizers, see `.github/workflows/tests.yml`.

## Source Code

The source code is available under
  * GitHub: <https://github.com/ticso24/libbwct>

## License
BSD

