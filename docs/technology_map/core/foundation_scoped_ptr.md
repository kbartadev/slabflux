# Foundation: scoped_ptr.hpp

**Header:** [`include/slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)

## 1. Theoretical & Hardware Foundation

RAII (Resource Acquisition Is Initialization) binds resource lifetime to lexical scope so that pool-allocated objects are deterministically reclaimed without garbage collection or manual `free` discipline at every exit path:

- **Move-Only Unique Ownership:** Disabling copy construction and copy assignment prevents double-reclamation bugs, while `noexcept` move operations transfer ownership across call boundaries or into containers without touching the underlying pool.
- **Type-Erased Context-Bound Deleter:** Storing a raw `void (*deleter_)(void*, void*)` function pointer alongside a `void* pool_ctx_` pointer allows `scoped_ptr<T>` to return objects to any allocator or pool instance without encoding the pool type in `scoped_ptr`'s template signature or allocating a control block.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- **Primary Template:** `slabflux::core::scoped_ptr<T>`
  - **Members:** `T* ptr_`, `void (*deleter_)(void*, void*)`, `void* pool_ctx_`.
  - **Construction & Destruction:** `scoped_ptr(T* p, void (*del)(void*, void*), void* ctx) noexcept`; `~scoped_ptr()` invokes `deleter_(pool_ctx_, ptr_)` when both `ptr_` and `deleter_` are non-null.
  - **Ownership Transfer:** Move constructor and move assignment (`noexcept`) transfer `ptr_`, `deleter_`, and `pool_ctx_` and null out `other.ptr_` (with move assignment cleaning up any existing owned `ptr_` first). Copy constructor and copy assignment are `= delete`.
  - **`release() noexcept`:** Asserts `ptr_ != nullptr`, clears `ptr_`, and returns the raw `T*` to the caller.
  - **Accessors:** `explicit operator bool() const noexcept`, `operator->() const noexcept`, `operator*() const noexcept`, `get() const noexcept`.

## 3. References

1. Stroustrup, Bjarne. *The C++ Programming Language*, 4th Edition.
