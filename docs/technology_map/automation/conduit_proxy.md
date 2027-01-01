# SlabFlux Automation: Conduit Proxy ([`slabflux/automation/detail/conduit_proxy.hpp`](../../../include/slabflux/automation/detail/conduit_proxy.hpp))

## 1. Architectural Overview
Namespace: `slabflux::automation::detail`

`conduit_proxy` is an internal, zero-overhead adapter bridging `io::uring_egress`'s `PipelineLogic` callback contract (`on_raw_frame`) directly into a sharded lock-free automation ring (`core::mpmc_sharded_conduit`). Typically, bridging `io_uring` network egress/ingress callbacks into a multi-lane automation ring introduces `std::function` type-erasure indirection, intermediate buffer copies, or heap-allocated wrapper events—all of which degrade instruction-cache locality and add tail-latency jitter on a high-rate I/O thread.

Sitting at the boundary between `io_uring` frame reception and downstream automation lanes, `conduit_proxy` forwards non-null `EventType*` pointers from the `io_uring` buffer selection ring directly into `core::mpmc_sharded_conduit` as `core::tagged_pointer` tokens without intermediate copies, heap allocations, or dynamic dispatch. Engineers integrating `io::uring_egress` with a sharded automation conduit use this adapter rather than writing custom callback glue.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, std::size_t Capacity, std::size_t Lanes> class conduit_proxy`
- **Template Parameters:**
  - `EventType`: Frame payload type; must expose a static `EventType::ID` compatible with `core::tagged_pointer::pack`.
  - `Capacity`: Slot capacity per lane of the target `core::mpmc_sharded_conduit`.
  - `Lanes`: Number of shards/lanes in the target `core::mpmc_sharded_conduit`.
- **Members:**
  - `core::mpmc_sharded_conduit<core::tagged_pointer, Capacity, Lanes>& target_conduit_` (private, non-owning reference to the destination conduit).

## 3. Algorithms, Concurrency & Invariants
- **Hot-Path Frame Forwarding (`on_raw_frame`):**
  1. **Null Guard:** Checks `SL_EXPECT_FALSE(!frame)` and returns `false` immediately if the frame pointer is null.
  2. **Pointer Tagging:** Packs `EventType::ID` and `frame` into a `core::tagged_pointer` via `core::tagged_pointer::pack(EventType::ID, frame)`.
  3. **Non-Blocking Submission:** Submits the packed token to `target_conduit_.try_push(packed)` and returns its boolean result.
- **Concurrency:** `conduit_proxy` holds no mutable internal state of its own; multi-producer / multi-consumer thread safety is delegated entirely to `core::mpmc_sharded_conduit::try_push`.
- **Unused Parameter:** `bytes_received` is accepted (`[[maybe_unused]]`) solely to satisfy the `io::uring_egress` `PipelineLogic` signature contract.

## 4. Public API & Signatures
```cpp
namespace slabflux::automation::detail {

template <typename EventType, std::size_t Capacity, std::size_t Lanes>
class conduit_proxy {
public:
    explicit conduit_proxy(
        core::mpmc_sharded_conduit<core::tagged_pointer, Capacity, Lanes>& conduit
    ) noexcept;

    SLAB_FORCE_INLINE bool on_raw_frame(
        EventType* frame,
        [[maybe_unused]] int bytes_received
    ) noexcept;
};

} // namespace slabflux::automation::detail
```
- `explicit conduit_proxy(core::mpmc_sharded_conduit<core::tagged_pointer, Capacity, Lanes>& conduit) noexcept`: Binds the proxy to `conduit`.
- `on_raw_frame(EventType* frame, int bytes_received) noexcept`: Forces inlining (`SLAB_FORCE_INLINE`); returns `true` if `frame` was non-null and successfully pushed into `target_conduit_`, or `false` on null `frame` or conduit saturation.

## 5. Internal Dependencies
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp)
- [`slabflux/meta.hpp`](../../../include/slabflux/meta.hpp)
