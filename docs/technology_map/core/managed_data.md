# SlabFlux Core: Managed Data ([`managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp))

## 1. Architectural Overview
Raw pointers returned from custom memory pools risk leaks or double-frees across error paths and early returns, whereas `std::shared_ptr` or `std::unique_ptr` with type-erased deleters add atomic reference-counting overhead or indirection unsuitable for low-latency pool handoffs.

In `slabflux::core`, `managed_data<T, Pool>` provides a lightweight, zero-virtual-dispatch RAII ownership wrapper for pool-allocated objects. It wraps `scoped_ptr<T>` directly and binds a `T*` to its originating `Pool` via `Pool::deleter_fn` and `&pool`. Ownership can be transferred via `release()` or implicitly extracted as `scoped_ptr<T>&` for compatibility with bridge components such as `bridge_sync`. Use `managed_data` whenever a caller receives a pooled object from `local_pool` or another `Pool` type and needs deterministic, scope-bound reclamation.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T, typename Pool> class managed_data`**:
  - `scoped_ptr<T> data_`: Private RAII smart pointer holding the managed `T*`, `Pool::deleter_fn`, and `&pool` context.

## 3. Algorithms, Concurrency & Invariants
- **Default Construction:** Initializes `data_(nullptr, nullptr, nullptr)` (empty handle).
- **Pool-Bound Construction:** Initializes `data_(ptr, Pool::deleter_fn, &pool)` so destruction automatically invokes `Pool::deleter_fn` with `&pool` unless `release()` is called first.
- **Implicit Conversions:** Provides `operator scoped_ptr<T>&()` for bridge interoperability, `operator T*()` for raw pointer access, and `explicit operator bool()` for null checks.

## 4. Public API & Signatures
- `template <typename T, typename Pool> class managed_data`:
  - `managed_data() noexcept`
  - `managed_data(T* ptr, Pool& pool) noexcept`
  - `T* release() noexcept` — Relinquishes ownership and returns the underlying `T*`.
  - `explicit operator bool() const noexcept` — Returns `data_.get() != nullptr`.
  - `operator scoped_ptr<T>&() noexcept` — Returns a reference to the underlying `scoped_ptr<T>`.
  - `operator T*() const noexcept` — Implicit conversion to `T*`.
  - `T& operator*() const noexcept` — Dereferences `*data_`.
  - `T* operator->() const noexcept` — Member access via `data_.operator->()`.
  - `T* get() const noexcept` — Returns `data_.get()`.

## 5. Internal Dependencies
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
