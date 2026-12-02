# edera

A C++17 container library with **predictable memory**, written for game engines and
deep learning runtimes.

In edera, memory is reserved up front and then used as it is. A container never reallocates
behind your back: inserting into a full container aborts with a clear message, and growth
happens only when you ask for it (`expand()`, `push_expand()`). You always know when memory
is allocated, how much is allocated, and where.

```cpp
#include "edera/array/dyn_array.h"
#include "edera/hash_table/dyn_hstable.h"

struct vec3 { float x, y, z; };

edera::darray<vec3> points;
points.reserve(1024);                  // the only allocation
points.emplace(1.f, 2.f, 3.f);         // never allocates: aborts if full
if(points.full())
    points.expand(1024);               // growth is explicit
for(vec3 &p : points)
    p.x += 1.f;

edera::dhstable<int> scores;
scores.reserve(64);
scores.insert("alice", 10);            // nullptr if the key is already there
if(int *s = scores.find("alice"))
    *s += 5;
```

---

## Contents

- [Features](#features)
- [Design principles](#design-principles)
- [Library overview](#library-overview)
- [Choosing a container](#choosing-a-container)
- [Examples](#examples)
- [Errors and checks](#errors-and-checks)
- [Thread safety](#thread-safety)
- [Building](#building)
- [Using edera in your project](#using-edera-in-your-project)
- [Tests and benchmarks](#tests-and-benchmarks)
- [Project layout](#project-layout)
- [Documentation](#documentation)
- [License](#license)

---

## Features

- **Explicit memory.** You reserve memory once. Inserts never allocate, and growth is always a
  call you can see in the code.
- **Five allocators.** A linear allocator, a FIFO allocator, a shared block buffer, a node
  table and a multi-type pool, each with a clear ownership and threading model.
- **Containers for every placement.** The same container comes in several versions:
  inside the object, on the heap, in a block of a shared buffer, or in a node found by name.
- **Fast hash tables.** Open addressing with Robin Hood probing, backward shift deletion
  (no tombstones) and power-of-two capacities. Keys and values are stored in separate
  arrays, so a lookup reads only the keys.
- **ECS.** Two entity-component systems are included: `ecs_manager` (growable) and
  `blocks_ecs` (everything in one preallocated block).
- **Checks in Release.** Bounds, overflow and null checks stay on in Release builds,
  and each check costs a compare and a jump.
- **No exceptions.** The library never throws or catches. It works with `-fno-exceptions`,
  and stays consistent when a constructor of `T` throws.
- **Portable.** Builds with Clang and libc++ on Linux, macOS, Windows (llvm-mingw) and
  WebAssembly (Emscripten).

---

## Design principles

| Principle | What it means in practice |
|---|---|
| Memory is projected at initialization | `reserve()` allocates once. `push()`, `insert()` and `emplace()` never allocate. |
| Growth is explicit | `expand(n)`, or `push_expand()` / `emplace_expand()`, which name the reallocation. |
| Simple design, caller responsibility | No hidden machinery to prevent misuse. The rules are documented, and cheap safety checks stay on. |
| No exceptions | Errors abort with a message. Exception safety uses RAII guards, never `try`/`catch`. |
| Locking lives in the allocator | Shared allocators lock themselves. Single containers are not thread-safe. |
| Never slower than the STL | Containers with a standard counterpart are benchmarked against it. |

---

## Library overview

### Naming

The prefix of a container name tells where its memory lives:

| Prefix | Memory | Examples |
|---|---|---|
| `k` | exactly `N` elements inside the object, always alive | `karray`, `kstring` |
| `x` | up to `N` elements inside the object, no allocation | `xarray`, `xstack`, `xqueue`, `xhstable`, `xstring` |
| `d` | heap buffer, explicit growth | `darray`, `dstack`, `dqueue`, `dhstable`, `dstring` |
| `sub_` | a block of a shared `blocks_allocator` | `sub_array`, `sub_hstable` |
| `hooks_` | a handle to a node of a `hooks_allocator` | `hooks_array`, `hooks_hstable` |

### Modules

| Module | Contents | Documentation |
|---|---|---|
| `memory` | aligned allocation, checked size arithmetic, asserts, traits, hashing | [docs/memory.md](docs/memory.md) |
| `allocators` | `linear_allocator`, `queue_allocator`, `blocks_allocator`, `hooks_allocator`, `pool_allocator` | [docs/allocators.md](docs/allocators.md) |
| `array` | `karray`, `xarray`, `darray`, `sub_array`, `hooks_array`, `bit_array` | [docs/arrays.md](docs/arrays.md) |
| `stack`, `queue` | `xstack`, `dstack`, `xqueue`, `dqueue` | [docs/stack_queue.md](docs/stack_queue.md) |
| `hash_table` | `xhstable`, `dhstable`, `sub_hstable`, `hooks_hstable` | [docs/hash_tables.md](docs/hash_tables.md) |
| `strings` | `kstring`, `xstring`, `dstring` | [docs/strings.md](docs/strings.md) |
| `pool` | `object_pool` | [docs/object_pool.md](docs/object_pool.md) |
| `ecs` | `ecs_manager`, `component`, `blocks_ecs`, `block_component` | [docs/ecs.md](docs/ecs.md) |

### Where the memory of each container comes from

Each row is one kind of memory, with the containers that use it:

```mermaid
block-beta
    columns 2
    h1["memory"] h2["containers"]
    m1["inside the object"] c1["karray, xarray, bit_array, xstack, xqueue, xhstable, xstring"]
    m2["own heap buffer"] c2["darray, dstack, dqueue, dhstable, dstring"]
    m3["blocks_allocator"] c3["sub_array, sub_hstable, blocks_ecs"]
    m4["hooks_allocator"] c4["hooks_array, hooks_hstable, ecs_manager"]
    m5["pool_allocator"] c5["object_pool"]
    style h1 fill:#e5e7eb,stroke:#374151,color:#000
    style h2 fill:#e5e7eb,stroke:#374151,color:#000
    style m1 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m2 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m3 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m4 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m5 fill:#bfdbfe,stroke:#1e40af,color:#000
    style c1 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c2 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c3 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c4 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c5 fill:#f3f4f6,stroke:#6b7280,color:#000
```

`queue_allocator` is a standalone FIFO allocator. No container in the library is built on it.

---

## Choosing a container

```mermaid
flowchart TD
    S{"Many types?"}
    S -->|yes| OP["object_pool"]
    S -->|no| F{"Fixed max size?"}
    F -->|"yes, always full"| K["karray"]
    F -->|"yes, 0 to N"| X["xarray, xstack, xqueue, xhstable, xstring"]
    F -->|no| D{"Shared buffer?"}
    D -->|no| DY["darray, dstack, dqueue, dhstable, dstring"]
    D -->|yes| G{"Lookup by name?"}
    G -->|no| SU["sub_array, sub_hstable"]
    G -->|yes| HO["hooks_array, hooks_hstable"]
```

---

## Examples

### Many containers in one buffer

A `blocks_allocator` holds a single buffer. Each `sub_` container owns a typed block of it.
Sum the block sizes to reserve the exact amount of memory:

```cpp
#include "edera/allocators/blocks_allocator.h"
#include "edera/array/sub_array.h"
#include "edera/hash_table/sub_hstable.h"

using namespace edera;

blocks_allocator allocator;
allocator.reserve(blocks_allocator::aligned_size(sub_array<vec3>::calculate_array_size(100)) +
                  blocks_allocator::aligned_size(sub_hstable<int>::calculate_table_size(50)));

sub_array<vec3> positions;
positions.reserve(allocator, 100);      // a block of the shared buffer
sub_hstable<int> ids;
ids.reserve(allocator, 50);             // the next block

positions.push(vec3{0, 0, 0});
ids.insert("player", 1);
```

### Objects of different types in a fixed space (game engines)

```cpp
#include "edera/pool/object_pool.h"

struct bullet { float x, y; };
struct enemy  { int hp; };

edera::object_pool pool;
pool.reserve({edera::object_pool::layout<bullet>(256),    // up to 256 bullets
              edera::object_pool::layout<enemy>(32)});    // up to 32 enemies

bullet *b = pool.allocate<bullet>(1.f, 2.f);
enemy  *e = pool.allocate<enemy>(100);
pool.deallocate(b);                     // any order, O(1)
```

### An ECS in one allocation (game engines)

```cpp
#include "edera/ecs/blocks_ecs.h"

struct position { float x, y; };
struct velocity { float x, y; };

using game_ecs = edera::ecs::blocks_ecs<position, velocity>;

game_ecs::layout l;
l.set_entities(1000)
 .set_component<position>(1000)
 .set_component<velocity>(800);
game_ecs world{l};                      // one allocation of l.calculate_size() bytes

edera::ecs::entity e = world.create_entity("player");
world.get<position>().push(position{0, 0}, e);
world.get<velocity>().push(velocity{1, 2}, e);

auto &pos = world.get<position>();
auto &vel = world.get<velocity>();
for(size_t i = 0; i < pos.size(); ++i){
    if(velocity *v = vel.find(pos.entity_at(i))){
        pos[i].x += v->x;
        pos[i].y += v->y;
    }
}
```

### A model in one allocation (deep learning)

The weights and biases of every layer live in one buffer, allocated when the model is loaded.
Inference then never allocates:

```cpp
#include "edera/allocators/blocks_allocator.h"
#include "edera/array/sub_array.h"

using edera::blocks_allocator;
using edera::sub_array;

// y = W x + b, W is row major
void dense(const float *x, size_t n_in, const sub_array<float> &w, const sub_array<float> &b, float *y)
{
    const float *wd = w.data();
    for(size_t o = 0; o < b.size(); ++o){
        float sum = b[o];
        for(size_t i = 0; i < n_in; ++i)
            sum += wd[o * n_in + i] * x[i];
        y[o] = sum;
    }
}

// when the model is loaded:
const size_t n_in = 784, hidden = 128, n_out = 10;

blocks_allocator arena;
arena.reserve(
    blocks_allocator::aligned_size(sub_array<float>::calculate_array_size(n_in * hidden)) +
    blocks_allocator::aligned_size(sub_array<float>::calculate_array_size(hidden)) +
    blocks_allocator::aligned_size(sub_array<float>::calculate_array_size(hidden * n_out)) +
    blocks_allocator::aligned_size(sub_array<float>::calculate_array_size(n_out)));

sub_array<float> w1, b1, w2, b2;
w1.reserve_and_init(arena, n_in * hidden);       // zero-filled
b1.reserve_and_init(arena, hidden);
w2.reserve_and_init(arena, hidden * n_out);
b2.reserve_and_init(arena, n_out);
```

### Token vocabulary (deep learning)

```cpp
#include "edera/hash_table/dyn_hstable.h"

edera::dhstable<uint32_t> vocab;
vocab.reserve(50000);                            // room for 50,000 tokens

uint32_t next_id = 0;
for(const char *token : {"hello", "world", "the"}){
    if(vocab.insert(token, next_id) == nullptr)  // the token is already there, or its hash collides
        std::printf("duplicate or colliding token: %s\n", token);
    else
        ++next_id;
}

if(const uint32_t *id = vocab.find("world"))     // nullptr if the token is unknown
    std::printf("%u\n", *id);
```

### Replay buffer (reinforcement learning)

A fixed-size FIFO that forgets its oldest transition when it is full:

```cpp
#include "edera/queue/dyn_queue.h"

struct transition { float state[4]; int action; float reward; };

edera::dqueue<transition> buffer{10000};

void store(const transition &t)
{
    if(buffer.full())
        buffer.pop();                            // drop the oldest
    buffer.push(t);
}
```

### Scratch memory for a batch (deep learning)

Temporaries of one batch come from a linear allocator and are all released with one `clear()`:

```cpp
#include "edera/allocators/linear_allocator.h"

edera::linear_allocator scratch;
scratch.reserve(64 * 1024 * 1024, 64);           // once, at start

for(int batch = 0; batch < steps; ++batch){
    float *act  = static_cast<float *>(scratch.allocate(32 * 128 * sizeof(float), 64));
    float *grad = static_cast<float *>(scratch.allocate(32 * 128 * sizeof(float), 64));
    // ... forward and backward pass ...
    scratch.clear();                             // every temporary released at once
}
```

---

## Errors and checks

edera has two kinds of checks, defined in [`edera/memory/memory.h`](edera/memory/memory.h):

| Check | When it is active | Used for |
|---|---|---|
| `EDERA_MEM_ASSERT` | always, also in Release | bounds, size overflow, null pointers, full containers, invalid arguments |
| `EDERA_DEBUG_ASSERT` | only when `EDERA_DEBUG` is set (CMake sets it in Debug) | expensive checks |

A failed check prints what failed and where, then calls `std::abort()`:

```
----MEMORY ERROR----
	EXPRESSION: m_size < N
	FUNCTION: T *edera::xarray<int, 4>::_emplace(ARGS &&...) [T = int, N = 4, ARGS = <const int &>]
	FILE: edera/array/fix_array.h
	LINE: 224
```

Some mistakes are caught at compile time. Clang's `diagnose_if` rejects a literal `0` size
(`darray<int> a{0}`) or a literal `nullptr` string. A `static_assert` rejects types that a
container cannot handle safely, for example a non-relocatable `T` in a block container.

Memory allocation failures abort too. Nothing in edera throws.

---

## Thread safety

edera follows one rule: **locking lives in the allocator**.

| What | Thread-safe? |
|---|---|
| A single container (`darray`, `xhstable`, `dstring`, ...) | No. Protect a shared container with an external lock. |
| `blocks_allocator`, `hooks_allocator`, `pool_allocator` | Yes. Many containers on different threads can allocate from the same allocator. |
| Block data of a `blocks_allocator` while another thread may `reserve()` / `expand()` it | Hold `allocator.shared_access()` around the work (one lock per batch). |
| `object_pool` | `allocate()` and `deallocate()` are thread-safe. Objects never move. |
| `ecs_manager`, `blocks_ecs` | Changes lock by themselves. Readers hold `shared_access()` around a batch. |
| `linear_allocator`, `queue_allocator` | No. Each one is owned by a single container. |

```cpp
{
    auto guard = allocator.shared_access();   // many readers at once
    for(vec3 &p : positions)
        p.y -= 9.8f * dt;
}                                             // expand() waits until every guard is released
```

The threading rules are tested under ThreadSanitizer. See each module page for the details.

---

## Building

### Requirements

- **Clang** (Clang, AppleClang or Emscripten). GCC and MSVC / clang-cl are not supported:
  the code uses Clang-only attributes.
- **libc++** as the standard library (the default on macOS, llvm-mingw and Emscripten).
- **CMake 3.21** or newer.
- **C++17**.

### Build and test

```sh
CC=clang CXX=clang++ cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build
```

### Options

| Option | Default | Description |
|---|---|---|
| `EDERA_BUILD_TESTS` | ON when top-level | Unit tests (downloads GoogleTest 1.17.0) |
| `EDERA_BUILD_EXAMPLES` | ON when top-level | The example in `examples/` |
| `EDERA_BUILD_BENCHMARKS` | OFF | Benchmarks (downloads Google Benchmark) |
| `EDERA_USE_LIBCXX` | ON | Adds `-stdlib=libc++` on Linux |
| `EDERA_SANITIZERS` | OFF | AddressSanitizer + UndefinedBehaviorSanitizer |
| `EDERA_SANITIZE_THREAD` | OFF | ThreadSanitizer (cannot be combined with `EDERA_SANITIZERS`) |

### Configuration macros

Define them before including edera headers, or with `target_compile_definitions`:

| Macro | Default | Description |
|---|---|---|
| `EDERA_CACHE_LINE_SIZE` | `64` | Alignment of the `blocks_allocator` buffer, `hooks_allocator` nodes and hash table buffers |
| `EDERA_BLOCK_ALIGNMENT` | `alignof(std::max_align_t)` | Default alignment of a `blocks_allocator` block |
| `EDERA_DEBUG` | `1` in CMake Debug builds | Enables `EDERA_DEBUG_ASSERT` |

---

## Using edera in your project

edera is a static library with the CMake target `edera::edera`. Headers are included from
the project root, for example `#include "edera/array/dyn_array.h"`.

With `add_subdirectory`:

```cmake
add_subdirectory(external/edera)
target_link_libraries(my_game PRIVATE edera::edera)
```

With `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(edera
        GIT_REPOSITORY https://github.com/Flab/edera-containers.git
        GIT_TAG        main)
FetchContent_MakeAvailable(edera)
target_link_libraries(my_game PRIVATE edera::edera)
```

Tests and examples are built only when edera is the top-level project.

---

## Tests and benchmarks

The tests use **GoogleTest**, with one executable per module (`edera_tests_<module>`). They
cover the API, the error paths (with death tests), exception safety with throwing types, and
concurrent use under ThreadSanitizer.

```sh
# AddressSanitizer + UndefinedBehaviorSanitizer
CC=clang CXX=clang++ cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DEDERA_SANITIZERS=ON
cmake --build build-asan -j && ctest --test-dir build-asan

# ThreadSanitizer
CC=clang CXX=clang++ cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DEDERA_SANITIZE_THREAD=ON
cmake --build build-tsan -j && ctest --test-dir build-tsan
```

The benchmarks use **Google Benchmark** and compare each container with its standard library
counterpart (`std::vector`, `std::array`, `std::bitset`, `std::queue`, `std::unordered_map`,
`std::string`, `std::pmr` pools, `new`/`delete`):

```sh
CC=clang CXX=clang++ cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DEDERA_BUILD_BENCHMARKS=ON
cmake --build build-bench -j
./build-bench/benchmarks/edera_bench_hash_table --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

For stable numbers, pin the benchmark to one core (`taskset -c 2 ...` on Linux).

---

## Project layout

```
edera/
├── memory/        mem utilities, asserts, relocatable trait, type_id, hashing, debug log
├── allocators/    linear, queue, blocks, hooks, pool allocators
├── array/         karray, xarray, darray, sub_array, hooks_array, bit_array
├── stack/         xstack, dstack
├── queue/         xqueue, dqueue
├── hash_table/    hstable_core, xhstable, dhstable, sub_hstable, hooks_hstable
├── strings/       kstring, xstring, dstring
├── pool/          object_pool
└── ecs/           entities, components, ecs_manager, blocks_ecs
tests/             GoogleTest suites, one folder per module
benchmarks/        Google Benchmark suites, one folder per module
examples/          a small program using block containers
docs/              documentation, one page per module
```

---

## Documentation

- [Memory utilities](docs/memory.md): `mem`, asserts, `is_trivially_relocatable`, `type_id`, `hash_utils`, memory logs
- [Allocators](docs/allocators.md): memory layouts, lifetime rules and thread model of every allocator
- [Arrays](docs/arrays.md): `karray`, `xarray`, `darray`, `sub_array`, `hooks_array`, `bit_array`
- [Stacks and queues](docs/stack_queue.md): `xstack`, `dstack`, `xqueue`, `dqueue`
- [Hash tables](docs/hash_tables.md): layout, Robin Hood probing, the four tables
- [Strings](docs/strings.md): `kstring`, `xstring`, `dstring`
- [Object pool](docs/object_pool.md): `object_pool` over `pool_allocator`
- [ECS](docs/ecs.md): `ecs_manager` and `blocks_ecs`

---

## License

edera is released under the [MIT License](LICENSE).

Copyright (c) 2018-2026 Fabio Gagliardi
