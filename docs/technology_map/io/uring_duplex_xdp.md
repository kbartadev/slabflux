# SlabFlux I/O: uring_duplex_xdp ([`slabflux/io/uring_duplex_xdp.hpp`](../../../include/slabflux/io/uring_duplex_xdp.hpp))

## 1. Architectural Overview
Even with `io_uring`, traversing the kernel networking stack (`sk_buff` allocation, protocol stack processing, and socket buffer copies) introduces microsecond-scale latency and CPU overhead that bottlenecks line-rate packet processing. `uring_duplex_xdp` (in `namespace slabflux::io`) addresses this as SlabFlux's pure kernel-bypass `AF_XDP` duplex engine for conduit-driven architectures.

In a single vectorized poll loop over a shared UMEM-backed `PoolType`, `uring_duplex_xdp` orchestrates all four XDP rings (`fill_ring_`, `comp_ring_`, `rx_ring_`, `tx_ring_`) to bridge `InboundConduit` (for reaped RX tokens) and `OutboundConduit` (for pending TX frames). This enables bidirectional frame transport between lock-free conduits directly at the NIC level with zero intermediate copies and amortized kernel wakeups via `xdp_shim::socket_kick`.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex_xdp`
- **Compile-time constraint**: `static_assert((RingEntries & (RingEntries - 1)) == 0, "XSK Ring Slots must be power-of-two");`
- **Private constants & members**:
  - `BATCH_SIZE = 32`
  - `::xsk_socket* xsk_{nullptr}`
  - `::xsk_ring_prod fill_ring_{}`, `::xsk_ring_cons comp_ring_{}`, `::xsk_ring_cons rx_ring_{}`, `::xsk_ring_prod tx_ring_{}`
  - `InboundConduit& ingress_conduit_`, `OutboundConduit& egress_conduit_`, `PoolType& mem_pool_`, `std::atomic<bool>& running_sentinel_`
  - `alignas(64) std::size_t tx_inflight_{0}` — Cache-line isolated inflight TX descriptor count.
  - `alignas(64) uint64_t rx_total_ingressed_{0}` — Cache-line isolated RX frame counter.
  - `char* cached_umem_base_{nullptr}` — Cached base pointer from `mem_pool_.get_ptr(0)` for O(1) UMEM offset/address translation.

## 3. Algorithms, Concurrency & Invariants
`poll_runtime()` (marked `SLAB_HOT`, `noexcept`) returns early if `!xsk_`, and otherwise executes a 5-stage fused cycle:
1. **Reclaim TX Completions**: If `tx_inflight_ > 0`, peeks up to `BATCH_SIZE` (32) descriptors from `comp_ring_` via `xdp_shim::rx_peek`. Translates each UMEM offset `addr` to `cached_umem_base_ + addr`, releases the batch via `mem_pool_.release_batch` (or `mem_pool_.release`), calls `xdp_shim::rx_release(&comp_ring_, comp_count)`, and decrements `tx_inflight_`.
2. **Process Ingress Burst**: Peeks up to `BATCH_SIZE` descriptors from `rx_ring_`. For each `xdp_desc`, records `recycled_addrs[i] = desc->addr`, sets `frame->payload_length = static_cast<uint16_t>(desc->len)` on `raw_tcp_frame*`, packs `core::tagged_pointer::pack(0, frame)`, optionally invokes `embed_symmetry` or `anchor_to_lightcone`, releases `rx_ring_`, increments `rx_total_ingressed_`, and pushes `rx_tokens` to `ingress_conduit_.push_batch`.
3. **Refill Fill Ring**: Immediately reserves `rx_count` slots on `fill_ring_` via `xdp_shim::fill_reserve`, writes `recycled_addrs[i]`, and submits via `xdp_shim::fill_submit`.
4. **Process Egress Burst**: If `tx_inflight_ < RingEntries`, pops up to `std::min(RingEntries - tx_inflight_, BATCH_SIZE)` items from `egress_conduit_.pop_batch`. Reserves slots on `tx_ring_`, sets `desc->addr = static_cast<char*>(frame->data) - cached_umem_base_` and `desc->len = frame->payload_length`, submits `tx_res` slots, and increments `tx_inflight_`. Any unsubmitted items (`tx_res < pulled`) are reverted via `egress_conduit_.revert_batch`.
5. **Amortized Doorbells**: Calls `xdp_shim::socket_kick(xsk_)` only if `xdp_shim::fill_needs_wakeup(&fill_ring_) || xdp_shim::fill_needs_wakeup(&tx_ring_)`.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256>
    class alignas(64) uring_duplex_xdp {
    public:
        explicit uring_duplex_xdp(
            ::xsk_socket* xsk,
            ::xsk_ring_prod fill, ::xsk_ring_cons comp,
            ::xsk_ring_cons rx, ::xsk_ring_prod tx,
            InboundConduit& in_q, OutboundConduit& out_q,
            PoolType& pool, std::atomic<bool>& running
        ) noexcept;

        SLAB_HOT void poll_runtime() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
