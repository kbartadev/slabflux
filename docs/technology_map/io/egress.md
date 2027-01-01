# SlabFlux I/O: Generic Egress ([`slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp))

## 1. Architectural Overview
Passing outbound events between a compute core and a network core through mutex-guarded queues or naive atomic ring buffers introduces lock contention, heap allocation jitter, and cross-core cache-line bouncing on every push and pop. `slabflux::io::egress_ring` eliminates that overhead with a lock-free Single-Producer Single-Consumer (SPSC) ring buffer for zero-copy handoff between an upstream compute core (`try_push`) and a downstream network core (`poll_next` / `commit_pop`) when strict single-producer, single-consumer ownership holds.

- **Execution & Concurrency Model:** Strict SPSC ownership—one producer calls `try_push()`, one consumer calls `poll_next()` and `commit_pop()`. Uses cache-line-isolated shadow indices (`cached_head_`, `cached_tail_`) so neither core issues cross-core atomic loads on the fast path.
- **Memory Model:** Operates over caller-provided slab memory (`T* slab_memory`) with `alignas(64)` isolation on all shared atomics and private L1-D cache shadow counters.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, uint32_t Capacity> class alignas(64) egress_ring`
Compile-time constraint:
- `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");`

Private fields:
- `alignas(64) std::atomic<uint64_t> tail_{ 0 }` — Producer write index (64-byte aligned).
- `alignas(64) std::atomic<uint64_t> head_{ 0 }` — Consumer read index (64-byte aligned).
- `T* ring_` — Non-owning pointer to caller-allocated slab array of `Capacity` elements.
- `static constexpr uint64_t MASK = Capacity - 1` — Bitmask for power-of-two index wrapping.
- `alignas(64) uint64_t cached_head_{0}` — Producer-private cached view of `head_`.
- `alignas(64) uint64_t cached_tail_{0}` — Consumer-private cached view of `tail_`.

## 3. Algorithms, Concurrency & Invariants
- **Producer (`try_push`):**
  1. Loads `current_tail = tail_.load(std::memory_order_relaxed)`.
  2. Checks `current_tail - cached_head_ >= Capacity` (`SL_EXPECT_FALSE`). Only when the local cached view appears full does it refresh `cached_head_ = head_.load(std::memory_order_acquire)`. If still full, returns `false`.
  3. Writes `ring_[current_tail & MASK] = data`.
  4. Publishes via `tail_.store(current_tail + 1, std::memory_order_release)` and returns `true`.
- **Consumer (`poll_next` / `commit_pop`):**
  1. `poll_next()` loads `current_head = head_.load(std::memory_order_relaxed)`. If `current_head == cached_tail_`, refreshes `cached_tail_ = tail_.load(std::memory_order_acquire)`; if still equal, returns `nullptr`. Otherwise returns `&ring_[current_head & MASK]` without advancing `head_`.
  2. `commit_pop()` advances `head_.store(head_.load(std::memory_order_relaxed) + 1, std::memory_order_release)` after the consumer finishes reading the slot in place.

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template<typename T, uint32_t Capacity>
class alignas(64) egress_ring {
public:
    egress_ring(T* slab_memory) noexcept;
    ~egress_ring() noexcept = default;

    [[nodiscard]] [[gnu::always_inline]] inline bool try_push(const T& data) noexcept;
    [[nodiscard]] [[gnu::always_inline]] inline T* poll_next() noexcept;
    [[gnu::always_inline]] inline void commit_pop() noexcept;
};
```
- **`egress_ring(T* slab_memory) noexcept`**: Binds the ring to an external `Capacity`-element `T` buffer.
- **`try_push(const T& data) noexcept`**: Copies `data` into the next slot if space is available; returns `false` when full.
- **`poll_next() noexcept`**: Returns a pointer to the next available element for zero-copy consumption, or `nullptr` if empty.
- **`commit_pop() noexcept`**: Releases the slot returned by `poll_next()` back to the producer.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
