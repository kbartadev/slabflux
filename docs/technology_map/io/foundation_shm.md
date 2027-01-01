# Foundation: shm.hpp

## 1. Theoretical & Hardware Foundation

This topic groups the kernel-bypass and zero-copy I/O engines in `include/slabflux/io/`:

- **AF_XDP Zero-Copy UMEM Ring Mapping (`af_xdp_ingress.hpp`):** `AF_XDP` maps a user-space UMEM region directly to NIC hardware RX/Fill/TX/Completion descriptor rings, eliminating kernel `sk_buff` allocation and copy overhead. Frames received on the RX ring are wrapped in RAII handles whose deleters return UMEM addresses to the NIC Fill ring in `O(1)`.
- **DPDK Poll-Mode Burst I/O & External Buffer Attachment (`dpdk_duplex.hpp`, `dpdk_egress.hpp`):** DPDK polls NIC queues directly from user space in cache-aligned bursts (`rte_eth_rx_burst` / `rte_eth_tx_burst`), prefetching packet data into L1 (`rte_prefetch0`) and vectorizing `core::tagged_pointer` packing with AVX-512 (`_mm512_loadu_si512`, `_mm512_or_si512`, `_mm512_and_si512`, `_mm512_storeu_si512`). On egress, `rte_pktmbuf_attach_extbuf` attaches slab-allocated memory directly to `rte_mbuf` descriptors with custom `rte_mbuf_ext_shared_info` reclamation callbacks, avoiding payload copies.
- **Asynchronous `io_uring` SQPOLL Egress (`baremetal_egress.hpp`):** Linux `io_uring` with `IORING_SETUP_SQPOLL` (and optional `IORING_SETUP_SQ_AFF`) offloads submission queue polling to a pinned kernel thread, allowing user-space `send` calls to prepare SQEs (`io_uring_prep_write`) and advance the submission ring without per-packet write syscalls in the steady state.

## 2. Grounding in Codebase

- **Verified Headers & Symbols:**
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp) (namespace `slabflux::io`):
    - `xdp_frame_deleter`, `xdp_frame_ptr` (`std::unique_ptr<char, xdp_frame_deleter>`), concepts `SovereignUmemProvider` and `XdpFrame`.
    - `alignas(64) af_xdp_ingress` (`BATCH_SIZE = 32`): `bind_to_nic` (configures UMEM with `fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `rx_size = 2048`, `tx_size = 2048`), `recycle_frame` (`xdp_shim::fill_reserve` / `fill_submit` / `fill_needs_wakeup` + `recvmsg(..., MSG_DONTWAIT)`), and `poll_rx` (`xdp_shim::rx_peek`, `_mm_prefetch(..., _MM_HINT_T0)`, `xdp_shim::rx_release`).
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp) (namespace `slabflux::io`):
    - `baremetal_egress<EventType, Capacity>`: initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (falling back to `IORING_SETUP_SQPOLL`, then `0`), and `send(const EventType* ev)` submits `io_uring_prep_write` via `uring_shim::get_sqe` and `uring_shim::submit`.
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp) (namespace `slabflux::transport`):
    - `HardwareBurstSource` concept (`rte_eth_rx_burst`), `reclamation_policy<PoolType, T>`, `alignas(64) dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize = 32, ReclamationPool = void>` (constrained by `core::Conduit`, `MaxBurstSize <= 64`), `poll_ingress()`, and `poll_egress()`.
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp) (namespace `slabflux::io`):
    - `alignas(64) dpdk_egress<EventType, Capacity, ConduitType, PoolType>`: manages per-slot `slot_meta` (`rte_mbuf_ext_shared_info`, `PoolType*`, `std::atomic<uint16_t> ref_count`), `slab_free_callback`, and `poll()` (`tx_conduit_.pop_batch(..., 32)`, `rte_pktmbuf_alloc_bulk`, `rte_pktmbuf_attach_extbuf`, `rte_eth_tx_burst`).

## 3. References

1. **Linux Kernel Documentation**. *AF_XDP (`Documentation/networking/af_xdp.rst`)* and *`io_uring` (`IORING_SETUP_SQPOLL`)*.
2. **DPDK Project**. *Data Plane Development Kit Programmer's Guide* (`rte_eth_rx_burst`, `rte_eth_tx_burst`, `rte_pktmbuf_attach_extbuf`).
