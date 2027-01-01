# SlabFlux Orchestration: Distributed State Matrix ([`slabflux/orchestration/distributed_state_matrix.hpp`](../../../include/slabflux/orchestration/distributed_state_matrix.hpp))

## 1. Architectural Overview
Namespace: `slabflux::orchestration`

Coordinating multi-lane event states across distributed or multi-threaded nodes using mutexes, condition variables, or heap-allocated state maps introduces lock contention, cache misses, and branch-heavy dispatch overhead on the network-event hot path, while naive state arrays suffer from false sharing when multiple lanes or dimensions are updated concurrently.

To address this, `state_manifold` and `distributed_state_matrix` provide a lock-free, 64-byte L1-cache-aligned state representation and propagation kernel for orchestrating multi-lane event states in response to network events. `state_manifold<Dimensions...>` defines a type-indexed transition matrix, while `distributed_state_matrix<MaxLanes, MaxDimensions>` tracks active lanes via an atomic 64-bit `active_event_mask` and executes unrolled state propagation (`propagate_state`) when triggered by `process_network_event`.

## 2. Data Structures, Memory Layout & Alignment
- `template<typename... Dimensions> class state_manifold`:
  - `static constexpr int MAX_DIMENSIONS = sizeof...(Dimensions)` — Compile-time dimensionality derived from the parameter pack.
  - `alignas(64) float transition_matrix[MAX_DIMENSIONS][MAX_DIMENSIONS] = { 0 }` — Cache-line-aligned node-to-node routing weights or transition probabilities.
- `template<int MaxLanes, int MaxDimensions> struct alignas(64) distributed_state_matrix`:
  - `std::atomic<uint64_t> active_event_mask{ 0 }` — Lock-free 64-bit bitmask tracking active lanes in the cluster.
  - `alignas(64) float node_states[MaxLanes][MaxDimensions] = { 0 }` — Cache-line-aligned per-lane state vectors.

## 3. Algorithms, Concurrency & Invariants
- **Network Event Wakeup (`process_network_event`)**: Sets lane `0` active via `active_event_mask.fetch_or(1ULL, std::memory_order_relaxed)` and triggers `propagate_state<5>()`.
- **Lock-Free State Propagation (`propagate_state`)**:
  - Reads `active_event_mask.load(std::memory_order_acquire)`. If `mask == 0`, returns immediately with zero compute overhead.
  - Executes `MaxDepth` unrolled iterations (`#pragma unroll`), updating `mask = compute_simd_transitions(node_states, mask)` at each step.
  - Publishes the surviving active lane mask via `active_event_mask.fetch_and(mask, std::memory_order_release)`.
- **SIMD Transition Kernel (`compute_simd_transitions`)**: Private `SLAB_FORCE_INLINE` hook that currently acts as a pass-through returning `current_mask` (placeholder for AVX2 transition logic).

## 4. Public API & Signatures
```cpp
namespace slabflux::orchestration {
    template<typename... Dimensions>
    class state_manifold {
    public:
        static constexpr int MAX_DIMENSIONS = sizeof...(Dimensions);
        alignas(64) float transition_matrix[MAX_DIMENSIONS][MAX_DIMENSIONS] = { 0 };
    };

    template<int MaxLanes, int MaxDimensions>
    struct alignas(64) distributed_state_matrix {
        std::atomic<uint64_t> active_event_mask{ 0 };
        alignas(64) float node_states[MaxLanes][MaxDimensions] = { 0 };

        SLAB_FORCE_INLINE void process_network_event(std::string_view payload) noexcept;

        template<int MaxDepth = 5>
        SLAB_FORCE_INLINE void propagate_state() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
