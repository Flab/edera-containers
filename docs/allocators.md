# Allocators

[← Memory utilities](memory.md) · [README](../README.md) · [Arrays →](arrays.md)

An allocator owns raw memory and hands it out. Containers do not allocate by themselves:
they ask an allocator, either their own or a shared one.

| Allocator | One-line description | Thread-safe | Used by |
|---|---|---|---|
| [`linear_allocator`](#linear_allocator) | one buffer, a cursor that moves forward | no | `darray`, `dstack` |
| [`queue_allocator`](#queue_allocator) | one buffer, a front and a back cursor | no | standalone |
| [`blocks_allocator`](#blocks_allocator) | one buffer shared by many containers, one block each | yes | `sub_array`, `sub_hstable`, `blocks_ecs` |
| [`hooks_allocator`](#hooks_allocator) | a table of nodes, each one an independent buffer | yes | `hooks_array`, `hooks_hstable`, `ecs_manager` |
| [`pool_allocator`](#pool_allocator) | fixed slots, one region per type | yes | `object_pool` |

```mermaid
flowchart TD
    Q{"How many containers?"}
    Q -->|one| L["linear_allocator"]
    Q -->|many| T{"Many types, any order?"}
    T -->|yes| PA["pool_allocator"]
    T -->|no| B{"Lookup by name?"}
    B -->|no| BA["blocks_allocator"]
    B -->|yes| HA["hooks_allocator"]
```

All allocators:

- allocate **once** in `reserve()` and never reallocate by themselves. Growth is an explicit
  `expand()` call, when the allocator supports it;
- abort (`EDERA_MEM_ASSERT`) when you ask for more than the reserved space;
- print their state with `memory_log()` (see [memory logs](memory.md#memory-logs)).

---

## `linear_allocator`

[`edera/allocators/linear_allocator.h`](../edera/allocators/linear_allocator.h)

A buffer with a cursor. `allocate()` moves the cursor forward, `deallocate()` moves it back.
Memory is released in LIFO order, like a stack.

```mermaid
block-beta
    columns 3
    t["buffer"]:3
    used["used"]:1 free["free"]:2
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style used fill:#bfdbfe,stroke:#1e40af,color:#000
    style free fill:#f3f4f6,stroke:#6b7280,color:#000
```

The cursor is at the end of the used part: `allocate()` moves it right, `deallocate()` moves it left.

```cpp
edera::linear_allocator a;
a.reserve(1024, 16);          // size, alignment: the only allocation
void *x = a.allocate(100);    // moves the cursor, aborts if it does not fit
void *y = a.allocate(64, 32); // address rounded up to 32 first
a.deallocate(64);             // moves the cursor back by 64 bytes
a.expand(1024, 16);           // new buffer 1024 bytes bigger, content copied
a.clear();                    // cursor back to the start, keeps the memory
```

A typical use is the **scratch memory of one batch** in a deep learning loop: the temporaries
come from the allocator and one `clear()` releases all of them.

```cpp
edera::linear_allocator scratch;
scratch.reserve(64 * 1024 * 1024, 64);                       // once, at start

for(int batch = 0; batch < steps; ++batch){
    float *act  = static_cast<float *>(scratch.allocate(32 * 128 * sizeof(float), 64));
    float *grad = static_cast<float *>(scratch.allocate(32 * 128 * sizeof(float), 64));
    // ... forward and backward pass ...
    scratch.clear();                                         // all temporaries released
}
```

| Function | Description |
|---|---|
| `reserve(size, align)` | releases the old buffer and allocates a new one |
| `expand(size, align)` | a new buffer of `capacity() + size` bytes. The used bytes are copied, so **pointers into the old buffer are invalidated** |
| `allocate(size)` / `allocate(size, align)` | takes `size` bytes at the cursor |
| `deallocate(size)` | gives back the last `size` bytes. Does nothing when empty |
| `clear()` / `remove()` | cursor to the start / free the buffer |
| `capacity()`, `current_offset()`, `empty()`, `full()` | state |
| `data()`, `data(offset)`, `current()` | pointers |
| `copy(src, align)`, `move_from(src)` | copy is a byte copy, move leaves the source empty |

**Thread safety:** none. The allocator belongs to one container, so protect the container
with an external lock.

---

## `queue_allocator`

[`edera/allocators/queue_allocator.h`](../edera/allocators/queue_allocator.h)

A buffer with two cursors: `allocate()` advances the back, `deallocate()` advances the front.
Memory is released in FIFO order. When the queue empties, both cursors return to the start.

```mermaid
block-beta
    columns 4
    t["buffer"]:4
    rel["released"]:1 used["in use"]:2 free["free"]:1
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style rel fill:#f3f4f6,stroke:#6b7280,color:#000
    style used fill:#bfdbfe,stroke:#1e40af,color:#000
    style free fill:#f3f4f6,stroke:#6b7280,color:#000
```

`allocate()` adds at the right end of the used part. `deallocate()` releases from the left end (the front).

```cpp
edera::queue_allocator q;
q.reserve(256, 16);
q.allocate(64);
q.allocate(64);
q.deallocate(64);          // frees the oldest 64 bytes
// q.used_space() == 64
```

The buffer is **not circular**: released space at the start is reused only when the queue
becomes empty. `dqueue` and `xqueue` do not use it, they implement their own ring buffer.

**Thread safety:** none.

---

## `blocks_allocator`

[`edera/allocators/blocks_allocator.h`](../edera/allocators/blocks_allocator.h)

One buffer shared by many containers. Each container asks for a **block**: a typed sub-region
identified by an offset. A block stores an offset, not a pointer, so it stays valid when the
allocator moves the buffer in `expand()`.

```mermaid
block-beta
    columns 8
    t["one buffer"]:8
    b1["block 1"]:3 b2["block 2"]:2 b3["block 3"]:2 free["free"]:1
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style b1 fill:#bfdbfe,stroke:#1e40af,color:#000
    style b2 fill:#fde68a,stroke:#92400e,color:#000
    style b3 fill:#bbf7d0,stroke:#166534,color:#000
    style free fill:#f3f4f6,stroke:#6b7280,color:#000
```

Block 1 is a `sub_array<vec3>`, block 2 a `sub_hstable<int>`, block 3 a `sub_array<float>`.

```cpp
edera::blocks_allocator allocator;
allocator.reserve(4096);                                   // restarts from scratch
auto block = allocator.allocate_block(256);                // block_info (default alignment)
void *data = block.data();
allocator.expand(4096);                                    // buffer moves, blocks stay valid
```

You rarely call `allocate_block()` yourself: `sub_array::reserve(allocator, n)` and
`sub_hstable::reserve(allocator, n)` do it. See [arrays](arrays.md#sub_array) and
[hash tables](hash_tables.md#sub_hstable).

### Sizing the buffer

Each block starts at an aligned offset. Sum the aligned size of every block:

```cpp
allocator.reserve(
    edera::blocks_allocator::aligned_size(edera::sub_array<vec3>::calculate_array_size(100)) +
    edera::blocks_allocator::aligned_size(edera::sub_hstable<int>::calculate_table_size(50)));
```

An over-aligned `T` (`alignof(T) > EDERA_BLOCK_ALIGNMENT`) needs `alignof(T)` extra bytes.

### Rules

| Rule | |
|---|---|
| Lifetime | the allocator must outlive every container that uses its blocks |
| `reserve()` | restarts from scratch: every block allocated before is invalid |
| `expand()` | blocks stay valid, but **raw pointers and iterators are invalidated**, as with `std::vector` |
| Copy and move | forbidden |
| Alignment | at most the cache line (`EDERA_CACHE_LINE_SIZE`) |

### Thread safety

- `reserve()`, `expand()`, `allocate_block()`, `capacity()`, `offset()` and `memory_log()` are
  thread-safe: containers on different threads can take blocks from the same allocator.
- Reading block data is **not locked**, to keep it fast. When another thread may call
  `reserve()` or `expand()`, hold a shared guard around your work (one guard per batch, not
  per element):

```cpp
{
    auto guard = allocator.shared_access();     // many readers at once
    for(vec3 &p : positions)
        p.y -= 9.8f * dt;
}                                               // expand() waits until every guard is released
```

- Never call `reserve()` or `expand()` while holding a guard on the same thread: deadlock.
- `allocate_block()` may be called while holding a guard, since it does not move the buffer.
- Different blocks can be used by different threads. A single block and the container that owns it
  are not thread-safe: use an external lock.

---

## `hooks_allocator`

[`edera/allocators/hooks_allocator.h`](../edera/allocators/hooks_allocator.h)

A table of **nodes**. Each node owns its own buffer and has an id (a `signature` and an index),
so a container can find it by name at runtime. A node is exactly one cache line.

```mermaid
block-beta
    columns 3
    t["node table"]:3
    n0["node 0"] n1["node 1"] n2["free"]
    space:3
    b0["buffer 0"] b1["buffer 1"] space
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style n0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style n1 fill:#fde68a,stroke:#92400e,color:#000
    style n2 fill:#f3f4f6,stroke:#6b7280,color:#000
    style b0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style b1 fill:#fde68a,stroke:#92400e,color:#000
```

Node 0 has the signature of `position`, node 1 the signature of `velocity`, and node 2 is free. Each node owns its own buffer.

```cpp
edera::hooks_allocator allocator;
allocator.reserve(8);                                       // room for 8 nodes

edera::hooks_array<vec3> positions;
positions.reserve(allocator, 100, edera::hash_utils::hash_sdbm("position"));

edera::hooks_array<vec3> same;                              // another handle, found by name
same.initialize_from_signature(allocator, edera::hash_utils::hash_sdbm("position"));
if(same.valid()) { /* it sees the same elements */ }
```

| Function | Description |
|---|---|
| `reserve(numof_nodes)` | destroys the old nodes and allocates the table |
| `allocate()` | a new node |
| `allocate(signature)` | a new node with its id set under the lock: another thread's `find_node()` always sees a complete id. Reserve its memory with `node::reserve(n, sizeof)` |
| `deallocate()` | destroys the last node |
| `get_node(index)`, `find_node(signature)` | look up a node. `find_node` returns `nullptr` when there is none |
| `capacity()`, `size()`, `empty()`, `full()` | state of the table |
| `remove()` | destroys every node and frees the table |

A `node` has its own `reserve(n, sizeof_type)`, `expand(n)`, `allocate()`, `deallocate()`,
`clear()`, `data()` and size queries. Containers use them for you: use a node directly
only if you write your own container.

`hooks_array`, `hooks_hstable` and `ecs::component` are **handles**: they point to a node, they do not
own it. See [arrays](arrays.md#hooks_array).

### Thread safety

- Every `hooks_allocator` function is thread-safe.
- A node is owned by one container: node functions are not thread-safe.
- `remove()` and `reserve()` destroy the nodes: no other thread may use them meanwhile.
- Changing a node's id after `allocate(signature)` must not overlap a `find_node()`.

---

## `pool_allocator`

[`edera/allocators/pool_allocator.h`](../edera/allocators/pool_allocator.h)

Fixed-size slots. You declare the types and how many slots each one gets, in one call.
The allocator reserves one buffer split in **regions**, one region per type. `allocate()` and
`deallocate()` take and return a slot in any order, in O(1). It manages memory only: it never
builds or destroys objects ([`object_pool`](object_pool.md) does).

```mermaid
block-beta
    columns 5
    t["one buffer"]:5
    r0["vec3 x 10"]:3 r1["int x 4"]:2
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style r0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style r1 fill:#fde68a,stroke:#92400e,color:#000
```

Two regions: 10 slots of `vec3` and 4 slots of `int`. Each region also keeps a list of its free slots and one flag per slot that says if it is allocated.

```cpp
edera::pool_allocator pool;
const edera::pool_allocator::region_layout layouts[] = {
    edera::pool_allocator::layout<vec3>(10),     // 10 slots of vec3
    edera::pool_allocator::layout<int>(4)};      // 4 slots of int
pool.reserve(layouts, 2);

const size_t region = pool.find_region(edera::type_id<vec3>());
void *slot = pool.allocate(region);                  // aborts if the region is full
const size_t index = pool.slot_index(region, slot);  // validates the pointer
pool.deallocate_index(region, index);
```

| Function | Description |
|---|---|
| `reserve(layouts, n)` | every type declared once. One allocation. Restarts from scratch |
| `reset()` | every slot free again, layout kept |
| `find_region(type_id)` | the region index, or `numof_regions()` if the type is not declared |
| `allocate(region)` | a free slot |
| `deallocate(region, ptr)` | validates `ptr` and frees the slot |
| `slot_index(region, ptr)` | the slot index. Aborts if `ptr` is not the start of an allocated slot of the region (double free, foreign pointer, pointer inside a slot) |
| `deallocate_index(region, index)` | frees a slot already validated by `slot_index()`: one check instead of two |
| `is_allocated(region, index)`, `slot(region, index)` | slot queries |
| `size(region)`, `capacity(region)`, `empty()`, `numof_regions()`, `allocation_size()` | state |

Copy is forbidden, move is allowed.

### Thread safety

- `allocate()`, `deallocate()`, `deallocate_index()`, `size()`, `empty()` and `memory_log()`
  take an internal mutex.
- `slot_index()` and `is_allocated()` need no lock.
- Slots never move: an object in a slot is used without any lock of the allocator. An object
  shared by threads needs its own lock.
- `reserve()`, `reset()`, `remove()`, move and the destructor change the whole buffer: no
  other thread may use the allocator meanwhile.

---

## Where next

- [Arrays](arrays.md): the containers built on these allocators.
- [Object pool](object_pool.md): the typed layer over `pool_allocator`.
