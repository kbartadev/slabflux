# Conduit Concept ([`conduit.hpp`](../../../include/slabflux/core/conduit.hpp))

## 1. Architectural Overview
Tightly coupling ingress engines and consumer pipelines to a specific queue implementation makes it difficult to swap between 1:1 SPSC and N:M MPMC topologies without rewriting callers, while ad-hoc queues often omit cache-line alignment and batch-pop hooks—causing false sharing (MESI thrashing) and per-item call overhead. `slabflux::core::conduit.hpp` addresses this by defining the C++20 `Conduit` concept and the default `conduit` template alias (`mpmc_conduit`) in namespace `slabflux::core`. It establishes a uniform compile-time transport contract between upstream ingress paths (`push`, `try_push`, `on_raw_frame`) and downstream consumer loops (`pop`, `try_pop`, `pop_batch`), allowing engineers to interchange `spsc_conduit`, `spsc_ring_conduit`, and `mpmc_conduit` (which live in their own headers for filename-to-class-name parity) behind a single interface.

## 2. Data Structures, Memory Layout & Alignment

### `Conduit<C, T>` (Concept)
```cpp
template <typename C, typename T>
concept Conduit = requires(C& c, T item, T& out, T* batch, size_t count, int res) {
    // Ingress
    { c.push(item) } -> std::convertible_to<bool>;
    { c.try_push(item) } -> std::convertible_to<bool>;
    { c.on_raw_frame(item, res) } -> std::convertible_to<bool>;

    // Egress
    { c.pop() } -> std::same_as<T>;
    { c.try_pop(out) } -> std::convertible_to<bool>;
    { c.pop_batch(batch, count) } -> std::convertible_to<size_t>;
};
```

### `conduit<T, Capacity, NumLanes = 1>` (Alias)
```cpp
template <typename T, std::size_t Capacity, std::size_t NumLanes = 1>
using conduit = mpmc_conduit<T, Capacity, NumLanes>;
```
Selects `mpmc_conduit` by default for multi-producer/multi-consumer safety.

## 3. Algorithms, Concurrency & Invariants
Per the Conduit API Contract documented in `conduit.hpp`:
1. **Ingress (Producer Path)**:
   - `push(item)`: Blocking spin-wait; guaranteed delivery or critical error.
   - `try_push(item)`: Non-blocking attempt returning `bool`.
   - `on_raw_frame(item, res)`: Direct `PipelineLogic` integration for ingress engines.
   - Uses anticipatory L1-D pre-warming on ingress paths.
2. **Egress (Consumer Path)**:
   - `pop()`: Blocking retrieval via CPU pause loops.
   - `try_pop(out)`: Unambiguous non-blocking retrieval distinguishing empty from null.
   - `pop_batch(batch, count)`: SIMD-accelerated (AVX-512) multi-pointer drain returning the number of items popped (`size_t`).
3. **Micro-Architectural Alignment**:
   - Concrete conduits enforce 64-byte alignment to eliminate MESI thrashing, software prefetch hints to hide memory indirection latency, and AVX-512 mask generation for recovery-path invalidation.

## 4. Public API & Signatures

```cpp
namespace slabflux::core {
    template <typename C, typename T>
    concept Conduit = /* ... */;

    template <typename T, std::size_t Capacity, std::size_t NumLanes = 1>
    using conduit = mpmc_conduit<T, Capacity, NumLanes>;
}
```

## 5. Internal Dependencies
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)
