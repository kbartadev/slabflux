# SlabFlux CORE: Event Guard ([`slabflux/core/event_guard.hpp`](../../../include/slabflux/core/event_guard.hpp))

## 1. Architectural Overview
Standard `std::shared_ptr` allocates control blocks and performs atomic reference-count updates on every copy or destruction, while `std::unique_ptr` with a custom stateful deleter can inflate handle size or couple lifetime to `delete` rather than a lock-free pool. `slabflux::core::event_guard` is a zero-cost, move-only, two-pointer RAII smart pointer in the `slabflux::core` namespace designed for automatic cross-thread memory reclamation. By binding an object pointer `T*` to its originating `Pool*`, destruction or reassignment returns the managed object directly to its pool via `pool_->static_deleter(pool_, ptr_)` rather than freeing memory through a global allocator, making it ideal for transferring ownership of pool-allocated events across scopes or lock-free conduits without heap allocation or atomic refcounting.

## 2. Data Structures & Memory Layout
- `template <typename T, typename Pool> struct event_guard`:
  - `T* ptr_{nullptr};` — Non-atomic raw pointer to the guarded event/object.
  - `Pool* pool_{nullptr};` — Raw pointer to the owning memory pool providing `static_deleter(Pool*, T*)`.
  - Layout: Two raw pointers (`2 * sizeof(void*)`), pointer-aligned, with no reference-counting control block or virtual destructor overhead.

## 3. Algorithms & Invariants
- **Ownership & Destruction:** `~event_guard()` reclaims `ptr_` via `pool_->static_deleter(pool_, ptr_)` if and only if both `ptr_` and `pool_` are non-null.
- **Move-Only Semantics:** Copy construction and copy assignment are explicitly deleted (`= delete`).
  - Move construction transfers `ptr_` and `pool_` from `other` and sets `other.ptr_ = nullptr`.
  - Move assignment guards against self-assignment (`this != &other`), reclaims any currently owned `ptr_` if `ptr_ && pool_`, transfers `ptr_` and `pool_` from `other`, and sets `other.ptr_ = nullptr`.
- **Manual Ownership Release:** `release()` captures `ptr_`, sets `ptr_ = nullptr`, and returns the raw pointer without invoking `static_deleter`.
- **Accessors:** `get()`, `operator*()`, `operator->()`, and `explicit operator bool()` are all `const noexcept` and perform direct pointer operations.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template <typename T, typename Pool>
    struct event_guard {
        T* ptr_{nullptr};
        Pool* pool_{nullptr};

        event_guard() = default;
        event_guard(T* p, Pool* pool) noexcept;
        ~event_guard();

        event_guard(event_guard&& other) noexcept;
        event_guard& operator=(event_guard&& other) noexcept;

        event_guard(const event_guard&) = delete;
        event_guard& operator=(const event_guard&) = delete;

        T* release() noexcept;
        T* get() const noexcept;
        T& operator*() const noexcept;
        T* operator->() const noexcept;
        explicit operator bool() const noexcept;
    };
}
```

## 5. Internal Dependencies
None (standalone header with no `#include` directives).
