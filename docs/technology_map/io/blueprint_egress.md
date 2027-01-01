# Blueprint: egress.hpp

**Header:** [`include/slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp)

## 1. Architectural Role

`egress_ring` provides a lock-free, zero-allocation Single-Producer-Single-Consumer (SPSC) ring buffer for handoff between a Compute Core (producer) and a Network Core (consumer). It operates over caller-supplied slab memory so outbound items cross core boundaries without heap allocation or mutexes.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::io`
- **Class:** `template<typename T, uint32_t Capacity> class alignas(64) egress_ring`
  - **Compile-Time Invariant:** `Capacity` must be a power of 2 (`(Capacity & (Capacity - 1)) == 0`).
  - **Constructor:** `egress_ring(T* slab_memory) noexcept` — binds the ring to an externally managed array of `Capacity` elements.
  - **Producer API:**
    - `[[nodiscard]] bool try_push(const T& data) noexcept` (`[[gnu::always_inline]]`): Checks the producer-local `cached_head_` first, reloading atomic `head_` (`memory_order_acquire`) only when the local view appears full. Returns `false` on congestion; otherwise copies `data` into `ring_[current_tail & MASK]` and publishes `tail_` (`memory_order_release`).
  - **Consumer API:**
    - `[[nodiscard]] T* poll_next() noexcept` (`[[gnu::always_inline]]`): Checks the consumer-local `cached_tail_` first, reloading atomic `tail_` (`memory_order_acquire`) only when empty. Returns `nullptr` if empty, or a pointer to `&ring_[current_head & MASK]`.
    - `void commit_pop() noexcept` (`[[gnu::always_inline]]`): Advances `head_` by 1 with `memory_order_release`.

## 3. Integration & Constraints

- **Cache-Line Isolation:** `tail_`, `head_`, `cached_head_`, and `cached_tail_` are each `alignas(64)` to prevent false sharing between producer and consumer cores.
- **SPSC Contract:** Strictly single-producer, single-consumer. Multi-producer or multi-consumer access is undefined.
- **Memory Ownership:** `egress_ring` does not own or free `slab_memory`; the caller must ensure the backing buffer remains valid and holds at least `Capacity` elements for the lifetime of the ring.
- **Related Files:**
  - Header: [`include/slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp)
  - Foundation: [`foundation_egress.md`](foundation_egress.md)
