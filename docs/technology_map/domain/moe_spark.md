# SlabFlux DOMAIN: MOE Spark ([`slabflux/domain/moe_spark.hpp`](../../../include/slabflux/domain/moe_spark.hpp))

## 1. Architectural Overview
Namespace: `slabflux::domain`

In multi-GPU Mixture-of-Experts (MoE) pipelines, passing tensor payloads through standard heap-allocated queues or copying weights across CPU/GPU boundaries causes allocator jitter, memory-copy overhead, and premature buffer reclamation if ownership is tied to CPU-side RAII scope exit. `moe_spark.hpp` provides `moe_dispatcher`, a task scheduling and dispatch layer that coordinates a pinned MPMC slab pool (`Allocator`), an inbound network conduit (`Conduit`), and a timing wheel (`Wheel`) to dispatch 4 KB inline-weight tensor tasks to multiple GPU workers without copying or freeing the underlying slab slot on handoff. On each `process_tick()`, it advances timeout state, pops an `ai_tensor_entity` handle from `inbound_pipe_`, assigns target GPU ownership (`0b10` for GPU #1 when `expert_id == 0`, otherwise `0b100` for GPU #2) via an atomic `ownership_mask` release store, and calls `incoming.release()` so the slab slot stays alive for the downstream GPU worker.

## 2. Data Structures & Memory Layout
- `struct ai_tensor_entity`:
  - `uint32_t next;` — Intrusive link index for the slab free-list.
  - `std::atomic<uint8_t> ownership_mask{0};` — Cross-device ownership bitmask:
    - Bit 0 (`0b001`): CPU core is reading
    - Bit 1 (`0b010`): GPU #1 is working
    - Bit 2 (`0b100`): GPU #2 is working
  - `uint32_t expert_id;` — Target AI expert model (`0`: NLP, `1`: Vision).
  - `uint32_t timeout_node_id;` — Identifier for timing-wheel timeout tracking.
  - `float weights[1024];` — 4,096-byte weight payload visible to the GPU.
- `template <typename Allocator, typename Conduit, typename Wheel> class moe_dispatcher`:
  - `Allocator& memory_pool_;` — Reference to the slab/pinned memory pool.
  - `Conduit& inbound_pipe_;` — Reference to the inbound conduit.
  - `Wheel& timing_wheel_;` — Reference to the timeout management wheel.

## 3. Algorithms & Invariants
`process_tick()`:
1. Advances timeout state by calling `timing_wheel_.tick()`.
2. Polls the inbound channel with `inbound_pipe_.try_pop(memory_pool_)`, yielding an `event_ptr<ai_tensor_entity>`-like handle (`incoming`).
3. If an entity is received:
   - Selects the target GPU bitmask based on `incoming->expert_id`: `0b10` (GPU #1) when `expert_id == 0`, otherwise `0b100` (GPU #2).
   - Publishes ownership using `incoming->ownership_mask.store(mask, std::memory_order_release)`.
   - Calls `incoming.release()` to transfer ownership to the downstream GPU worker and prevent automatic pool reclamation on scope exit.

## 4. Public API & Signatures
```cpp
namespace slabflux::domain {
    struct ai_tensor_entity {
        uint32_t next;
        std::atomic<uint8_t> ownership_mask{0};
        uint32_t expert_id;
        uint32_t timeout_node_id;
        float weights[1024];
    };

    template <typename Allocator, typename Conduit, typename Wheel>
    class moe_dispatcher {
    public:
        moe_dispatcher(Allocator& pool, Conduit& pipe, Wheel& time);
        void process_tick();
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/pinned_allocator_mpmc.hpp`](../../../include/slabflux/core/pinned_allocator_mpmc.hpp)
- [`slabflux/core/network_conduit.hpp`](../../../include/slabflux/core/network_conduit.hpp)
- [`slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp)
