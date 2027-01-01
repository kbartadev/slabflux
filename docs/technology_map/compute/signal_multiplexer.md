# SlabFlux Compute: Signal Multiplexer ([`conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp))

> **Header status:** `signal_multiplexer` is defined in [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp) under `namespace slabflux::conduit` (there is no `signal_multiplexer.hpp`).

## 1. Architectural Overview
Fanning out signals to multiple downstream subsystems using `std::vector` callbacks, `std::function`, or virtual dispatch introduces heap allocations, indirect-call branch mispredictions, and runtime loop overhead on the critical path, while mutex-protected queues between producers and consumers cause lock contention and context-switch jitter. Defined in `slabflux/bridge/conduit_primitives.hpp` (`namespace slabflux::conduit`), `conduit_primitives.hpp` provides zero-overhead signal routing primitives for deterministic `O(1)` dataflow between compute and bridge subsystems: `signal_multiplexer` statically binds downstream subsystem references in a `std::tuple` and unrolls `broadcast()` at compile time via `std::apply` and a fold expression, alongside compile-time pipeline composition (`operator|`) and the lock-free, multi-producer CAS-coordinated ring buffer (`conduit::simd_ring_buffer`).

## 2. Data Structures, Memory Layout & Alignment

### `template <typename... Subsystems> class signal_multiplexer`
Holds non-owning references to downstream subsystems in a tuple:
- `std::tuple<Subsystems&...> subsystems_` (private): Bound subsystem references resolved at compile time with zero heap allocation or virtual dispatch.

### `template <size_t Dim, size_t ContextSize> struct alignas(64) simd_ring_buffer`
Companion lock-free ring buffer in `namespace slabflux::conduit` often bound as a `signal_multiplexer` target:
- `alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring`: Cache-aligned storage (`ContextSize` must be a power of 2).
- `alignas(64) mutable std::atomic<uint64_t> coordination_gate{0}`: Packed 64-bit gate (`[32-bit version | 32-bit index]`) preventing ABA hazards.
- `alignas(64) mutable std::atomic<size_t> active_elements{0}`: Occupancy counter.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Broadcast (`signal_multiplexer::broadcast`):**
  - Uses `std::apply` and a C++17 fold expression `(..., system.process_signal(signal))` to unroll dispatch across all bound `Subsystems&` at compile time without runtime loop iteration or branching.
- **Dataflow Pipe Composition (`operator|`):**
  - Overloads `operator|` for `std::optional<T>` (short-circuiting on `std::nullopt`) and `const T&` to chain `constexpr noexcept` transforms.
- **CAS Slot Acquisition (`simd_ring_buffer::process_signal`):**
  - Acquires slots via `coordination_gate.compare_exchange_strong(..., memory_order_release, memory_order_acquire)` with exponential `_mm_pause()` backoff (`1U << (retries & 3)`), writes `memory_ring[index] = input`, and returns the overwritten oldest element when `elements >= ContextSize` (or `std::nullopt`).

## 4. Public API & Usage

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
    SLAB_FORCE_INLINE std::optional<simd_vector<Dim>> process_signal(const simd_vector<Dim>& input) const noexcept;
    SLAB_FORCE_INLINE const simd_vector<Dim>& peek_historical(size_t steps_back) const noexcept;
};

} // namespace slabflux::conduit
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp)
- **Internal Dependencies**: [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp), [`include/slabflux/bridge/signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp), `<tuple>`, `<optional>`, `<atomic>`, `<array>`
- **Related Docs**: [iron_ring_buffer.md](./iron_ring_buffer.md), [compute.index.md](./compute.index.md)
