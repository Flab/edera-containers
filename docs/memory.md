# Memory utilities

[← README](../README.md) · [Allocators →](allocators.md)

The `edera/memory/` folder holds the low-level pieces every other module uses: aligned
allocation, checked size arithmetic, the assert macros, two type traits, a string hash and
the log structures of the allocators.

| Header | Contents |
|---|---|
| [`memory.h`](../edera/memory/memory.h) | `mem` (allocation, checked arithmetic, pointer helpers), assert macros, attribute macros |
| [`relocatable.h`](../edera/memory/relocatable.h) | `is_trivially_relocatable<T>` |
| [`type_id.h`](../edera/memory/type_id.h) | `type_id<T>()`, a type identifier without RTTI |
| [`hash_utils.h`](../edera/memory/hash_utils.h) | `hash_sdbm`, `is_prime`, `offset_to_prime_num` |
| [`memory_debug.h`](../edera/memory/memory_debug.h) | `mem_linear_debug`, `mem_queue_debug` (allocation logs) |
| [`base_iterator.h`](../edera/memory/base_iterator.h) | `base_iterator<T>`, `base_const_iterator<T>` (not used by the containers, which iterate with `T*`) |

---

## Assertions

Two levels, both defined in `memory.h`:

| Macro | Active | Use |
|---|---|---|
| `EDERA_MEM_ASSERT(expr)` | always, also in Release | safety checks: bounds, overflow, null, full container, invalid argument |
| `EDERA_DEBUG_ASSERT(expr)` | only when `EDERA_DEBUG` is defined | expensive checks. When disabled the expression is compiled but not evaluated |

A failed assert prints the expression, function, file and line, then calls `std::abort()`.
The message is printed by a cold, non-inlined function, so a hot function keeps only a compare
and a jump.

```
----MEMORY ERROR----
	EXPRESSION: m_size < N
	FUNCTION: T *edera::xarray<int, 4>::_emplace(ARGS &&...) [T = int, N = 4, ARGS = <const int &>]
	FILE: ./edera/array/fix_array.h
	LINE: 224
```

CMake defines `EDERA_DEBUG=1` for the Debug configuration, and it is `PUBLIC`: your target sees
the same value as the library.

### Compile-time diagnostics

| Macro | Effect |
|---|---|
| `EDERA_ERROR_IF(expr, msg)` | Clang `diagnose_if`: a compile error when `expr` is true for the call being compiled |
| `EDERA_WARNING_IF(expr, msg)` | the same, as a warning (empty on Emscripten) |

They catch literal mistakes such as `darray<int> a{0}` or `xstring<8> s{nullptr}`.

---

## `mem`

A struct of static functions.

### Aligned allocation

```cpp
void *p = edera::mem::allocate_align(1024, 64);   // 64-byte aligned
edera::mem::deallocate_align(p);
```

| Function | Description |
|---|---|
| `allocate(size)` / `deallocate(ptr)` | `malloc` / `free`. A failed allocation aborts |
| `allocate_align(size, align)` | `align` must be a power of two and at most 65535. Aborts if the allocation fails |
| `deallocate_align(ptr)` | only for pointers from `allocate_align` |

`allocate_align` allocates `size + sizeof(uint16_t) + align - 1` bytes, aligns the address and
stores the distance to the original pointer just before it. This is why alignment is limited
to 16 bits.

```mermaid
block-beta
    columns 4
    t["block from malloc"]:4
    pad["padding"]:1 off["offset"]:1 mem["your memory"]:2
    style t fill:#e5e7eb,stroke:#374151,color:#000
    style pad fill:#f3f4f6,stroke:#6b7280,color:#000
    style off fill:#fde68a,stroke:#92400e,color:#000
    style mem fill:#bfdbfe,stroke:#1e40af,color:#000
```

The padding is 0 to `align - 1` bytes, the offset takes 2 bytes, and your memory starts at the aligned address.

### Checked arithmetic

```cpp
size_t bytes = edera::mem::checked_mul(count, sizeof(T));   // aborts on overflow
bytes        = edera::mem::checked_add(bytes, header);
```

Every container uses them for buffer sizes, so a huge `count` aborts instead of allocating
a wrapped, smaller buffer.

### Pointer helpers

| Function | Description |
|---|---|
| `align_ptr<T>(ptr, align)` | rounds the address up |
| `ptr_offset_forward(ptr, n)` / `ptr_offset_backward(ptr, n)` | byte offset, `nullptr` allowed with `n == 0` |
| `uintptr_distance(a, b)` | `b - a` in bytes |
| `ptr_isequal`, `ptr_isless`, `ptr_isgreater`, `ptr_islssequal`, `ptr_isgreaterequal` | address comparison |

---

## `is_trivially_relocatable<T>`

`blocks_allocator::expand()` and `hooks_allocator::node::expand()` move a buffer with `memcpy`.
A container whose elements live in such a buffer (`sub_array`, `sub_hstable`, `hooks_array`)
therefore requires `T` to be **trivially relocatable**: it can be moved to another address with a byte
copy, and the old bytes dropped without running the destructor.

- By default the trait is `std::is_trivially_copyable<T>`, which is always safe.
- A type with a destructor that holds no pointer to itself (for example it owns a heap buffer)
  can opt in:

```cpp
template<> struct edera::is_trivially_relocatable<my_type> : std::true_type {};
```

- Never opt in standard library types such as `std::string`: libstdc++ points to its own inline
  buffer. `xstring<N>` is already marked as relocatable.

The containers check the trait with a `static_assert`.

---

## `type_id<T>()`

Returns the address of a static variable of `T`, unique per type, without RTTI:

```cpp
edera::type_id_t id = edera::type_id<vec3>();   // const void*
```

`pool_allocator` and `object_pool` use it to identify the types they hold. `const` and
`volatile` are ignored.

---

## `hash_utils`

| Function | Description |
|---|---|
| `hash_sdbm(const char*)` | the sdbm string hash, `constexpr`. Never returns 0 (0 marks an empty hash table slot) and gives the same result on every platform |
| `is_prime(n)` | `constexpr` |
| `offset_to_prime_num(n)` | the first prime ≥ `n`. `n` must be at most 4294967291 |

```cpp
uint32_t key = edera::hash_utils::hash_sdbm("player");
```

---

## Memory logs

`mem_linear_debug` and `mem_queue_debug` hold the addresses and byte counts of an allocator.
The allocators fill one and print it with `log()`. The `memory_log()` function of an allocator
or container prints to the terminal, or to a file when you pass a path.

```cpp
allocator.memory_log();              // colored output on stdout
allocator.memory_log("alloc.txt");   // plain text file
```

```
----ALLOCATION INFO----
	start:   94213379293824
	current: 94213379293888
	end:     94213379294848
-----------------------
	bytes used: 64
	bytes free: 960
-----------------------
```

---

## Where next

- [Allocators](allocators.md) use these functions to manage their memory.
- [Arrays](arrays.md) show the trait and the asserts in use.
