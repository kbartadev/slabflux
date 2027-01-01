# Foundation: Ephemeral State Engine

**Header:** [`include/slabflux/core/context.hpp`](../../../include/slabflux/core/context.hpp)

## 1. Theoretical & Hardware Foundation

`context.hpp` provides a minimal, zero-allocation ownership-transfer handle for pipeline event processing:

- **Type-Erased Hot-Path Handle**: `context` holds a single raw pointer (`void* _active_smart_ptr`) pointing to the pipeline's active `event_ptr<E>` slot. Recovering the typed smart pointer in `steal<E>()` via `static_cast<event_ptr<E>*>` avoids virtual dispatch, RTTI, or heap-allocated control blocks.
- **Deterministic Ownership Transfer**: `steal<E>()` moves the underlying `event_ptr<E>` (`std::move(*matrix_ptr)`) out of the ephemeral pipeline frame into the caller's continuous domain without reference-count contention.
- **Zero-Cost Null-Object Pattern**: `null_context` (and its inline global `null_ctx`) satisfies the same `steal()` interface as a compile-time no-op when ownership transfer is not required.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/context.hpp`](../../../include/slabflux/core/context.hpp)
- **Dependencies:** `slabflux/core/physics.hpp`, `slabflux/core/memory.hpp`
- **Verified Symbols:**
  - `slabflux::core::null_context`: stub struct with `void* _active_smart_ptr{nullptr}` and no-op `template <typename T> void steal(T&) noexcept`.
  - `slabflux::core::null_ctx`: `inline null_context` instance.
  - `slabflux::core::context`: holds `void* _active_smart_ptr{nullptr}`, `SLAB_FORCE_INLINE event_ptr<E> steal(E& current_event) noexcept`, and `SLAB_FORCE_INLINE explicit operator bool() const noexcept` (checks `_active_smart_ptr != nullptr`).

## 3. References

1. Gamma, Erich, et al. "Design Patterns: Elements of Reusable Object-Oriented Software", Addison-Wesley, 1994 (Context Pattern).
2. Fowler, Martin. "Inversion of Control Containers and the Dependency Injection pattern", 2004.
