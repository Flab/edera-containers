# Object pool

[← Strings](strings.md) · [README](../README.md) · [ECS →](ecs.md)

[`object_pool`](../edera/pool/object_pool.h) keeps **objects of different types in one fixed,
pre-declared space**. You declare every type and how many objects of that type can live
together. Objects are then built and destroyed in any order, in O(1), with no allocation.

It is meant for things like particles, bullets and enemies: a few types, a bounded number of live
objects, and constant births and deaths.

```mermaid
block-beta
    columns 6
    op["object_pool"]:6
    pa["pool_allocator"]:6
    r0["bullet"]:2 r1["enemy"]:2 r2["particle"]:2
    style op fill:#fde68a,stroke:#92400e,color:#000
    style pa fill:#e5e7eb,stroke:#374151,color:#000
    style r0 fill:#bfdbfe,stroke:#1e40af,color:#000
    style r1 fill:#fde68a,stroke:#92400e,color:#000
    style r2 fill:#bbf7d0,stroke:#166534,color:#000
```

In this example the regions hold up to 256 bullets, 32 enemies and 1024 particles.

```cpp
#include "edera/pool/object_pool.h"

struct bullet { float x, y; };
struct enemy  { int hp; };

edera::object_pool pool;
pool.reserve({edera::object_pool::layout<bullet>(256),    // up to 256 bullets
              edera::object_pool::layout<enemy>(32)});    // up to 32 enemies

bullet *b = pool.allocate<bullet>(1.f, 2.f);              // builds bullet{1, 2}
enemy  *e = pool.allocate<enemy>(100);
pool.deallocate(b);                                       // destroys it, frees the slot
```

---

## API

| Function | Description |
|---|---|
| `reserve(layouts)` | declares the types. Accepts an initializer list, an array, or a pointer and a count. Restarts from scratch: live objects are destroyed first |
| `allocate<T>(args...)` | builds a `T` in a free slot of its region and returns the pointer. Uses `T(args...)`, or `T{args...}` for aggregates. A region with no free slot **aborts** |
| `deallocate(T*)` | destroys the object and frees its slot, in any order |
| `clear()` | destroys every live object, keeps the layout |
| `size<T>()`, `capacity<T>()` | live objects / slots of a type |
| `empty()`, `numof_types()`, `allocation_size()` | whole pool |
| `contains_type<T>()` | `true` if the type was declared |
| `log()`, `log(file)` | prints the allocator state |

`allocate<T>()` and `deallocate()` of a type that was not declared abort.

`deallocate()` validates the pointer **before** it destroys anything. It aborts on a
pointer that is not the start of a live slot of that type (double free, foreign pointer, pointer inside a
slot), so a bad pointer cannot corrupt the pool.

If the constructor of `T` throws, the slot is given back.

### Layouts

`object_pool::layout<T>(count)` builds the description of one type. It also records how to destroy
`T` (nothing for trivially destructible types). `T` must be an object type: not a reference or an
array.

### Lifetime and move

- **Copy is forbidden, move is allowed.**
- The destructor destroys every live object.
- Objects **never move**: a pointer from `allocate()` stays valid until you `deallocate()` it,
  or call `clear()` or `reserve()`.

---

## Thread safety

The locking lives in the [`pool_allocator`](allocators.md#pool_allocator):

- `allocate<T>()`, `deallocate()`, `size<T>()` and `empty()` are **thread-safe**: many threads can
  build and destroy objects in the same pool. A deallocation takes the lock once.
- Using an object needs no lock of the pool, since objects never move. An object shared by threads needs its own
  lock.
- `reserve()`, `clear()`, move and the destructor change the whole pool: no other thread may use it
  meanwhile.

---

## Where next

- [Allocators](allocators.md#pool_allocator): how the slots and regions are managed.
- [ECS](ecs.md)
