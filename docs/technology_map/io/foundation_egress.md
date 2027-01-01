# Foundation: egress.hpp

**Header:** [`include/slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp)

## 1. Theoretical & Hardware Foundation

`egress.hpp` implements a bounded, lock-free Single-Producer Single-Consumer (SPSC) ring buffer for zero-copy handoff between a producer core (e.g., Compute Core) and a consumer core (e.g., Network Core):

- **Power-of-Two Index Masking:** Ring capacity is constrained at compile time via `static_assert((Capacity & (Capacity - 1)) == 0)`, allowing modulo indexing (`current_tail & MASK` where `MASK = Capacity - 1`) to compile to a single bitwise `AND` instruction instead of integer division.
- **False-Sharing Elimination:** The atomic `tail_` (written by producer, read by consumer), atomic `head_` (written by consumer, read by producer), and core-local cached indices (`cached_head_`, `cached_tail_`) are each aligned to `64` bytes (`alignas(64)`) to reside on separate cache lines and prevent MESI/MOESI cache-line ping-ponging.
- **Cached-Index Optimization:** On the fast path, `try_push` checks `current_tail - cached_head_ >= Capacity` against the producer's private `cached_head_` in L1D cache, issuing an `acquire` load on `head_` only when the cached view appears full. Symmetrically, `poll_next` checks `current_head == cached_tail_` and issues an `acquire` load on `tail_` only when the cached view appears empty.
- **Acquire-Release Synchronization:** Payload writes to `ring_[current_tail & MASK]` are ordered before the producer's `tail_.store(current_tail + 1, std::memory_order_release)`, which pairs with the consumer's `tail_.load(std::memory_order_acquire)`. Consumer slot reclamation pairs `head_.store(..., std::memory_order_release)` in `commit_pop` with `head_.load(std::memory_order_acquire)` in `try_push`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template<typename T, uint32_t Capacity> class alignas(64) egress_ring`:
    - Compile-time invariant: `(Capacity & (Capacity - 1)) == 0`.
    - Cache-line-isolated state: `alignas(64) std::atomic<uint64_t> tail_{ 0 }`, `alignas(64) std::atomic<uint64_t> head_{ 0 }`, `alignas(64) uint64_t cached_head_{0}`, `alignas(64) uint64_t cached_tail_{0}`, `T* ring_`, and `static constexpr uint64_t MASK = Capacity - 1`.
    - `egress_ring(T* slab_memory) noexcept`: binds externally managed slab memory.
    - `bool try_push(const T& data) noexcept`: non-blocking SPSC enqueue with `cached_head_` fast path.
    - `T* poll_next() noexcept`: non-blocking SPSC peek returning a pointer to the next element or `nullptr` if empty.
    - `void commit_pop() noexcept`: advances `head_` with `std::memory_order_release` after the consumer finishes reading the element.

## 3. References

1. **ISO/IEC 14882 (C++20 Standard).** *Memory Orderings (`std::memory_order_acquire`, `std::memory_order_release`, `std::memory_order_relaxed`)*.
