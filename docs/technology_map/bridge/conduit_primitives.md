# SlabFlux Bridge: Conduit Primitives ([`slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp))

## 1. Architectural Overview
Namespace: `slabflux::conduit` (imports `using namespace bridge;`)

Standard C++ dataflow pipelines built with `std::function`, virtual interfaces, or heap-allocated queues introduce indirect-call overhead, allocator jitter, and cache-line false sharing. Similarly, naive ring buffers that rely on modulo (`%`) division or unprotected shared counters suffer from integer division latency, ABA hazards, and Read-For-Ownership (RFO) cache-line thrashing under concurrent updates.

Built on top of `signal_backbone.hpp` and `hw/intrinsics.hpp`, `conduit_primitives.hpp` provides the core `slabflux::conduit` infrastructure for deterministic O(1) dataflow:
1. **Zero-Overhead Pipeline Composition (`operator|`)**: Functional chaining for both `std::optional<T>` and direct `const T&` values.
2. **Compile-Time Signal Multiplexing (`signal_multiplexer`)**: Tuple-based O(1) broadcast across subsystems that expands via `std::apply` and a fold expression into a single inlined call sequence.
3. **Zero-Allocation SIMD Ring Buffer (`simd_ring_buffer`)**: Fixed-capacity, lock-free, cache-isolated circular history buffer for `simd_vector<Dim>` signals, suitable for HFT tick history, DSP signal processing, or LLM context windows.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename... Subsystems> class signal_multiplexer`
- Holds `std::tuple<Subsystems&...> subsystems_;` (non-owning references to connected subsystems).

### `template <size_t Dim, size_t ContextSize> struct alignas(64) simd_ring_buffer`
- **Compile-Time Constraint:**
  ```cpp
  static_assert((ContextSize & (ContextSize - 1)) == 0,
      "ContextSize must be a power of 2 for O(1) masking.");
  ```
- **Cache-Line Isolated Layout:**
  - `alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring;` — L1/L2 cache-aligned storage array.
  - `alignas(64) mutable std::atomic<uint64_t> coordination_gate{0};` — Packed `[32-bit Version | 32-bit Index]` atomic gate on its own cache line to prevent false sharing and ABA hazards.
  - `alignas(64) mutable std::atomic<size_t> active_elements{0};` — Element occupancy counter on its own cache line.

## 3. Algorithms, Concurrency & Invariants
- **Pipeline Composition (`operator|`):**
  - For `std::optional<T>`: returns `std::make_optional(op(*input))` when engaged, or `std::nullopt` when empty.
  - For `const T&`: returns `op(input)` directly.
- **Compile-Time Broadcast (`signal_multiplexer::broadcast`):**
  - Uses `std::apply` with the fold expression `(..., system.process_signal(signal))` to invoke `process_signal` on every subsystem in tuple order with zero runtime loop overhead.
- **Lock-Free Slot Acquisition (`simd_ring_buffer::process_signal`):**
  1. Loads `coordination_gate` with `std::memory_order_acquire`.
  2. Loops with `compare_exchange_strong(gate_val, new_gate, std::memory_order_release, std::memory_order_acquire)` (`SL_EXPECT_TRUE`), extracting `index = gate_val & 0xFFFFFFFF`, `version = gate_val >> 32`, `next_index = (index + 1) & (ContextSize - 1)`, and packing `new_gate = ((version + 1) << 32) | next_index`.
  3. On CAS contention, performs exponential backoff using `1U << (retries & 3)` `_mm_pause()` iterations to reduce RFO cache-line thrashing.
  4. Writes `memory_ring[index] = input`.
  5. Reads `elements = active_elements.load(std::memory_order_relaxed)`; if `elements < ContextSize`, executes `active_elements.fetch_add(1, std::memory_order_relaxed)`.
  6. If `elements >= ContextSize` (`[[unlikely]]`), returns `memory_ring[(index + 1) & (ContextSize - 1)]` (dripping the oldest entry back into the dataflow); otherwise returns `std::nullopt`.
- **Temporal Rewinding (`peek_historical`):**
  - Loads the low 32 bits of `coordination_gate` (`std::memory_order_relaxed`) and masks `(index - 1 - steps_back + ContextSize) & (ContextSize - 1)`.
  - Note: Under concurrent writes, slot writes in `memory_ring` are not individually fenced from readers; callers requiring strict snapshot consistency must coordinate externally.

## 4. Public API & Signatures
```cpp
namespace slabflux::conduit {

template <typename T, typename Transform>
SLAB_FORCE_INLINE constexpr auto operator|(std::optional<T> input, const Transform& op) noexcept;

template <typename T, typename Transform>
SLAB_FORCE_INLINE constexpr auto operator|(const T& input, const Transform& op) noexcept;

template <typename... Subsystems>
class signal_multiplexer {
public:
    constexpr explicit signal_multiplexer(Subsystems&... systems) noexcept;

    template <typename Signal>
    SLAB_FORCE_INLINE void broadcast(const Signal& signal) noexcept;
};

template <size_t Dim, size_t ContextSize>
struct alignas(64) simd_ring_buffer {
    alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring;
    alignas(64) mutable std::atomic<uint64_t> coordination_gate{0};
    alignas(64) mutable std::atomic<size_t> active_elements{0};

    SLAB_FORCE_INLINE std::optional<simd_vector<Dim>> process_signal(
        const simd_vector<Dim>& input
    ) const noexcept;

    SLAB_FORCE_INLINE const simd_vector<Dim>& peek_historical(
        size_t steps_back
    ) const noexcept;
};

} // namespace slabflux::conduit
```

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp) (`#include "../hw/intrinsics.hpp"`)
- [`slabflux/bridge/signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp) (`#include "signal_backbone.hpp"`)
