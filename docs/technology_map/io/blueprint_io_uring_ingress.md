# Blueprint: io_uring_ingress (Kernel-Bypass Ingress & Egress)

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

> **Note:** No `include/slabflux/io/io_uring_ingress.hpp` header exists (for `io_uring` provided-buffer-ring ingress, see [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)). This blueprint documents the kernel-bypass ingress/egress primitives in the four headers above.

## 1. Architectural Role

These components implement zero-copy, descriptor-ring-driven packet ingress and egress across AF_XDP (`af_xdp_ingress`), `io_uring` SQPOLL (`baremetal_egress`), and DPDK (`dpdk_duplex`, `dpdk_egress`), decoupling user-space event processing from kernel syscalls and payload copies.

## 2. Core Components & API Quick-Reference

- **AF_XDP Ingress (`slabflux::io::af_xdp_ingress`):**
  - `bind_to_nic<Pool>(ifname, queue_id, pool)`: validates `SovereignUmemProvider<Pool>`, registers `xsk_umem` and creates `xsk_socket`.
  - `poll_rx(xdp_frame_ptr* out_frames)`: peeks up to `BATCH_SIZE = 32` RX descriptors, computes `base_val + desc->addr`, prefetches into L1D (`_mm_prefetch(..., _MM_HINT_T0)`), and wraps frames in `xdp_frame_ptr` (`xdp_frame_deleter` calls `recycle_frame` and wakes the kernel via `recvmsg(..., MSG_DONTWAIT)` only if `fill_needs_wakeup` is true).
- **`io_uring` Baremetal Egress (`slabflux::io::baremetal_egress<EventType, Capacity>`):**
  - Configures `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id` (with fallback to `IORING_SETUP_SQPOLL` or standard init).
  - `send(const EventType* ev)`: prepares `io_uring_prep_write` directly from pinned `EventType` memory and submits via `uring_shim::submit`.
- **DPDK Duplex (`slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize = 32, ReclamationPool = void>`):**
  - `poll_ingress()`: `rte_eth_rx_burst` + `rte_prefetch0`, packs `rte_mbuf*` into `core::tagged_pointer`, pushes batch to `ingress_conduit_`.
  - `poll_egress()`: pops batch from `egress_conduit_`, bulk-allocates mbufs, attaches external slab buffers via `rte_pktmbuf_attach_extbuf`, and calls `rte_eth_tx_burst`.
- **DPDK Egress (`slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>`):**
  - `poll()`: pops up to 32 `EventType*` pointers, attaches external slab memory with per-slot `slot_meta` (`rte_mbuf_ext_shared_info` + `slab_free_callback`), and transmits via `rte_eth_tx_burst`.

## 3. Integration & Constraints

- **Wait-Free Batching:** `af_xdp_ingress::poll_rx` and `dpdk_egress::poll` process up to 32 frames per call; `dpdk_duplex` enforces `MaxBurstSize > 0 && MaxBurstSize <= 64`.
- **Wakeup & Syscall Avoidance:** `af_xdp_ingress::recycle_frame` only issues `recvmsg` when `fill_needs_wakeup` is set; `baremetal_egress` relies on kernel SQPOLL polling.
- **Related Files:**
  - Headers: [`af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp), [`baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp), [`dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp), [`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
  - Foundation: [`foundation_io_uring_ingress.md`](foundation_io_uring_ingress.md)
