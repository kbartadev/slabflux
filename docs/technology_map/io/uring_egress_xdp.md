# SlabFlux I/O: io_uring Egress XDP ([`slabflux/io/uring_egress_xdp.hpp`](../../../include/slabflux/io/uring_egress_xdp.hpp))

## 1. Architectural Overview
Kernel-mediated socket sends (`io_uring_prep_send` or `sendto`) still traverse the kernel networking stack and allocate `sk_buff` descriptors, imposing a throughput ceiling and tail-latency jitter on high-rate packet transmission. `uring_egress_xdp` (in `namespace slabflux::io`) bypasses this bottleneck as SlabFlux's pure zero-copy `AF_XDP` egress boundary engine for unidirectional, kernel-bypass packet transmission from a lock-free conduit to an `AF_XDP` socket.

Operating over a page-locked UMEM-backed `PoolType`, it synchronizes an outbound `TargetConduit` directly with an `AF_XDP` socket's `tx_ring_` and `comp_ring_`. It pops outbound frames from `TargetConduit`, maps their UMEM pointers to `xdp_desc` offsets on `tx_ring_`, reclaims completed descriptors from `comp_ring_` back to `PoolType`, and amortizes `xdp_shim::socket_kick` doorbells without intermediate copies.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename TargetConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_egress_xdp`
- **Compile-time constraint**: `static_assert((RingEntries & (RingEntries - 1)) == 0, "XSK Ring Slots must be an exact power of 2");`
- **Private constants & members**:
  - `MAX_BURST_SIZE = 32`
  - `::xsk_socket* xsk_{nullptr}`
  - `::xsk_ring_prod tx_ring_{}`, `::xsk_ring_cons comp_ring_{}`
  - `TargetConduit& interconnect_conduit_`, `PoolType& mem_pool_`, `std::atomic<bool>& running_sentinel_`
  - `alignas(64) std::size_t inflight_count_{0}` — Cache-line isolated count of inflight TX descriptors.
  - `char* cached_umem_base_{nullptr}` — Cached UMEM base pointer from `mem_pool_.get_ptr(0)`.

## 3. Algorithms, Concurrency & Invariants
`poll_egress()` returns immediately if `!xsk_`, and otherwise executes 6 stages on the pinned network core:
1. **Reclaim Transmit Completions**: If `inflight_count_ > 0`, peeks up to `MAX_BURST_SIZE` (32) entries from `comp_ring_` via `xdp_shim::rx_peek`, converts each UMEM offset `addr` to `cached_umem_base_ + addr`, releases them via `mem_pool_.release_batch` (or `mem_pool_.release`), calls `xdp_shim::rx_release(&comp_ring_, comp_count)`, and decrements `inflight_count_`.
2. **Threshold Check**: If `inflight_count_ >= RingEntries`, emits `_mm_pause()` (on x86_64) and returns.
3. **Ingest Vector Burst**: Pops up to `std::min(RingEntries - inflight_count_, MAX_BURST_SIZE)` items from `interconnect_conduit_.pop_batch`. Returns early if `count == 0`.
4. **Reserve TX Descriptors**: Calls `xdp_shim::fill_reserve(&tx_ring_, count, &tx_idx)`. If `reserved_slots < count`, reverts unreserved items via `interconnect_conduit_.revert_batch` and clamps `count = reserved_slots` (returning early if `reserved_slots == 0`).
5. **Map UMEM Slots to Hardware Descriptors**:
   - Resolves each item's address via `extract_and_decouple`, `extract_via_subsumption`, raw pointer, or `.get_address()`, and optionally checks `validate_chrysalis()`.
   - Hardware invariant: if an item is null, vaporized (`safe_type_id == 0`), or fails `validate_chrysalis()`, releases any valid pointer back to `mem_pool_` and sets `tx_desc->len = 0` so the reserved descriptor slot remains valid.
   - Extracts `data_ptr` and `payload_len` (via `frame->data`/`frame->payload_length`, `frame->payload`/`frame->length`, or `sizeof(FrameType)`), writes `tx_desc->addr = static_cast<char*>(data_ptr) - cached_umem_base_` and `tx_desc->len = payload_len`, then submits via `xdp_shim::fill_submit(&tx_ring_, count)` and adds `count` to `inflight_count_`.
6. **Amortized Doorbell**: Calls `xdp_shim::socket_kick(xsk_)` only when `xdp_shim::fill_needs_wakeup(&tx_ring_)` is true.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename TargetConduit, typename PoolType, std::size_t RingEntries = 256>
    class alignas(64) uring_egress_xdp {
    public:
        explicit uring_egress_xdp(
            ::xsk_socket* xsk,
            ::xsk_ring_prod tx,
            ::xsk_ring_cons comp,
            TargetConduit& conduit,
            PoolType& pool,
            std::atomic<bool>& running
        ) noexcept;
        ~uring_egress_xdp() noexcept = default;
        uring_egress_xdp(const uring_egress_xdp&) = delete;
        uring_egress_xdp& operator=(const uring_egress_xdp&) = delete;

        inline void poll_egress() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
