# Hash tables

[← Stacks and queues](stack_queue.md) · [README](../README.md) · [Strings →](strings.md)

Four hash tables with the same API and the same algorithm. They differ only in where their
memory lives:

| Type | Header | Memory |
|---|---|---|
| [`xhstable<T, N>`](#the-four-tables) | [`fix_hstable.h`](../edera/hash_table/fix_hstable.h) | inside the object, room for `N` elements |
| [`dhstable<T>`](#the-four-tables) | [`dyn_hstable.h`](../edera/hash_table/dyn_hstable.h) | heap, reserved up front |
| [`sub_hstable<T>`](#the-four-tables) | [`sub_hstable.h`](../edera/hash_table/sub_hstable.h) | a block of a `blocks_allocator` |
| [`hooks_hstable<T>`](#the-four-tables) | [`hooks_hstable.h`](../edera/hash_table/hooks_hstable.h) | a node of a `hooks_allocator` |

The algorithm lives in [`hstable_core.h`](../edera/hash_table/hstable_core.h). Each table owns
only its memory.

```cpp
edera::dhstable<int> scores;
scores.reserve(64);                 // room for 64 elements at load <= 7/8

scores.insert("alice", 10);         // returns T*, or nullptr if the key is already there
scores.insert(42u, 7);              // an integer key works too
if(int *s = scores.find("alice"))   // nullptr if the key is missing
    *s += 5;
scores.remove("alice");             // false if the key was not there
```

---

## Keys

- A key is a **`uint32_t` hash**. A `const char*` is hashed with `hash_sdbm`
  ([memory utilities](memory.md#hash_utils)). Two strings with the same hash are the same key.
- **Key 0 means "empty slot".** `insert(0, ...)` aborts, `find(0)` returns `nullptr`.
  `hash_sdbm` never returns 0.
- The first slot tried for a key is its **low bits**, like `std::unordered_map` with a
  power-of-two number of buckets. Hashes and sequential integers spread well. Integers that differ
  only in their high bits (for example multiples of 1024) collide: hash them first.

A **token vocabulary** is a table from the hash of a token to its id:

```cpp
edera::dhstable<uint32_t> vocab;
vocab.reserve(50000);                            // room for 50,000 tokens

uint32_t next_id = 0;
for(const char *token : {"hello", "world", "the"}){
    if(vocab.insert(token, next_id) == nullptr)  // already there, or the hashes collide
        std::printf("duplicate or colliding token: %s\n", token);
    else
        ++next_id;
}
```

---

## Layout

One buffer: a block of keys, then a block of values.

```mermaid
block-beta
    columns 6
    kt["keys"]:6
    k0["7"] k1["0"] k2["12"] k3["0"] k4["31"] k5["..."]
    vt["values"]:6
    v0["val"] v1["-"] v2["val"] v3["-"] v4["val"] v5["..."]
    style kt fill:#e5e7eb,stroke:#374151,color:#000
    style vt fill:#e5e7eb,stroke:#374151,color:#000
    style k0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style k1 fill:#f3f4f6,stroke:#6b7280,color:#000
    style k2 fill:#bfdbfe,stroke:#1e40af,color:#000
    style k3 fill:#f3f4f6,stroke:#6b7280,color:#000
    style k4 fill:#bfdbfe,stroke:#1e40af,color:#000
    style k5 fill:#f3f4f6,stroke:#6b7280,color:#000
    style v0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style v1 fill:#f3f4f6,stroke:#6b7280,color:#000
    style v2 fill:#bfdbfe,stroke:#1e40af,color:#000
    style v3 fill:#f3f4f6,stroke:#6b7280,color:#000
    style v4 fill:#bfdbfe,stroke:#1e40af,color:#000
    style v5 fill:#f3f4f6,stroke:#6b7280,color:#000
```

Each value (`val`) is in the same slot as its key above it. A key of 0 means the slot is empty. Keys are `uint32_t`, values are `T`.

- A lookup reads **only the keys**: 16 keys per cache line.
- Values are raw memory. Only live elements are constructed, and `T` needs no default
  constructor.
- `capacity()` counts slots, a power of two. `reserve(n)` picks the smallest capacity that
  keeps `n` elements at a **load of at most 7/8**. The memory is `capacity() * (4 + sizeof(T))` bytes.

---

## Probing

Open addressing with **Robin Hood linear probing**. A key goes to its home slot, or the next
one free. When a key finds an element that is closer to its own home than the new key is to its
home, they swap, so every cluster stays **sorted by home slot**.

```mermaid
flowchart TD
    A["slot = key & mask"] --> B{"Key in this slot?"}
    B -->|yes| F(["found"])
    B -->|no| C{"Stop here?"}
    C -->|yes| M(["not found"])
    C -->|no| D["next slot"]
    D --> B
```

"Stop here?" is yes when the slot is empty, or when the key in it is nearer to its own home slot than our key would be: because of the ordering, our key cannot be further on. That ends a failed search early. Removal uses **backward shift deletion**: the following
elements that are not in their home slide back by one, so there are no tombstones and
removing never slows later lookups.

Because `insert()` and `remove()` move elements of a cluster, **pointers from `find()` and `insert()` stay
valid only until the next `insert()`, `remove()`, `clear()`, `reserve()` or `expand()`**.

`T`'s move constructor must not throw in `insert()`, `remove()` and `expand()`: a throw there leaves the table broken.
A throwing constructor in `emplace()` itself is handled and leaves the table unchanged.

---

## The four tables

All tables:

| Function | Description |
|---|---|
| `insert(key, value)`, `emplace(key, args...)` | `T*`, or `nullptr` if the key is already there (the old value is kept). A **new** key in a full table aborts |
| `remove(key)` | `true` if the key was there |
| `find(key)` | `T*`, `nullptr` if missing (`const` version too) |
| `contains(key)` | `bool` |
| `clear()` | destroys every element, keeps the memory |
| `size()`, `capacity()`, `empty()`, `full()` | state |

`key` is a `const char*` or a `uint32_t`.

### `xhstable<T, N>`

Memory inside the object: `capacity()` is the smallest power of two keeping `N` elements at load ≤ 7/8.
`sizeof ≈ capacity() * (4 + sizeof(T))`, so a large `N` can overflow the stack. Copy and move are
O(capacity).

### `dhstable<T>`

```cpp
edera::dhstable<int> t;
t.reserve(64);        // destroys the elements, restarts from scratch
t.expand(64);         // rehashes everything into room for 64 MORE elements
```

`expand(n)` gives room for `n` elements beyond what the current capacity holds at load 7/8, and moves every element
to a new buffer. Copy is deep and keeps the capacity. Move is O(1).

### `sub_hstable<T>`

A table in a block of a [`blocks_allocator`](allocators.md#blocks_allocator), used like
[`sub_array`](arrays.md#sub_array):

```cpp
edera::blocks_allocator allocator;
allocator.reserve(edera::blocks_allocator::aligned_size(
        edera::sub_hstable<int>::calculate_table_size(50)));

edera::sub_hstable<int> t;
t.reserve(allocator, 50);
t.insert("player", 1);
```

- `calculate_table_size(n)` gives the bytes of a table for `n` elements.
- The block is fixed: a new key in a full table aborts.
- `set_block()` accepts only a block built by a `sub_hstable<T>` of the same `T`.
- No copy, O(1) move, `T` must be [trivially relocatable](memory.md#is_trivially_relocatablet).
  The memory belongs to the allocator, which must outlive the table. Two tables must never hold the same block with live elements.
- Thread safety: as for `sub_array`. Different tables can run on different threads, and a
  single one needs a lock. Hold `allocator.shared_access()` if another thread may `reserve()` or `expand()` the allocator.

### `hooks_hstable<T>`

A **handle** to a table stored in a node of a [`hooks_allocator`](allocators.md#hooks_allocator),
used like [`hooks_array`](arrays.md#hooks_array):

```cpp
edera::hooks_allocator allocator;
allocator.reserve(8);

edera::hooks_hstable<int> t;
t.reserve(allocator, 32, edera::hash_utils::hash_sdbm("table"));
t.insert("a", 1);

edera::hooks_hstable<int> same;
same.initialize_from_signature(allocator, edera::hash_utils::hash_sdbm("table"));
if(same.valid())
    int *a = same.find("a");
```

- `expand(n)` rehashes into room for `n` more elements. Pointers of every handle on the node are invalidated.
- Handle semantics, null handle, and thread-safety rules are the same as for
  [`hooks_array`](arrays.md#hooks_array): the destructor destroys nothing, copies see the same table, check `valid()`.
- Use the node only through the `hooks_hstable`: calling `node::expand()` or `node::allocate()` by hand breaks the table.

---

## Thread safety

No table is thread-safe by itself: protect a shared table with an external lock. The allocator-level
rules of `sub_hstable` and `hooks_hstable` are the ones of their allocators.

## Where next

- [ECS](ecs.md) uses a hash table to map entities to their component data.
