# SlabFlux Domain: Causal Backbone ([`causal_backbone.hpp`](../../../include/slabflux/domain/causal_backbone.hpp))

## 1. Architectural Overview
Namespace: `slabflux::domain`

Standard task-dispatch queues and dynamic memory allocators introduce heap allocation jitter, mutex contention, and branch-misprediction penalties when routing tensor workloads across accelerators, while unmonitored task lifetimes risk silent stalls without deterministic timeout accounting. `causal_backbone.hpp` implements `moe_dispatcher`, the Mixture-of-Experts (MoE) tensor dispatch coordinator for deterministic, single-producer/single-consumer AI workloads. Coordinating an isolated pinned slab allocator (`Allocator`), an inbound SPSC conduit (`Conduit`), and a hierarchical timing wheel (`Wheel`), it pulls `ai_tensor_entity` requests, schedules a 100 ms timeout budget, publishes GPU/expert ownership branchlessly via `ownership_mask` with release semantics in O(1) time per tick, and reports expired tasks to optional `security::semiotic_tapestry` and `rte::error_arbiter<1024>` telemetry sinks.

## 2. Data Structures, Memory Layout & Alignment
- **`struct alignas(64) ai_tensor_entity`**
  - Alignment: `alignas(64)` for cache-line efficiency.
  - Fields:
    - `uint32_t next` — Intrusive index for the slab free-list.
    - `std::atomic<uint8_t> ownership_mask{ 0 }` — Atomic bitmask signaling GPU/expert ownership.
    - `uint32_t expert_id` — Target MoE expert identifier.
    - `uint32_t entity_id` — Unique entity/slot identifier assigned during ingress.
    - `float weights[1024]` — Inline 4 KB tensor weight buffer.
- **`template <typename Allocator, typename Conduit, typename Wheel> class moe_dispatcher`**
  - `Allocator& memory_pool_` — Reference to the slab allocator pool.
  - `Conduit& inbound_pipe_` — Reference to the inbound request conduit.
  - `Wheel& timing_wheel_` — Reference to the timing wheel for task expiration.
  - `const security::semiotic_tapestry* tapestry_{nullptr}` — Optional hardware-level telemetry tapestry.
  - `rte::error_arbiter<1024>* arbiter_{nullptr}` — Optional deterministic error arbiter.

## 3. Algorithms, Concurrency & Invariants
- **O(1) Dispatcher Tick (`process_tick`, marked `SLAB_HOT`):**
  1. **Timeout Expiration:** Advances `timing_wheel_.tick()`, which returns an intrusive linked list of expired entity IDs terminated by `Wheel::END_OF_LIST`. For each expired ID (expected rare via `SL_EXPECT_FALSE`):
     - If `tapestry_` is bound, calls `tapestry_->engrave_anomaly(0x11, expired_id)` (`0x11` = timeout anomaly).
     - If `arbiter_` is bound, calls `arbiter_->record_error(rte::error_domain::compute, 0x1111, rte::error_severity::warning, expired_id)`.
     - Advances via `memory_pool_.get_by_index(expired_id)->timer_next`.
  2. **Inbound Scheduling & Branchless Expert Routing:** Drains `inbound_pipe_.pop()` pointers. For each `incoming_request`:
     - Schedules a 100 ms budget in `timing_wheel_.schedule(incoming_request->entity_id, 100)`.
     - Computes the GPU/expert bitmask branchlessly as `static_cast<uint8_t>(1 << (incoming_request->expert_id + 1))` (e.g., `expert_id 0 -> 0b0010`, `expert_id 1 -> 0b0100`).
     - Publishes ownership with `incoming_request->ownership_mask.store(target_mask, std::memory_order_release)` so downstream GPU/expert workers observe initialized tensor state.

## 4. Public API & Signatures
- `struct alignas(64) ai_tensor_entity`
- `template <typename Allocator, typename Conduit, typename Wheel> class moe_dispatcher`
  - `moe_dispatcher(Allocator& pool, Conduit& pipe, Wheel& time)`
  - `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept`
  - `void bind_error_arbiter(rte::error_arbiter<1024>* arbiter) noexcept`
  - `SLAB_HOT void process_tick() noexcept`

## 5. Internal Dependencies
- [`slabflux/core/pinned_allocator_isolated.hpp`](../../../include/slabflux/core/pinned_allocator_isolated.hpp)
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp)
- [`slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
