# Blueprint: uring_duplex_xdp.hpp

**Header:** [`include/slabflux/io/uring_duplex_xdp.hpp`](../../../include/slabflux/io/uring_duplex_xdp.hpp)

## 1. Architectural Role
Unified `AF_XDP` zero-copy duplex engine in `slabflux::io` (note: despite its filename, this class uses `xdp_shim` across the four XSK rings—Fill, Completion, RX, TX—and does not use `io_uring`). It executes a fused completion-reclaim, RX-reap, Fill-refill, and TX-dispatch cycle in a single poll call.

## 2. Core Components & API Quick-Reference
- **`template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex_xdp`**
  - **Compile-Time Guard:** `RingEntries` must be a power of 2.
  - **Constant:** `static constexpr std::size_t BATCH_SIZE = 32;`
  - **Constructor:** `explicit uring_duplex_xdp(::xsk_socket* xsk, ::xsk_ring_prod fill, ::xsk_ring_cons comp, ::xsk_ring_cons rx, ::xsk_ring_prod tx, InboundConduit& in_q, OutboundConduit& out_q, PoolType& pool, std::atomic<bool>& running) noexcept`
    - Stores XSK socket/ring handles, conduits, pool, running sentinel, and caches `cached_umem_base_ = reinterpret_cast<char*>(mem_pool_.get_ptr(0))`.
  - **`SLAB_HOT void poll_runtime() noexcept`**
    1. **TX Completion Reclaim:** When `tx_inflight_ > 0`, peeks up to 32 entries from `comp_ring_`, converts UMEM offsets to `FramePtr` via `cached_umem_base_ + addr`, releases via `mem_pool_.release_batch` or `release`, and decrements `tx_inflight_`.
    2. **Ingress Burst & Fill Refill:** Peeks up to 32 `xdp_desc` entries from `rx_ring_`, sets `frame->payload_length = desc->len`, packs `core::tagged_pointer::pack(0, frame)` (with optional `embed_symmetry` / `anchor_to_lightcone`), pushes to `ingress_conduit_.push_batch`, and refills `fill_ring_` with the reaped UMEM addresses.
    3. **Egress Burst:** Pops up to `min(RingEntries - tx_inflight_, 32)` items from `egress_conduit_`, reserves `tx_ring_` descriptors, writes `desc->addr = static_cast<char*>(frame->data) - cached_umem_base_` and `desc->len = frame->payload_length`, submits, and reverts unsubmitted items via `egress_conduit_.revert_batch`.
    4. **Doorbell:** Calls `xdp_shim::socket_kick(xsk_)` if `fill_needs_wakeup` is true on `fill_ring_` or `tx_ring_`.

## 3. Integration & Constraints
- **UMEM Addressing:** Requires `PoolType` to expose `get_ptr(0)` returning the contiguous UMEM base and `make_raw()` / `release()` compatible with `transport::raw_tcp_frame`.
- **Alignment:** Class, `tx_inflight_`, and `rx_total_ingressed_` are `alignas(64)`.
- **Dependencies:** [`include/slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
