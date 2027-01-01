# Foundation: Offset Pointers

**Header:** [`include/slabflux/core/offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp)

## 1. Theoretical & Hardware Foundation

Raw virtual memory addresses are bound to a single process address space and vary across executions under Address Space Layout Randomization (ASLR), across processes mapping the same shared-memory (`shm`) region at different virtual base addresses, and across persistent memory snapshots.

A self-relative offset pointer stores the signed byte displacement `offset_ = addr(target) - addr(this)` instead of an absolute address. Because the displacement between two objects inside the same contiguous slab or mapped region is invariant under base-address relocation, dereferencing (`addr(this) + offset_`) reconstructs a valid virtual pointer in any process or snapshot without pointer swizzling or fixup tables. A sentinel `offset_ == 0` represents `nullptr`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `template<typename T> class offset_ptr` — Stores a single `int64_t offset_` representing the byte offset relative to `this`.
  - `set(T* raw_ptr) noexcept` — Encodes `nullptr` as `offset_ = 0`; otherwise computes `reinterpret_cast<int64_t>(raw_ptr) - reinterpret_cast<int64_t>(this)`.
  - `get() const noexcept` — Returns `nullptr` when `offset_ == 0`; otherwise returns `reinterpret_cast<T*>(reinterpret_cast<int64_t>(this) + offset_)`.
  - `operator->() const noexcept` and `operator*() const noexcept` — Delegate to `get()`.

## 3. References

1. Levine, John R. *Linkers and Loaders*. Morgan Kaufmann, 2000 (Relocation & ASLR).
