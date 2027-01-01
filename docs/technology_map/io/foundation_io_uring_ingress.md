# Foundation: io_uring_ingress.hpp

## 1. Theoretical & Hardware Foundation

Low-latency ingress and egress in the `io` subsystem rely on shared-memory descriptor rings that decouple user-space event processing from kernel syscalls and copy paths:

- **AF_XDP Descriptor Ring Ingress (`af_xdp_ingress.hpp`):** Receives packet batches of up to `BATCH_SIZE = 32` descriptors from `rx_ring_`, computes virtual addresses in registers from the registered UMEM base (`base_val + desc->addr`), prefetches packet headers into L1D (`_mm_prefetch(..., _MM_HINT_T0)`), wraps each frame in an `xdp_frame_ptr` (`std::unique_ptr<char, xdp_frame_deleter>`), and returns consumed frames to `fill_ring_` via `recycle_frame`, issuing `recvmsg(..., MSG_DONTWAIT)` only when `fill_needs_wakeup` is true.
- **`io_uring` SQPOLL Egress (`baremetal_egress.hpp`):** Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id`, preparing writes directly from pinned `EventType` buffers via `io_uring_prep_write`.
- **DPDK Duplex & Egress (`dpdk_duplex.hpp`, `dpdk_egress.hpp`):** Performs burst RX via `rte_eth_rx_burst` with `rte_prefetch0` and zero-copy TX via `rte_pktmbuf_attach_extbuf` + `rte_eth_tx_burst`.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::io::af_xdp_ingress` (`BATCH_SIZE = 32`, `bind_to_nic`, `recycle_frame`, `poll_rx`), `SovereignUmemProvider`, `XdpFrame`, `xdp_frame_deleter`, `xdp_frame_ptr`.
  - `slabflux::io::baremetal_egress<EventType, Capacity>`: `send(const EventType* ev)`.
  - `slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize, ReclamationPool>`: `poll_ingress()`, `poll_egress()`.
  - `slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>`: `poll()`.

## 3. References

1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
2. **Høiland-Jørgensen, T., et al.** (2018). *The eXpress Data Path: Fast Programmable Packet Processing in the OS Kernel*. CoNEXT.
