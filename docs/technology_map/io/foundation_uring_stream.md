# Foundation: uring_stream.hpp

## 1. Theoretical & Hardware Foundation

The SlabFlux streaming I/O layer spans `io_uring`, AF_XDP, and DPDK transports to decouple network packet acquisition and transmission from kernel socket buffering and dynamic heap allocation:

- **AF_XDP Smart-Handle Zero-Copy Ingress (`af_xdp_ingress`):** Binds a `SovereignUmemProvider` slab directly to an AF_XDP `xsk_socket` (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`). `poll_rx()` peeks up to `BATCH_SIZE` (`32`) descriptors, rematerializes virtual pointers from `buffer_area_ + desc->addr`, issues `_mm_prefetch(..., _MM_HINT_T0)` per frame, and wraps each pointer in `xdp_frame_ptr` (`std::unique_ptr<char, xdp_frame_deleter>`) so destruction automatically recycles the UMEM address back to `fill_ring_` via `recycle_frame()`.
- **SQPOLL Baremetal Egress (`baremetal_egress`):** Configures `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (pinned to `sq_core_id`, with fallback to `IORING_SETUP_SQPOLL` and then default `io_uring_queue_init`). `send()` submits `io_uring_prep_write` directly from pinned `EventType*` memory without waiting for completion.
- **DPDK Duplex Burst & AVX-512 Token Packing (`dpdk_duplex`):** Located in `namespace slabflux::transport`, `dpdk_duplex` constrains `InboundConduit` and `OutboundConduit` with `core::Conduit` and bounds `MaxBurstSize <= 64` (default `32`). On ingress (`poll_ingress()`), it acquires packets via `rte_eth_rx_burst`, prefetches payloads with `rte_prefetch0`, and—when `__AVX512F__` is enabled and `InboundConduit::value_type` is `core::tagged_pointer`—packs 8 pointers at a time using `_mm512_loadu_si512`, `_mm512_and_si512`, `_mm512_or_si512`, and `_mm512_storeu_si512`. On egress (`poll_egress()`), it attaches slab payloads to `rte_mbuf`s via `rte_pktmbuf_attach_extbuf` and a shared `rte_mbuf_ext_shared_info` callback (`reclamation_policy::execute`).
- **Per-Slot External Buffer Reclamation (`dpdk_egress`):** Pre-allocates a `Capacity`-sized `slot_meta[]` array, each holding its own `rte_mbuf_ext_shared_info` and `std::atomic<uint16_t> ref_count`. On `poll()`, `dpdk_egress` pops up to `32` `EventType*` pointers, resolves `pool_idx = mem_pool_.get_index(raw_packet)`, increments `rte_mbuf_ext_refcnt_update(&sm.shinfo, 1)`, attaches the slab slot with `rte_pktmbuf_attach_extbuf`, and transmits via `rte_eth_tx_burst`.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::io::SovereignUmemProvider`, `slabflux::io::XdpFrame`, `slabflux::io::xdp_frame_deleter`, `slabflux::io::xdp_frame_ptr`, `slabflux::io::af_xdp_ingress` (`alignas(64)`, `BATCH_SIZE = 32`, `bind_to_nic`, `recycle_frame`, `poll_rx`) — in `af_xdp_ingress.hpp`.
  - `slabflux::io::baremetal_egress<EventType, Capacity>` (`send(const EventType*) noexcept`) — in `baremetal_egress.hpp`.
  - `slabflux::transport::HardwareBurstSource`, `slabflux::transport::reclamation_policy<PoolType, T>`, `slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize, ReclamationPool>` (`alignas(64)`, `poll_ingress`, `poll_egress`) — in `dpdk_duplex.hpp`.
  - `slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>` (`alignas(64)`, `slot_meta`, `slab_free_callback`, `poll`) — in `dpdk_egress.hpp`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Paxson, V. "End-to-End Internet Packet Dynamics", IEEE/ACM Transactions on Networking.
