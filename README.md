# hotsmap

A fast open-addressing hash map for **C++98** (and every later standard).
Header-only, no dependencies, available as a single file.

```cpp
#include "hotsmap.hpp"

hotsmap::HashMap<std::string, int> stock;
stock["apple"] += 12;
stock.insert_or_assign("pear", 3);

if (stock.contains("apple"))
    std::cout << stock.at("apple") << '\n';

for (hotsmap::HashMap<std::string, int>::iterator it = stock.begin(); it != stock.end(); ++it)
    std::cout << it->first << " = " << it->second << '\n';
```

## Why this one

- **Compiles with `-std=c++98 -Wall -Wextra -Werror -pedantic`** (and C++11/14/17/20). No `long long` warnings, no `std::iterator`, no `ULL` literals.
- **`std::unordered_map`-like interface**: `find`, `count`, `contains`, `at`, `operator[]`, `insert`, `insert_or_assign`, `erase` (key / iterator / range), `equal_range`, `reserve`, `rehash`, `swap`, `==`, const-correct iterators, a `KeyEqual` template parameter...
- **Cache-friendly layout**: one metadata byte per slot (empty / tombstone / 7-bit hash tag), flat slot array, linear probing, power-of-two capacity.
- **Robust against weak hash functions**: every hash goes through an avalanche step, so `i * 4096` style keys or a sloppy user hasher do not pile into a few slots.
- **Exception safe**: insertions, `operator[]`, `reserve`, `rehash`, copy and assignment give the strong guarantee. Verified with injected failures.
- **Tested**: unit tests, exception-injection tests, and differential fuzzing against `std::map`; run under ASan/UBSan on C++98 → C++20.

## Installing

### Single header (simplest)

Copy [`single_include/hotsmap.hpp`](single_include/hotsmap.hpp) into your project and `#include "hotsmap.hpp"`.

It is generated from the sources:

```sh
python3 scripts/amalgamate.py          # regenerate single_include/hotsmap.hpp
python3 scripts/amalgamate.py --check  # CI: fail if it is out of date
```

The script follows the project-local `#include`s depth-first, pastes each file once, strips the per-file include guards, and hoists/deduplicates system includes (includes inside `#if` blocks, like `<initializer_list>`, stay in place). The output is deterministic.

### Multi-header

Add `include/` to your include path and `#include <hotsmap/hotsmap.hpp>`.

### CMake

```cmake
add_subdirectory(hotsmap)                      # or FetchContent_Declare(...)
target_link_libraries(my_target PRIVATE hotsmap::hotsmap)
```

## API at a glance

`template <class Key, class Value, class HashFunctor = Hash<Key>, class KeyEqual = std::equal_to<Key>> class HashMap`

| Area | Members |
|---|---|
| Construction | `HashMap()`, `HashMap(capacity [, max_load, growth])`, `HashMap(capacity, hasher [, key_equal])`, `HashMap(first, last)`, copy; C++11: move, `initializer_list` |
| Lookup | `find`, `count`, `contains`, `at` (throws `std::out_of_range`), `operator[]`, `get_or(key, fallback)`, `equal_range` |
| Insertion | `insert(value)` → `pair<iterator,bool>` (never overwrites), `insert(first, last)`, `insert_or_assign(key, value)` |
| Removal | `erase(key)` → count, `erase(iterator)` → next iterator, `erase(first, last)`, `clear` |
| Capacity | `size`, `empty`, `max_size`, `capacity` (slots), `load_factor`, `max_load_factor` (get/set), `reserve(n)`, `rehash(slots)`, `shrink_to_fit` |
| Observers | `hash_function`, `key_eq` |
| Other | `swap`, free `swap`, `==`, `!=`, `begin/end/cbegin/cend`, `check_invariants()` (debug) |

`value_type` is `std::pair<const Key, Value>`: keys cannot be modified through an iterator.

### Hashing

`hotsmap::Hash<T>` is the default hasher (C++98 has no `std::hash`). Built in: all integral types, `bool`, `wchar_t`, `float`, `double`, `long double`, any pointer, `std::basic_string`, `std::pair` of supported types.

```cpp
// Your own hasher...
struct PointHash {
    std::size_t operator()(const Point& p) const {
        std::size_t seed = hotsmap::Hash<int>()(p.x);
        hotsmap::hash_combine(seed, hotsmap::Hash<int>()(p.y));
        return seed;
    }
};
hotsmap::HashMap<Point, Tile, PointHash> board;

// ...or specialise hotsmap::Hash<Point>, or for enums:
enum Color { RED, GREEN };
HOTSMAP_HASH_ENUM(Color)
```

C strings: pointers hash **by address** (like `std::hash`). To compare by content use
`HashMap<const char*, V, hotsmap::CStringHash, hotsmap::CStringEqual>` (the strings must outlive the map).

An unsupported key type fails at compile time (`Hash<Foo>` is an incomplete type). See [`examples/custom_keys.cpp`](examples/custom_keys.cpp).

## Guarantees and caveats

