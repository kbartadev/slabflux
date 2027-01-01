# Blueprint: Offset Pointers

**Header:** [`include/slabflux/core/offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp)

## 1. Architectural Role
Provides a self-relative pointer wrapper in `slabflux::core` that stores a signed 64-bit byte offset from `this` instead of an absolute virtual address. This allows pointer graphs embedded in slabs or shared-memory regions to remain valid across process boundaries, ASLR layouts, and snapshot reloads.

## 2. Core Components & API Quick-Reference
- **`template<typename T> class offset_ptr`**
  - **Internal State**: `int64_t offset_;` (byte offset relative to `reinterpret_cast<int64_t>(this)`).
  - **Methods**:
    - `void set(T* raw_ptr) noexcept`: Stores `0` for `nullptr`; otherwise stores `reinterpret_cast<int64_t>(raw_ptr) - reinterpret_cast<int64_t>(this)`.
    - `T* get() const noexcept`: Returns `nullptr` if `offset_ == 0`; otherwise returns `reinterpret_cast<T*>(reinterpret_cast<int64_t>(this) + offset_)`.
    - `T* operator->() const noexcept`: Delegates to `get()`.
    - `T& operator*() const noexcept`: Delegates to `*get()`.

## 3. Integration & Constraints
- **Null Sentinel**: `offset_ == 0` is reserved to represent `nullptr`; an `offset_ptr` cannot point to its own address (`this`).
- **Relocatability**: Both the `offset_ptr` instance and its target `T` must be relocated together (e.g., within the same contiguous slab or shared-memory mapping) for the relative offset to remain valid.
- **Header**: [`include/slabflux/core/offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp)
- **Sibling Docs**: [foundation_offset_ptr.md](./foundation_offset_ptr.md), [offset_ptr.md](./offset_ptr.md)
