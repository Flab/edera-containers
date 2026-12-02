# Stacks and queues

[← Arrays](arrays.md) · [README](../README.md) · [Hash tables →](hash_tables.md)

| Type | Header | Memory |
|---|---|---|
| [`xstack<T, N>`](#stacks) | [`fix_stack.h`](../edera/stack/fix_stack.h) | up to `N` elements inside the object |
| [`dstack<T>`](#stacks) | [`dyn_stack.h`](../edera/stack/dyn_stack.h) | heap, reserved up front |
| [`xqueue<T, N>`](#queues) | [`fix_queue.h`](../edera/queue/fix_queue.h) | up to `N` elements in a ring buffer inside the object |
| [`dqueue<T>`](#queues) | [`dyn_queue.h`](../edera/queue/dyn_queue.h) | ring buffer on the heap |

They follow the same rules as the [arrays](arrays.md): memory is reserved up front, a full
container aborts on `push()`, growth is explicit, iterators and checks behave the same way, and
nothing throws.

---

## Stacks

`xstack` and `dstack` are thin adapters over [`xarray`](arrays.md#xarray) and
[`darray`](arrays.md#darray): the last pushed element is the first one out.

```cpp
edera::dstack<int> s{16};          // reserve 16 elements
s.push(1);
s.emplace(2);
int top = s.top();                 // 2
s.pop();                           // does nothing on an empty stack

edera::xstack<int, 16> xs;         // 16 elements inside the object
xs.push(3);
```

| Function | `xstack` | `dstack` |
|---|---|---|
| `push`, `emplace`, `pop`, `clear`, `top()`, `size`, `empty`, `full`, `capacity` | yes | yes |
| `reserve(n)`, `expand(n)` | | yes |
| `push_expand`, `emplace_expand` (a full stack doubles) | | yes |

- `top()` on an empty stack aborts. `pop()` on an empty stack does nothing.
- `push()` on a full stack aborts: check `full()`.
- `dstack`: `reserve()` destroys the elements. `expand()` invalidates references. Copy is element by element,
  move is O(1). An optional second template parameter sets the alignment.
- `xstack`: `sizeof ≈ N * sizeof(T)`. Move and copy are O(n).

---

## Queues

`xqueue` and `dqueue` are **FIFO ring buffers**. `pop()` frees a slot that the next `push()` reuses, so
a queue that stays half full never reallocates.

```mermaid
block-beta
    columns 6
    t["ring buffer, 6 slots"]:6
    n0["0"] n1["1"] n2["2"] n3["3"] n4["4"] n5["5"]
    s0["free"] s1["free"] s2["front"] s3["item"] s4["back"] s5["free"]
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style n0 fill:#e5e7eb,stroke:#374151,color:#000
    style n1 fill:#e5e7eb,stroke:#374151,color:#000
    style n2 fill:#e5e7eb,stroke:#374151,color:#000
    style n3 fill:#e5e7eb,stroke:#374151,color:#000
    style n4 fill:#e5e7eb,stroke:#374151,color:#000
    style n5 fill:#e5e7eb,stroke:#374151,color:#000
    style s0 fill:#f3f4f6,stroke:#6b7280,color:#000
    style s1 fill:#f3f4f6,stroke:#6b7280,color:#000
    style s2 fill:#bfdbfe,stroke:#1e40af,color:#000
    style s3 fill:#bfdbfe,stroke:#1e40af,color:#000
    style s4 fill:#bfdbfe,stroke:#1e40af,color:#000
    style s5 fill:#f3f4f6,stroke:#6b7280,color:#000
```

After slot 5 the next `push()` goes to slot 0: the buffer wraps around.

```cpp
edera::dqueue<job> q{256};         // reserve 256 elements
q.push(job{1});
q.emplace(2);
job &next = q.front();             // the oldest element
q.pop();                           // does nothing on an empty queue

edera::xqueue<int, 64> xq;         // 64 elements inside the object
xq.push(1);
```

| Function | `xqueue` | `dqueue` |
|---|---|---|
| `push`, `emplace`, `pop`, `clear`, `front()`, `back()`, `size`, `empty`, `full`, `capacity` | yes | yes |
| `reserve(n)`, `expand(n)` | | yes |
| `push_expand`, `emplace_expand` (a full queue doubles) | | yes |

- `front()` and `back()` on an empty queue abort. `pop()` on an empty queue does nothing.
- `dqueue`: `reserve()` destroys the elements. `expand(n)` adds `n` slots and moves the elements in order to a new buffer (references are
  invalidated). A queue never reserved reports `full()`. Copy is element by element and keeps
  the capacity. Move is O(1).
- `xqueue`: `sizeof ≈ N * sizeof(T)`. Move and copy are O(n).

A **replay buffer** for reinforcement learning is a queue that drops its oldest element when it is full:

```cpp
struct transition { float state[4]; int action; float reward; };

edera::dqueue<transition> buffer{10000};

void store(const transition &t)
{
    if(buffer.full())
        buffer.pop();                // drop the oldest
    buffer.push(t);
}
```

Neither queue uses [`queue_allocator`](allocators.md#queue_allocator): that allocator is not
circular.

---

## Thread safety

Not thread-safe. To share a stack or queue between threads (for example a producer and a
consumer), protect **every** access with one external mutex:

```cpp
std::mutex m;
edera::dqueue<int> q{1024};

// producer
{ std::lock_guard<std::mutex> lock{m}; if(!q.full()) q.push(1); }

// consumer
{ std::lock_guard<std::mutex> lock{m}; if(!q.empty()) { int v = q.front(); q.pop(); } }
```

## Where next

- [Hash tables](hash_tables.md)
