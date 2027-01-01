# Blueprint: I/O Kernel-Bypass Architecture

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Architectural Role

The `io` kernel-bypass layer moves packets and events between NIC hardware rings, kernel `io_uring` queues, and SlabFlux conduits without per-packet heap allocation or payload copies on the hot path.

## 2. Core Components & API Quick-Reference

- **AF_XDP Zero-Copy Ingress (`slabflux::io::af_xdp_ingress`):**
  - `SovereignUmemProvider<Pool>` concept + `XdpFrame<T>` concept.
  - `bind_to_nic(ifname, queue_id, pool)` registers the pool's UMEM (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`) and creates an XSK socket (`rx_size = 2048`, `tx_size = 2048`).
  - `poll_rx(xdp_frame_ptr* out_frames)` peeks up to `BATCH_SIZE = 32` RX descriptors, computes virtual addresses from `desc->addr`, issues `_mm_prefetch(..., _MM_HINT_T0)`, and wraps frames in `xdp_frame_ptr` (`xdp_frame_deleter` calls `recycle_frame`).
- **`io_uring` SQPOLL Egress (`slabflux::io::baremetal_egress<EventType, Capacity>`):**
  - Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id` (with fallback to `IORING_SETUP_SQPOLL` or standard init).
  - `send(const EventType* ev)` prepares `io_uring_prep_write` of `sizeof(EventType)` and submits via `uring_shim::submit`.
- **DPDK Duplex (`slabflux::transport::dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize = 32, ReclamationPool = void>`):**
  - `poll_ingress()` acquires up to `MaxBurstSize` (`<= 64`) mbufs via `rte_eth_rx_burst`, prefetches with `rte_prefetch0`, packs `core::tagged_pointer` tokens (vectorized with `_mm512_or_si512`/`_mm512_and_si512` under `__AVX512F__`), and pushes to `ingress_conduit_`.
  - `poll_egress()` pops from `egress_conduit_`, bulk-allocates TX mbufs, attaches external slab memory via `rte_pktmbuf_attach_extbuf` with `reclamation_policy`, and transmits via `rte_eth_tx_burst`.
- **DPDK Egress (`slabflux::io::dpdk_egress<EventType, Capacity, ConduitType, PoolType>`):**
  - `poll()` pops up to 32 `EventType*` items from `tx_conduit_`, attaches external buffers using per-slot `slot_meta` (`rte_mbuf_ext_shared_info` + `slab_free_callback`), and transmits via `rte_eth_tx_burst`.

## 3. Integration & Constraints

- **Alignment & Burst Bounds:** `af_xdp_ingress`, `dpdk_duplex`, and `dpdk_egress` are `alignas(64)`. `dpdk_duplex` enforces `MaxBurstSize > 0 && MaxBurstSize <= 64` at compile time.
- **Buffer Ownership:** `dpdk_duplex` and `dpdk_egress` rely on `rte_pktmbuf_attach_extbuf` free callbacks (`reclamation_policy::execute` / `slab_free_callback`) to return slab slots to the pool once the NIC finishes TX.
- **Related Files:**
  - Headers: [`af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp), [`baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp), [`dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp), [`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
  - Foundation: [`foundation_io.md`](foundation_io.md)
