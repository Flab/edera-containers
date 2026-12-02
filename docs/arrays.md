# Arrays

[← Allocators](allocators.md) · [README](../README.md) · [Stacks and queues →](stack_queue.md)

Six array types, split by where their memory lives:

| Type | Header | Memory | Size |
|---|---|---|---|
| [`karray<T, N>`](#karray) | [`kns_array.h`](../edera/array/kns_array.h) | inside the object | exactly `N`, always alive |
| [`xarray<T, N>`](#xarray) | [`fix_array.h`](../edera/array/fix_array.h) | inside the object | up to `N` |
| [`darray<T>`](#darray) | [`dyn_array.h`](../edera/array/dyn_array.h) | heap (`linear_allocator`) | reserved, grows on request |
| [`sub_array<T>`](#sub_array) | [`sub_array.h`](../edera/array/sub_array.h) | a block of a `blocks_allocator` | fixed by the block |
| [`hooks_array<T>`](#hooks_array) | [`hooks_array.h`](../edera/array/hooks_array.h) | a node of a `hooks_allocator` | fixed by the node, `expand()` on request |
| [`bit_array<N>`](#bit_array) | [`bit_array.h`](../edera/array/bit_array.h) | inside the object | `N` bits |

```mermaid
block-beta
    columns 2
    h1["memory"] h2["array"]
    m1["inside the object"] c1["karray, xarray, bit_array"]
    m2["own heap buffer"] c2["darray"]
    m3["blocks_allocator"] c3["sub_array"]
    m4["hooks_allocator"] c4["hooks_array"]
    style h1 fill:#e5e7eb,stroke:#374151,color:#000
    style h2 fill:#e5e7eb,stroke:#374151,color:#000
    style m1 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m2 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m3 fill:#bfdbfe,stroke:#1e40af,color:#000
    style m4 fill:#bfdbfe,stroke:#1e40af,color:#000
    style c1 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c2 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c3 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c4 fill:#f3f4f6,stroke:#6b7280,color:#000
```

## Rules shared by every array

- **Bounds checks stay on in Release.** `operator[]` aborts on an index past `size()`.
  The check prevents loop vectorization: in hot loops use range-for, iterators or `data()`.
- **Iterators are `T*`.** They work with `std::sort`, `std::find`, range-for, and so on.
- **A full array aborts on `push()` / `emplace()`.** Check `full()` first, or use the explicit
  growth functions where they exist.
- **Elements are really constructed and destroyed.** Only live elements exist, `T` needs no default
  constructor, and the destructor of `T` runs in `pop()`, `clear()` and the container destructor.
- **`emplace()` builds in place.** It uses `T(args...)`, or `T{args...}` for aggregates
  (`struct vec3 {float x, y, z;}`), like the standard `emplace_back`.
- **No exceptions are used.** If a constructor of `T` throws, the container is left unchanged, with
  nothing leaked.
- **Not thread-safe by themselves.** Protect a shared array with a lock. See each type below
  for the allocator-level rules.

---

## `karray`

`N` elements stored in the object, all alive from construction to destruction. It is a
`std::array` with a bounds-checked `operator[]`.

```cpp
edera::karray<int, 4> a{{1, 2, 3, 4}};     // copy-constructed from a C array
edera::karray<float, 16> m{};              // {} zero-initializes: a bare karray<float,16> leaves floats uninitialized
a[2] = 7;
for(int v : a) { /* ... */ }

edera::karray<uint32_t, 4> shape{{1, 3, 224, 224}};   // the shape of a tensor: always 4 values
```

- `sizeof(karray) == N * sizeof(T)`. Trivially copyable when `T` is.
- Move and copy are O(n).
- A large `N` as a local variable can overflow the stack.
- Different elements can be used from different threads at once. The same element needs a lock.

---

## `xarray`

Up to `N` elements in a raw buffer inside the object. No allocation, ever.

```cpp
edera::xarray<vec3, 8> a;
a.emplace(1.f, 2.f, 3.f);
a.push(vec3{4, 5, 6});
if(!a.full())
    a.push(vec3{7, 8, 9});
a.pop();                      // does nothing on an empty array
```

| Function | Description |
|---|---|
| `push(v)`, `emplace(args...)` | append. A full array aborts |
| `pop()` | destroys the last element. Does nothing when empty |
| `clear()` | destroys every element |
| `size()`, `capacity()` (always `N`), `empty()`, `full()` | state |
| `data()`, `operator[]`, `begin()`, `end()` | access |

Move and copy are O(n): every element is moved or copied one by one. `sizeof(xarray) ≈
N * sizeof(T)`.

---

## `darray`

An array on the heap. **All memory is reserved up front**, then used as it is.

```cpp
edera::darray<vec3> a;
a.reserve(1024);               // the only allocation
a.emplace(1.f, 2.f, 3.f);      // never allocates: aborts if full
a.push(vec3{4, 5, 6});

if(a.full())
    a.expand(1024);            // room for 1024 more, elements kept
a.push_expand(vec3{7, 8, 9});  // the same, but doubles a full array by itself
```

| Function | Description |
|---|---|
| `darray(n)`, `reserve(n)` | allocate room for `n` elements. `reserve` destroys the elements it holds and restarts from scratch |
| `expand(n)` | room for `n` **more** elements. Elements are moved to a new buffer |
| `push`, `emplace` | append. A full array aborts |
| `push_expand`, `emplace_expand` | like `push` / `emplace`, but a full array doubles its capacity (or goes to 1 if empty). The name tells you a reallocation can happen |
| `insert()` | appends a value-initialized element (zero for trivial types) and returns an iterator |
| `append(other)` | copies every element of `other`, growing exactly as much as needed |
| `pop()`, `clear()` | remove the last element / every element |
| `size()`, `capacity()`, `empty()`, `full()`, `allocation_size()` | state (`allocation_size()` is in bytes) |
| `data()`, `operator[]`, `at(i)`, `begin()`, `end()` | access. `at(i)` returns an iterator (`i == size()` is allowed) |
| `log()`, `log(file)` | prints the allocator state |

A second template parameter sets the alignment: `darray<float, 32>` (a power of two, at least `alignof(T)`).

**Invalidation.** `expand()` moves the elements: pointers, references and iterators taken
before it are invalidated, as with `std::vector`. `push_expand()` and `emplace_expand()` can
do it as well. Both build the new value *before* growing, so
`a.push_expand(a[0])` is safe.

**Copy and move.** Copy is element by element and keeps the capacity. Move is O(1): it hands over the buffer.

---

## `sub_array`

An array in a **block** of a shared [`blocks_allocator`](allocators.md#blocks_allocator). One
allocator buffer holds many arrays and hash tables, each of its own type.

```cpp
edera::blocks_allocator allocator;
allocator.reserve(edera::blocks_allocator::aligned_size(
        edera::sub_array<vec3>::calculate_array_size(100)));

edera::sub_array<vec3> a;
a.reserve(allocator, 100);        // takes a block of 100 elements
a.push(vec3{1, 2, 3});
```

A `sub_array` is not a view like `std::span`. It constructs and destroys its elements, and holds
a handle to its block (allocator + offset), not the memory itself.

```mermaid
block-beta
    columns 4
    bt["blocks_allocator buffer"]:4
    mine["sub_array block"]:2 other["other blocks"]:2
    style bt fill:#e5e7eb,stroke:#374151,color:#000
    style mine fill:#bfdbfe,stroke:#1e40af,color:#000
    style other fill:#f3f4f6,stroke:#6b7280,color:#000
```

The `sub_array` holds the allocator and the offset of its block (the other blocks belong to other containers), so it stays valid when the allocator moves the buffer.

| Function | Description |
|---|---|
| `calculate_array_size(n)` | bytes for `n` elements (checked), for sizing the allocator |
| `reserve(allocator, n)` | takes a block, empty. Returns the `block_info` |
| `reserve_and_init(allocator, n)` | takes a block and value-initializes `n` elements |
| `get_block()`, `set_block(block)` | hand a block over |
| `push`, `emplace`, `pop`, `clear` | as `xarray`. `push` past `capacity()` aborts |
| `size()`, `capacity()`, `capacity_byte()`, `empty()`, `full()` | state |
| `data()`, `operator[]`, `at(i)`, `begin()`, `end()` | access |

Rules:

- **Ownership.** The memory belongs to the allocator, which must outlive the array. The array owns only the lifetime
  of its elements: it never frees memory.
- **No copy.** It would share the block. **Move** is O(1) and leaves the source empty.
- **Two arrays must never hold the same block with live elements** (both would destroy them).
- **`T` must be trivially relocatable** ([why](memory.md#is_trivially_relocatablet)), because
  `blocks_allocator::expand()` moves the buffer with `memcpy`. After an `expand()`, pointers
  and iterators are invalidated, while the array itself stays valid.
- **Thread safety.** Different `sub_array`s can be used by different threads. A single one
  needs a lock. If another thread may call `reserve()` or `expand()` on the allocator, hold
  `allocator.shared_access()` while you work.

### Example: the weights of a model

Every layer takes a block of the same allocator, so the whole model is one allocation:

```cpp
edera::blocks_allocator arena;
arena.reserve(
    edera::blocks_allocator::aligned_size(edera::sub_array<float>::calculate_array_size(784 * 128)) +
    edera::blocks_allocator::aligned_size(edera::sub_array<float>::calculate_array_size(128)));

edera::sub_array<float> weights, bias;
weights.reserve_and_init(arena, 784 * 128);      // zero-filled
bias.reserve_and_init(arena, 128);

const float *w = weights.data();                 // plain pointer for the hot loops
```

---

## `hooks_array`

A **handle** to an array stored in a node of a [`hooks_allocator`](allocators.md#hooks_allocator).
The node can be found by a signature, so the array can be hooked from any place that knows the allocator.

```cpp
edera::hooks_allocator allocator;
allocator.reserve(8);

edera::hooks_array<vec3> a;
a.reserve(allocator, 100, edera::hash_utils::hash_sdbm("position"));
a.push(vec3{1, 2, 3});

edera::hooks_array<vec3> b;                                   // elsewhere in the program
b.initialize_from_signature(allocator, edera::hash_utils::hash_sdbm("position"));
if(b.valid())
    b[0].x = 5.f;                                             // the same element as a[0]
```

| Function | Description |
|---|---|
| `reserve(allocator, n, signature)` | creates a node with the given signature and `n` elements |
| `initialize_from_index(allocator, i)`, `initialize_from_signature(allocator, sig)` | hook an existing node |
| `valid()` | false until the handle hooks a node |
| `expand(n)` | `n` more elements. Moves the buffer: invalidates pointers of **every** handle on the node |
| `push`, `emplace`, `pop`, `insert`, `clear` | as `darray` |
| `size()`, `capacity()`, `empty()`, `full()`, `data()`, `operator[]`, `begin()`, `end()` | as `darray` |

Rules:

- **Handle semantics.** Copying copies the handle: both see the same elements. The destructor
  destroys nothing: elements are destroyed only by `clear()`, `pop()` and a new `reserve()`.
  For a `T` with a destructor, call `clear()` before the allocator removes the node.
- **Null handle.** A handle is null until `reserve()` or `initialize_from_*`. Only `clear()` and
  `valid()` accept a null handle. `initialize_from_signature` leaves it null when no node has
  that signature: always check `valid()`.
- **`T` must be trivially relocatable**, as for `sub_array`.
- **Thread safety.** Different handles can `reserve()` in parallel on the same allocator, also while other
  threads look up nodes. A handle found by lookup must not be used before the `reserve()` that
  created its node has returned. A second `reserve()` of the same handle changes the node's
  signature: no lookup may run meanwhile. Handles on the same node on different threads need a lock.

---

## `bit_array`

`N` bits packed in `ceil(N / 8)` bytes inside the object.

```cpp
edera::bit_array<100> bits;        // all zero
bits.set_bit(3);
bool b = bits[3];                  // true
bits.clear_bit(3);
bits.fill();                       // every bit on
bits.set_byte(0, 0b10100000);      // bits 0 and 2

edera::bit_array<512> mask;        // attention mask: 1 = real token, 0 = padding
for(size_t i = 0; i < length; ++i)
    mask.set_bit(i);
```

- Bit 0 is the **most significant bit** of byte 0. `set_byte(i, v)` writes bits `8*i .. 8*i+7`.
- Bits past `N` in the last byte stay off, so `==` compares only real bits.
- Every index is bounds checked, also in Release. The whole API is `constexpr`.
- **Thread safety.** Setting one bit rewrites its whole byte: two threads can work only on bits of
  *different bytes*. Bits of the same byte need a lock even when they are different.

---

## Choosing an array

```mermaid
flowchart TD
    S{"Fixed max size?"}
    S -->|"yes, always full"| K["karray"]
    S -->|"yes, 0 to N"| X["xarray"]
    S -->|no| M{"Shared buffer?"}
    M -->|no| D["darray"]
    M -->|yes| C{"Lookup by name?"}
    C -->|no| S2["sub_array"]
    C -->|yes| H["hooks_array"]
```

## Where next

- [Hash tables](hash_tables.md) use the same block and node models.
- [ECS](ecs.md) combines `sub_array` / `hooks_array` with hash tables.
