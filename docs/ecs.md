# ECS

[← Object pool](object_pool.md) · [README](../README.md)

An entity-component system stores **data by component type** (all positions together, all velocities
together) so a system can walk one packed array. edera has two implementations:

| | [`ecs_manager`](#ecs_manager) | [`blocks_ecs`](#blocks_ecs) |
|---|---|---|
| Header | [`ecs/ecs.h`](../edera/ecs/ecs.h) | [`ecs/blocks_ecs.h`](../edera/ecs/blocks_ecs.h) |
| Component types | chosen at runtime, by signature | fixed at compile time: `blocks_ecs<position, velocity>` |
| Memory | `hooks_allocator` nodes: one buffer per part, can `expand()` | **one allocation** made in the constructor, never grows |
| Use when | you register components at runtime or need to grow | you know the sizes at start and want one block |

Both share the same ideas:

- An **entity** is the hash of its name (`hash_sdbm`). The empty entity has hash 0.
- A **component** stores the `T` values of the entities that have it, packed.
- Names are unique: creating a name that is already there returns an empty entity.
- Memory is explicit: a full component or entity table aborts, nothing grows by itself.

```mermaid
block-beta
    columns 3
    t["component"]:3
    a["table"] b["list"] c["data"]
    a2["entity to index"] b2["index to entity"] c2["T values, packed"]
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style a fill:#bfdbfe,stroke:#1e40af,color:#000
    style b fill:#fde68a,stroke:#92400e,color:#000
    style c fill:#bbf7d0,stroke:#166534,color:#000
    style a2 fill:#f3f4f6,stroke:#6b7280,color:#000
    style b2 fill:#f3f4f6,stroke:#6b7280,color:#000
    style c2 fill:#f3f4f6,stroke:#6b7280,color:#000
```

Each entity is found in the table, which gives the index of its value in the data. The list gives, for each index, the entity that owns it.

`pop()` moves the **last** element into the hole, so indices and pointers change. The table is
updated to match.

---

## Entities

```cpp
using edera::ecs::entity;

entity e = world.create_entity("player");   // hash of "player"
e.empty();                                  // false
world.entity_name(e);                       // const entity::name*  (xstring<52>), nullptr if gone
world.destroy_entity(e);                    // removes only the name
```

`destroy_entity()` removes only the name. **Pop the entity's components first**: they are
not touched.

---

## `ecs_manager`

The entities and the memory of every component.

```cpp
#include "edera/ecs/ecs.h"

struct health { int hp; };

edera::ecs::ecs_manager world;
world.reserve_entities(100);
world.register_component<health>(100, "health");      // once per signature

edera::ecs::entity e = world.create_entity("player");
auto hp = world.get_component<health>("health");      // a handle, see valid()
hp.push(health{100}, e);                              // nullptr if e already has it

{
    auto guard = world.shared_access();               // see Thread safety
    for(health &h : hp)
        h.hp -= 1;
}
```

| Function | Description |
|---|---|
| `reserve_entities(n)` | destroys every entity and reserves room for `n` |
| `expand_entities(n)` | room for `n` more |
| `create_entity(name)` | the entity, or an empty one if the name (or its hash) is taken. A full table aborts: check `entities_full()` |
| `destroy_entity(e)` | `false` if the entity is not there |
| `entity_name(e)`, `contains_entity(e)`, `numof_entities()`, `entities_full()` | queries |
| `register_component<T>(n, signature)` | reserves `n` elements for a component. Returns its index. A signature can be registered once, and at most `k_max_components` (128) components exist |
| `get_component<T>(index)`, `get_component<T>(signature)` | a handle. A signature never registered gives a **null handle** (check `valid()`). `T` must have the registered size |
| `numof_components()` | |
| `instance()` | a global manager. Local managers work too |

### `component<T>`

A handle: copies see the same data, the destructor frees nothing (the memory belongs to the
manager). `T` must be **trivially destructible** (the manager never runs destructors) and **trivially relocatable**
(`expand()` moves bytes).

| Function | Description |
|---|---|
| `push(value, entity)` | `T*`, or `nullptr` if the entity already has it. A full component aborts: check `full()` and `expand()` |
| `pop(entity)` | `false` if the entity does not have it |
| `find(entity)`, `contains(entity)` | `T*` / `bool` |
| `begin()`, `end()`, `operator[]`, `get_array()` | iterate the packed data in a system |
| `entity_at(index)` | the entity that owns element `index` |
| `expand(n)` | room for `n` more. **Invalidates pointers** |
| `valid()`, `size()`, `capacity()`, `empty()`, `full()` | state |

---

## `blocks_ecs`

The same idea in **one preallocated block**. Component types are template arguments, and a **layout**
object collects the sizes first.

```cpp
#include "edera/ecs/blocks_ecs.h"

struct position { float x, y; };
struct velocity { float x, y; };

using game_ecs = edera::ecs::blocks_ecs<position, velocity>;

game_ecs::layout l;                       // what you use and how many
l.set_entities(1000)
 .set_component<position>(1000)
 .set_component<velocity>(800);
game_ecs world{l};                        // one allocation of l.calculate_size() bytes

edera::ecs::entity e = world.create_entity("player");
world.get<position>().push(position{0, 0}, e);
world.get<velocity>().emplace(e, 1.f, 2.f);

auto &pos = world.get<position>();
auto &vel = world.get<velocity>();
for(size_t i = 0; i < pos.size(); ++i){
    if(velocity *v = vel.find(pos.entity_at(i))){
        pos[i].x += v->x;
        pos[i].y += v->y;
    }
}
```

```mermaid
block-beta
    columns 5
    t["one buffer"]:5
    n["names"]:1 p["position"]:2 v["velocity"]:2
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style n fill:#f3f4f6,stroke:#6b7280,color:#000
    style p fill:#bfdbfe,stroke:#1e40af,color:#000
    style v fill:#fde68a,stroke:#92400e,color:#000
```

Each component has three parts inside its block: the table, the list and the data.

- Every number is set in the layout and the ecs **never allocates again**. `create_entity()` past
  `set_entities()` and `push()` into a full component abort.
- Every component of the list must get a number greater than 0 (it catches a forgotten
  `set_component`).
- `get<T>()` of a type that is not in the list **does not compile**. It returns a
  `block_component<T>&`: it is owned by the ecs, never copied.
- Same API as `component<T>`, plus `emplace(entity, args...)`. `T` can have a destructor: it runs in `pop()` and when
  the ecs is destroyed. `T` must be trivially relocatable.
- The ecs is not copyable or movable.

---

## Thread safety

Both ECS follow the model of [`blocks_allocator`](allocators.md#blocks_allocator).

- The functions that **change** the ecs lock it by themselves (exclusively):
  - `ecs_manager`: `reserve_entities`, `expand_entities`, `create_entity`, `destroy_entity`, `register_component`, and `component::push`, `pop`, `expand`;
  - `blocks_ecs`: `create_entity`, `destroy_entity`, and `block_component::push`, `emplace`, `pop`.
- The **other** functions (`find`, iteration, `entity_name`, ...) do not lock, so they stay fast.
  While other threads may change the ecs, hold `shared_access()` around a batch of them, for
  example one system update:

```cpp
{
    auto guard = world.shared_access();     // many readers at once
    for(auto &p : world.get<position>())
        p.x += 1.f;
}                                           // changes wait until every guard is released
```

- Pointers from `find()` and `entity_name()` stay valid while the guard lives.
- **Never call a changing function while holding `shared_access()` on the same thread**: deadlock.
- `shared_access()` makes the *structure* stable, not the values: threads that write the same element
  need their own lock.
- `entities_full()` or `full()` checked by one thread can be out of date when it creates: with many
  threads, reserve enough room up front.