- **Invalidation**: inserting a *new* key may rehash and invalidates all iterators, pointers and references. `erase` only invalidates the erased element. `reserve`, `rehash` and `shrink_to_fit` invalidate everything. After `reserve(n)`, inserting up to `n` elements does not rehash.
- **Complexity**: average O(1) find / insert / erase; amortised O(1) insertion; iteration is O(capacity).
- **Iteration order** is unspecified and changes on rehash.
- **C++98 has no move semantics**: growing the table copies the elements. In C++11+ the map itself is movable (O(1)), but elements are still copied on rehash.
- `Key` and `Value` must be copy-constructible; their destructors must not throw. `operator[]` also needs a default-constructible `Value`; `==` needs `Value::operator==`.
- Not provided (on purpose): allocators, node handles (`extract`/`merge`), the bucket interface, heterogeneous lookup, `emplace`.
- Not thread-safe (same rules as the standard containers).

## Design notes

- Slot metadata: `0xFF` empty, `0xFE` tombstone, otherwise the top 7 bits of the hash. Comparing the tag first avoids most key comparisons.
- The slot index uses the *low* bits of the mixed hash and the tag the *high* bits, so the two are independent.
- Erasing a slot whose probe-chain successor is empty leaves **no tombstone**, which keeps insert/erase churn from slowly poisoning the table.
- `used + tombstones < capacity` always holds, so a probe always terminates on an empty slot. When the fill limit is reached the table grows, or — if it is mostly tombstones — is rebuilt at the same size.
- `growth_factor` is rounded up to a power of two (so effectively 2×, 4×, …). Defaults: `max_load_factor = 0.65`, `growth_factor = 2`. Override with `HOTSMAP_DEFAULT_MAX_LOAD_FACTOR` / `HOTSMAP_DEFAULT_GROWTH_FACTOR` before including.
- Inserting a key or value that lives inside the map itself is safe even when it triggers a rehash.

## Performance

`make bench` compares hotsmap with `std::unordered_map` (random `unsigned` keys, `int` values, plus `std::string` keys). Ratio = hotsmap time / std time, so **below 1.0 means hotsmap is faster**. Measured with g++ 13, `-O2`, C++11, on a noisy single-core VM, best of 9 runs, for N = 1 000 / 100 000 / 1 000 000:

| Operation | Ratio |
|---|---|
| insert, no `reserve` | 0.13 – 0.26 |
| insert after `reserve` | 0.07 – 0.09 |
| find, key present | 0.28 – 0.42 |
| find, key absent | 0.40 – 0.58 |
| erase | 0.11 – 0.19 |
| iterate | 0.12 – 1.15 (parity at N = 1 000) |
| insert + erase churn | 0.43 – 0.80 |
| keys `0..N-1`: insert / find | 0.34 – 0.88 / 0.63 – 1.13 |
| keys `i * 4096`: insert + find | 0.24 – 0.85 |
| `std::string` (~20 chars): insert / insert after `reserve` / find | 0.99 – 1.46 / 0.95 / 0.56 – 0.66 |

Memory for 1 000 000 `int -> int` entries: about 19 bytes per element (`std::unordered_map`: about 36).

Where it is **not** faster: finds on sequential integer keys are on par with `std::unordered_map` (its identity hash is ideal for them), and `std::string` insertions without `reserve` are on par or slower, because C++98/11 growth has to copy every string. Treat the numbers as indicative: run `make bench` on your machine.

Tuning: call `reserve(n)` before bulk insertions. `growth_factor` defaults to 2 (smaller tables); `HashMap(0, 0.65f, 4.0f)` or `-DHOTSMAP_DEFAULT_GROWTH_FACTOR=4.0f` trades roughly twice the memory for fewer rehashes when you cannot reserve.

## Building the tests

```sh
make test                        # g++, -std=c++98, strict warnings
make test-single                 # same tests against the single header
make matrix                      # c++98, 11, 14, 17, 20
make sanitize                    # ASan + UBSan
make CXX=clang++ STD=c++17 test
make examples
make check-single
make bench                       # hotsmap vs std::unordered_map
```

or with CMake: `cmake -S . -B build && cmake --build build && ctest --test-dir build`.

### Layout

```
include/hotsmap/        headers (config, hash, hashmap, detail/)
single_include/         generated single header (committed)
scripts/amalgamate.py   header merger
tests/                  unit, exception-safety and fuzz tests
examples/               basic usage, custom keys
benchmarks/             hotsmap vs std::unordered_map
```

## Migrating from the pre-1.0 headers

| Before | Now |
|---|---|
| `#include "HashMap.hpp"`, global `HashMap`, `Hash` | `#include <hotsmap/hotsmap.hpp>`, `hotsmap::HashMap`, `hotsmap::Hash` (add `using hotsmap::HashMap;` if you like) |
| `insert(key, value)` (overwrote) | `insert_or_assign(key, value)`; `insert(pair)` follows `std::unordered_map` and does **not** overwrite |
| `contain(key)` | `contains(key)` (`contain` kept as an alias) |
| `erase(key)` returned `bool` | returns the number of erased elements (`0`/`1`; still usable in an `if`) |
| `at()` threw `std::runtime_error` | throws `std::out_of_range` |
| `Optional.hpp` | removed: it was never used by `HashMap`; only its aligned-storage helper was, now `hotsmap/detail/raw_storage.hpp` |
| `Hash<const char*>` hashed by content (but compared by pointer) | hashes by address; use `CStringHash` + `CStringEqual` for content |
| `HashMap(size_t capacity, ...)` implicit | `explicit` |

## License

MIT, see [LICENSE](LICENSE).
