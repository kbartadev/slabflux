# Foundation: uring_duplex_xdp.hpp

**Header:** [`include/slabflux/io/uring_duplex_xdp.hpp`](../../../include/slabflux/io/uring_duplex_xdp.hpp)

## 1. Theoretical & Hardware Foundation

`AF_XDP` (`XSK`) provides zero-copy kernel-bypass packet I/O by sharing four lockless single-producer/single-consumer ring buffers between user space and the NIC driver over a common UMEM memory region:

1. **Fill Ring (`xsk_ring_prod`):** User space supplies free UMEM frame addresses to the NIC for future packet reception.
2. **RX Ring (`xsk_ring_cons`):** NIC posts descriptors (`xdp_desc` with UMEM offset `addr` and byte length `len`) for received packets.
3. **TX Ring (`xsk_ring_prod`):** User space submits descriptors pointing to UMEM frames to be transmitted.
4. **Completion Ring (`xsk_ring_cons`):** NIC returns UMEM addresses of transmitted frames so user space can reclaim them to the pool.

`uring_duplex_xdp` fuses all four rings into a single batched `poll_runtime()` loop, caching `cached_umem_base_` to convert between UMEM offsets and virtual pointers without per-frame lookups and amortizing kernel wakeups (`socket_kick`) only when `fill_needs_wakeup` is set.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_duplex_xdp.hpp`](../../../include/slabflux/io/uring_duplex_xdp.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex_xdp`
- **Key Invariants & Implementation Details:**
  - **Ring Constraints:** `static_assert((RingEntries & (RingEntries - 1)) == 0)`; `BATCH_SIZE = 32`.
  - **Base Address Caching:** Constructor caches `cached_umem_base_ = reinterpret_cast<char*>(mem_pool_.get_ptr(0))`.
  - **Hot-Path Loop (`SLAB_HOT void poll_runtime() noexcept`):**
    1. **Completion Reclamation:** When `tx_inflight_ > 0`, peeks up to 32 entries from `comp_ring_` via `xdp_shim::rx_peek` / `xdp_shim::comp_addr`, releases them to `mem_pool_`, and decrements `tx_inflight_`.
    2. **Ingress Burst:** Peeks up to 32 descriptors from `rx_ring_`, updates `raw_tcp_frame::payload_length`, packs `core::tagged_pointer::pack(0, frame)`, releases `rx_ring_`, and pushes the batch to `ingress_conduit_`.
    3. **Fill Ring Refill:** Reserves `rx_count` slots on `fill_ring_` (`xdp_shim::fill_reserve`) and submits `recycled_addrs` (`xdp_shim::fill_submit`).
    4. **Egress Burst:** Pops up to `std::min(RingEntries - tx_inflight_, BATCH_SIZE)` items from `egress_conduit_`, reserves `tx_ring_` slots, sets `desc->addr = static_cast<char*>(frame->data) - cached_umem_base_` and `desc->len = frame->payload_length`, and reverts unsubmitted items if `tx_res < pulled`.
    5. **Amortized Doorbell:** Calls `xdp_shim::socket_kick(xsk_)` if `xdp_shim::fill_needs_wakeup(&fill_ring_) || xdp_shim::fill_needs_wakeup(&tx_ring_)`.

## 3. References

1. Linux Kernel Documentation. "AF_XDP", kernel.org.
