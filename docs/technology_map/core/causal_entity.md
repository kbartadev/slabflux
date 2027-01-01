# Causal Entity ([`causal_entity.hpp`](../../../include/slabflux/core/causal_entity.hpp))

## 1. Architectural Overview
Object-oriented entity models in standard C++ scatter state across heap-allocated objects, virtual-method vtables, and separate metadata tables, leading to pointer-chasing cache misses, allocation jitter, and leap-second ambiguities when using wall-clock (`system_clock`) timestamps for causal ordering.

`slabflux::core::causal_entity` (and its `causal_tensor_entity` alias) is a sovereign, 64-byte-aligned, slab-resident entity model in namespace `slabflux::core` built on `hot_path_alignment.hpp`. It co-locates slab free-list chaining (`next_free_idx`), atomic multi-device spatial ownership bitmasks (`ownership_mask`), TAI (International Atomic Time) temporal expiry (`expiry_tick`), parent/child causal identity, a statically injected `SovereignStateMachine` (`logic`), and a 4 KiB `float[1024]` payload in a single contiguous block. It serves as the self-contained unit of state for slab-allocated execution across CPU cores and GPU/NLP/Vision accelerators when deterministic, virtual-free transitions and atomic cross-device ownership tracking are required.

## 2. Data Structures, Memory Layout & Alignment

### `null_logic`
Default no-op state machine with `void transition(auto&, uint64_t) noexcept {}`.

### `SovereignStateMachine<T, EntityType>` (Concept)
```cpp
template <typename T, typename EntityType>
concept SovereignStateMachine = requires(T sm, EntityType& e, uint64_t tick) {
    { sm.transition(e, tick) } -> std::same_as<void>;
};
```

### `causal_entity<StateMachine = null_logic>`
Declared as `struct alignas(64) causal_entity`.

| Member | Type | Alignment / Default | Description |
| :--- | :--- | :--- | :--- |
| `next_free_idx` | `uint32_t` | — | Movement metadata for slab free-list chaining. |
| `ownership_mask` | `std::atomic<uint8_t>` | `{0}` | 3D Mesh spatial ownership bitmask (`0`: Free, `1`: Core, `2`: NLP GPU, `4`: Vision GPU, `8`: Logic CPU). |
| `expiry_tick` | `uint64_t` | `{0}` | Hardware-calibrated TAI expiry tick. |
| `entity_id` | `uint32_t` | — | Unique identifier inside the slab. |
| `parent_id` | `uint32_t` | — | Identifier of the creating parent entity. |
| `child_active_mask` | `std::atomic<uint32_t>` | `{0}` | Bitmask tracking active spawned expert branches. |
| `logic` | `StateMachine` | — | Statically injected state machine instance for zero-overhead transitions. |
| `data` | `float[1024]` | `alignas(64)` | 4096-byte cache-aligned payload array. |

### Type Alias
- `using causal_tensor_entity = causal_entity<null_logic>;`

## 3. Algorithms, Concurrency & Invariants
- **Monotonic TAI Timestamping**: `generate_tai_time()` returns `static_cast<uint64_t>(std::chrono::tai_clock::now().time_since_epoch().count())`, providing leap-second-immune causal ordering.
- **Zero-Overhead State Transitions**: `pulse(uint64_t current_tick)` is `SLAB_FORCE_INLINE` and `noexcept`, invoking `logic.transition(*this, current_tick)` with no virtual dispatch.
- **Concurrency**: `ownership_mask` (`std::atomic<uint8_t>`) and `child_active_mask` (`std::atomic<uint32_t>`) support atomic ownership and branch-tracking updates across cores/accelerators, while `data` and non-atomic metadata rely on ownership discipline.

## 4. Public API & Signatures

```cpp
namespace slabflux::core {
    struct null_logic {
        void transition(auto&, uint64_t) noexcept {}
    };

    template <typename T, typename EntityType>
    concept SovereignStateMachine = requires(T sm, EntityType& e, uint64_t tick) {
        { sm.transition(e, tick) } -> std::same_as<void>;
    };

    template <typename StateMachine = null_logic>
    struct alignas(64) causal_entity {
        uint32_t next_free_idx;
        std::atomic<uint8_t> ownership_mask{0};
        uint64_t expiry_tick{0};
        static inline uint64_t generate_tai_time() noexcept;
        uint32_t entity_id;
        uint32_t parent_id;
        std::atomic<uint32_t> child_active_mask{0};
        StateMachine logic;
        SLAB_FORCE_INLINE void pulse(uint64_t current_tick) noexcept;
        alignas(64) float data[1024];
    };

    using causal_tensor_entity = causal_entity<null_logic>;
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
