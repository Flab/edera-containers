# Strings

[← Hash tables](hash_tables.md) · [README](../README.md) · [Object pool →](object_pool.md)

| Type | Header | Memory |
|---|---|---|
| [`kstring`](#kstring) | [`kns_string.h`](../edera/strings/kns_string.h) | none: a view of a string literal |
| [`xstring<N>`](#xstring) | [`fix_string.h`](../edera/strings/fix_string.h) | inside the object, `char[N]` |
| [`dstring`](#dstring) | [`dyn_string.h`](../edera/strings/dyn_string.h) | inside the object up to 15 characters, then heap |

All strings are **C strings**: the content ends at the first `'\0'`, so an embedded `'\0'` ends it.
`c_str()` is never `nullptr`. A literal `nullptr` argument is a compile error, and a runtime null
aborts.

```cpp
edera::kstring  k{"hello"};                  // view, no copy
edera::xstring<32> x{"path/"};               // up to 31 characters
x.append("file.txt");
edera::dstring  d;
d.append_frw("assets/");                     // grows when needed
d.append_frw(x.c_str());
```

---

## `kstring`

A read-only view of a string literal: a pointer and a length, no copy.

- Build it from a string literal or a char array that **outlives** the `kstring`. The length is
  `N - 1`, and the last character must be `'\0'` (checked).
- A default `kstring` is `""`.
- Safe to read from many threads. Assigning a shared `kstring` while others read it needs a lock.

| Function | |
|---|---|
| `c_str()`, `length()`, `empty()` | access |
| `==`, `!=` | compares the content |

---

## `xstring`

A string stored in a `char[N]` buffer inside the object. It holds at most **`N - 1` characters** plus the
final `'\0'` (`capacity() == N - 1`). It never allocates: a string that does not fit aborts, also in
Release.

```cpp
edera::xstring<16> s{"abc"};
s.append(" def");
s = "new";
auto n = edera::xstring<16>::to_string(int32_t(42));   // "42"
```

| Function | Description |
|---|---|
| constructors and `=` from `const char*`, `kstring`, `xstring` | copy. A string that does not fit aborts |
| `append(const char*)`, `append(kstring)`, `append(xstring)` | at the end. Works with itself and with a pointer into itself |
| `to_string(int32_t / uint32_t / float)` | static. `float` uses `"%f"` |
| `c_str()`, `length()`, `capacity()`, `empty()` | access |
| `clear()`, `==`, `!=` | |

Copying costs `length() + 1` bytes and is `noexcept`. `xstring` is trivially relocatable, so
it can be an element of [`sub_array`](arrays.md#sub_array) or [`sub_hstable`](hash_tables.md#sub_hstable).
Not thread-safe: protect a shared `xstring` with a lock.

---

## `dstring`

A string that is **inside the object when short**, on the heap when long.

```mermaid
block-beta
    columns 2
    h1["length"] h2["where the text is"]
    a["up to 15"] b["inside the dstring"]
    c["more than 15"] d["heap buffer"]
    style h1 fill:#e5e7eb,stroke:#374151,color:#000
    style h2 fill:#e5e7eb,stroke:#374151,color:#000
    style a fill:#bfdbfe,stroke:#1e40af,color:#000
    style c fill:#fde68a,stroke:#92400e,color:#000
    style b fill:#f3f4f6,stroke:#6b7280,color:#000
    style d fill:#f3f4f6,stroke:#6b7280,color:#000
```

Short strings need no allocation. `sizeof(dstring)` is 32. Because a short string lives inside the object,
`data()` and `c_str()` of a short string **change when the `dstring` is moved**.

```cpp
edera::dstring d;
d.reserve(64);                      // restarts from scratch with room for 64 characters
d.cat("a");                         // never allocates: aborts if it does not fit
d.cat("b");

edera::dstring e{"assets/"};
e.append_frw("terrain.obj");        // at the end, grows when needed
e.append_bkw("game/");              // at the start, grows when needed
```

### Capacity

| Function | Description |
|---|---|
| `reserve(n)` | restarts from scratch: erases the content, room for `n` characters (`n <= 15` stays inside) |
| `expand(n)` | room for `n` more characters, content kept |
| `cat(str)` | appends in the reserved memory. If the result does not fit it **aborts** |
| `append_frw(str)` / `append_bkw(str)` | appends at the end / at the start, **growing when needed** (doubles, or exactly the size needed) |
| `reset()` | empties the string, keeps the memory |
| `remove()` | empties the string and frees the heap memory |

`capacity()` is never below 15, and the final `'\0'` is not counted. Assigning a longer string
reallocates to exactly its length.

### Other functions

| Function | |
|---|---|
| constructors and `=` from `const char*`, `kstring`, `xstring<N>`, `dstring` | copy |
| `c_str()`, `data()`, `length()`, `empty()` | access |
| `find(const char*)` | `true` if the text is a substring |
| `==`, `!=` | |
| `dstring::to_string(size_t / uint32_t / int32_t / float)` | static |
| `dstring::remove_file_extension(dstring)` | `"dir/name.ext"` → `"dir/name"`. Names without an extension, or `.hidden`, are unchanged |

`assign`, `cat` and `append` accept a pointer **inside the same string** (`s.append_frw(s.c_str())`).
Copy keeps the capacity, move is O(1). Not thread-safe: protect a shared `dstring` with a lock.

---

## Where next

- [Object pool](object_pool.md)
