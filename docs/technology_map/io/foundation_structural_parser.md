# Foundation: structural_parser.hpp

**Mapped Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Theoretical & Hardware Foundation

Low-latency packet I/O eliminates per-packet system calls and intermediate buffer copies by sharing descriptor rings and pinned memory regions directly between user space and the NIC or kernel:

- **AF_XDP Zero-Copy (`af_xdp_ingress`):** Maps a user-space UMEM region to NIC RX/Fill rings (`xsk_umem`, `xsk_socket`). Descriptors carry UMEM offsets rather than virtual pointers; user space rematerializes virtual addresses from `buffer_area_ + desc->addr`, prefetches into L1D (`_mm_prefetch(..., _MM_HINT_T0)`), and recycles offsets back to the Fill Ring via RAII deleters.
- **`io_uring` SQPOLL Egress (`baremetal_egress`):** Offloads submission-queue polling to a kernel thread pinned to a dedicated core (`IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`), allowing non-blocking write submissions without per-send syscalls.
- **DPDK Burst & External Buffer Attachment (`dpdk_duplex`, `dpdk_egress`):** Polls NIC queues in cache-bounded bursts (`rte_eth_rx_burst`, `rte_eth_tx_burst`), prefetches packet payloads (`rte_prefetch0`), optionally vectorizes tagged-pointer packing with AVX-512 (`_mm512_loadu_si512`, `_mm512_storeu_si512`), and attaches user-space slab slots directly to `rte_mbuf` descriptors via `rte_pktmbuf_attach_extbuf` and `rte_mbuf_ext_shared_info` callbacks so NIC DMA reads slab memory without copying.

## 2. Grounding in Codebase

- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp) (`slabflux::io`):
  - `xdp_frame_deleter`, `xdp_frame_ptr` (`std::unique_ptr<char, xdp_frame_deleter>`), concepts `SovereignUmemProvider` and `XdpFrame`.
  - `class alignas(64) af_xdp_ingress` (`BATCH_SIZE = 32`): `bind_to_nic(...)` (configures `umem_params` with `fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`), `recycle_frame(uint64_t addr)`, and `poll_rx(xdp_frame_ptr* out_frames)`.
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp) (`slabflux::io`):
  - `template<typename EventType, size_t Capacity> class baremetal_egress`: initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (falling back to `IORING_SETUP_SQPOLL`, then `0`) and submits writes via `uring_shim::get_sqe`, `io_uring_prep_write`, and `uring_shim::submit`.
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp) (`slabflux::transport`):
  - Concept `HardwareBurstSource`, `reclamation_policy<PoolType, T>`.
  - `template <typename InboundConduit, typename OutboundConduit, std::size_t MaxBurstSize = 32, typename ReclamationPool = void> class alignas(64) dpdk_duplex` (`MaxBurstSize <= 64`): `poll_ingress()` (uses `rte_eth_rx_burst`, `rte_prefetch0`, `core::tagged_pointer::pack`, and AVX-512 when `__AVX512F__` is defined) and `poll_egress()` (uses `rte_pktmbuf_alloc_bulk`, `rte_pktmbuf_attach_extbuf`, `rte_eth_tx_burst`).
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp) (`slabflux::io`):
  - `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`: maintains per-slot `slot_meta` (`rte_mbuf_ext_shared_info`, `std::atomic<uint16_t> ref_count`) with `slab_free_callback`, and `poll()` bursting up to 32 frames via `rte_pktmbuf_alloc_bulk`, `rte_pktmbuf_attach_extbuf`, and `rte_eth_tx_burst`.

## 3. References

1. **Langdale, G., & Lemire, D.** (2019). *Parsing Gigabytes of JSON per Second*. The VLDB Journal.
2. **Intel Corporation**. *Intel Intrinsics Guide*.
