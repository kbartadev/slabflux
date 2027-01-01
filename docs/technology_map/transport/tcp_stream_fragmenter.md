# SlabFlux Transport: TCP Stream Fragmenter ([`slabflux/transport/tcp_stream_fragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_fragmenter.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** User-space and fixed-slot packet transports cannot rely on kernel TCP segmentation for large L7 payloads, and naive per-packet allocation/pushing risks both ring-push overhead and pool-exhaustion deadlocks if locally batched packets are not flushed before waiting for pool capacity.
- **What It Is For & Where It Fits:** `tcp_stream_fragmenter<ConduitType, PoolType>` is a zero-allocation outbound L7-to-L4 fragmentation policy in `slabflux::transport` that slices arbitrary `std::string_view` payloads into 1460-byte MTU `raw_egress_packet` envelopes from `PoolType::make_raw()`, packs `core::tagged_pointer` tokens into a cache-aligned 16-entry batch, and flushes them to `ConduitType` (via `push_batch` or `try_push`), flushing partial batches before spinning on pool exhaustion. It sits between L7 payload producers and the outbound L4 `raw_egress_packet` conduit. Use it when transmitting payloads larger than a single 1460-byte packet slot.

## 1. Architectural Overview
Namespace: `slabflux::transport`

`tcp_stream_fragmenter` is a zero-allocation outbound L7 stream fragmentation policy. It slices arbitrary-length `std::string_view` application payloads into MTU-sized (1460-byte) `raw_egress_packet` envelopes allocated from a `PoolType`, packs them into `core::tagged_pointer` tokens, and flushes them in vectorized batches of up to 16 packets into an outbound `ConduitType` ring buffer.

## 2. Data Structures & Template Parameters

### `template <typename ConduitType, typename PoolType> class tcp_stream_fragmenter`
- **Template Parameters**:
  - `ConduitType`: Outbound ring buffer conduit. Checked at compile time via `IsVectorConduit`:
    ```cpp
    static constexpr bool IsVectorConduit = requires(ConduitType c, core::tagged_pointer* b, std::size_t s) {
        c.push_batch(b, s);
    };
    ```
    If `IsVectorConduit` is true, `flush_to_conduit` uses `push_batch()`; otherwise it falls back to per-element `try_push()`.
  - `PoolType`: Packet memory pool exposing `make_raw()`, returning a pointer whose `header` contains `connection_id`, `type_id`, `frame_length`, and `is_last`, and whose `payload` buffer holds at least 1460 bytes.
- **Members**:
  - `ConduitType& egress_conduit_`
  - `PoolType& pool_`

## 3. Algorithms & Invariants
- **Linear MTU Slicing (`fragment_and_push`)**:
  - Iterates while `bytes_remaining > 0`, clamping each slice to `min(bytes_remaining, 1460)`.
  - Allocates a `raw_egress_packet` via `pool_.make_raw()`.
  - **Backpressure Deadlock Avoidance**: If `pool_.make_raw()` returns `nullptr`, any locally accumulated `token_batch` (`batch_idx > 0`) is flushed to `egress_conduit_` immediately before spinning with `_mm_pause()` (on x86_64) to free pool capacity.
  - Populates `packet->header.connection_id`, `type_id`, `frame_length = slice_size`, and `is_last = (bytes_remaining == slice_size) ? 1 : 0`.
  - Copies `slice_size` bytes into `packet->payload` via `std::memcpy` and packs `core::tagged_pointer::pack(raw_egress_packet::ID, packet)` into a cache-aligned stack array `alignas(64) core::tagged_pointer token_batch[16]`.
  - Flushes to the conduit whenever `batch_idx == 16` and flushes any trailing fractional batch after the loop exits.
- **Conduit Flushing (`flush_to_conduit`)**:
  - For vector conduits (`IsVectorConduit`), loops `egress_conduit_.push_batch(tokens + pushed, count - pushed)` with `_mm_pause()` until all `count` tokens are accepted.
  - For scalar conduits, loops `egress_conduit_.try_push(tokens[i])` with `_mm_pause()` per token.

## 4. Public API & Signatures

```cpp
namespace slabflux::transport {

    template <typename ConduitType, typename PoolType>
    class tcp_stream_fragmenter {
    public:
        explicit tcp_stream_fragmenter(ConduitType& conduit, PoolType& pool) noexcept;

        inline void fragment_and_push(
            uint32_t connection_id,
            uint16_t type_id,
            std::string_view large_payload) noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp) — `core::tagged_pointer`
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp) — `raw_egress_packet`
