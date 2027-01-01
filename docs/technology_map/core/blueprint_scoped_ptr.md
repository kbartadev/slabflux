# Blueprint: scoped_ptr.hpp

**Header:** [`include/slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)

## 1. Architectural Role
Provides a lightweight, type-erased-deleter RAII smart pointer for pool-allocated objects. It enables deterministic scope-exit cleanup via a stored `(deleter_, pool_ctx_)` pair while supporting explicit ownership transfer out of the scope via `.release()`.

## 2. Core Components & API Quick-Reference
- **Class `scoped_ptr<T>`** (`namespace slabflux::core`):
  - `scoped_ptr(T* p, void (*del)(void*, void*), void* ctx) noexcept` — Wraps raw pointer `p` with cleanup callback `del(ctx, p)`.
  - `~scoped_ptr()` — Invokes `deleter_(pool_ctx_, ptr_)` if both `ptr_` and `deleter_` are non-null.
  - Move-only semantics: `scoped_ptr(scoped_ptr&& other) noexcept` and `operator=(scoped_ptr&& other) noexcept` transfer ownership and set `other.ptr_ = nullptr`; copy construction and copy assignment are deleted.
  - `T* release() noexcept` — Asserts `ptr_ != nullptr`, clears `ptr_`, and returns the raw pointer without invoking `deleter_`.
  - Accessors: `explicit operator bool() const noexcept`, `T* operator->() const noexcept`, `T& operator*() const noexcept`, `T* get() const noexcept`.

## 3. Integration & Constraints
- **No Double-Free**: Copy operations are deleted; moving or calling `release()` nulls the source `ptr_`.
- **Precondition on `release()`**: Calling `release()` on an empty `scoped_ptr` triggers `assert(ptr_ != nullptr)`.
- **Header**: [`include/slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
