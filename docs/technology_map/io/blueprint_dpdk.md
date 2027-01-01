# Blueprint: dpdk.hpp

## 1. Architectural Role

This subsystem documents the kernel-bypass network I/O engines used at the ingress and egress edges of SlabFlux:

- **DPDK Duplex (`dpdk_duplex.hpp`)**: Bidirectional DPDK Poll Mode Driver (PMD) engine that bridges NIC RX/TX bursts to `core::Conduit` instances with AVX-512 tagged-pointer packing and zero-copy external-buffer attachment.
- **DPDK Egress (`dpdk_egress.hpp`)**: Dedicated zero-copy DPDK TX engine that attaches Slab pool slots to `rte_mbuf` descriptors using per-slot `rte_mbuf_ext_shared_info` reference tracking.
- **AF_XDP Ingress (`af_xdp_ingress.hpp`)**: Linux `AF_XDP` UMEM-backed RX poller with RAII frame recycling back to the NIC Fill Ring.
- **Baremetal Egress (`baremetal_egress.hpp`)**: `io_uring` `SQPOLL` socket transmission engine for non-DPDK environments.

## 2. Core Components & API Quick-Reference

### `dpdk_duplex.hpp` (`slabflux::transport`)
- `template <typename FrameT> concept HardwareBurstSource`: Validates `rte_eth_rx_burst(p, q, batch, max)`.
- `template <typename PoolType, typename T> struct reclamation_policy`: Static `execute(void* addr, void* opaque)` callback calling `pool->release(static_cast<T*>(addr))`.
- `template <typename InboundConduit, typename OutboundConduit, std::size_t MaxBurstSize = 32, typename ReclamationPool = void> class alignas(64) dpdk_duplex`:
  - Requires `core::Conduit` on both conduits; `0 < MaxBurstSize <= 64`.
  - `poll_ingress()`: Calls `rte_eth_rx_burst`, `rte_prefetch0`, packs `transport::raw_tcp_frame::ID` + `rte_mbuf*` into `InboundConduit::value_type` (with AVX-512F vectorized path for `core::tagged_pointer`), and pushes via `ingress_conduit_.push_batch(...)`, freeing any unpushed mbufs.
  - `poll_egress()`: Pops from `egress_conduit_`, bulk-allocates `rte_mbuf`s (`rte_pktmbuf_alloc_bulk`, reverting batch on failure), attaches `raw_tcp_frame->data` via `rte_pktmbuf_attach_extbuf(..., &shinfo_)`, and transmits via `rte_eth_tx_burst`, freeing unsent mbufs.

### `dpdk_egress.hpp` (`slabflux::io`)
- `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`:
  - Pre-allocates `Capacity` `slot_meta` entries with per-slot `rte_mbuf_ext_shared_info` and `slab_free_callback`.
  - `poll()`: Pops up to 32 `EventType*` from `tx_conduit_`, attaches each slot via `rte_pktmbuf_attach_extbuf`, and transmits via `rte_eth_tx_burst`.

### `af_xdp_ingress.hpp` (`slabflux::io`)
- `SovereignUmemProvider<Pool>` and `XdpFrame<T>` concepts; `xdp_frame_ptr` RAII handle.
- `af_xdp_ingress::bind_to_nic(...)`, `recycle_frame(uint64_t addr)`, `poll_rx(xdp_frame_ptr* out_frames)` (`BATCH_SIZE = 32`).

### `baremetal_egress.hpp` (`slabflux::io`)
- `baremetal_egress<EventType, Capacity>(int socket_fd, int sq_core_id)`: Configures `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (with fallbacks) and provides non-blocking `send(const EventType* ev)`.

## 3. Integration & Constraints

- **DPDK Prerequisites**: `dpdk_duplex` and `dpdk_egress` require an initialized DPDK EAL environment, a valid `rte_mempool*`, and configured `port_id` / `queue_id`.
- **Zero-Copy Lifetime**: When attaching external buffers (`rte_pktmbuf_attach_extbuf`), the underlying Slab/Pool memory must remain valid until DPDK invokes the `free_cb` callback upon NIC TX completion.
- **Headers**:
  - [`af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
- **Sibling Docs**: [foundation_dpdk.md](foundation_dpdk.md), [dpdk.md](dpdk.md), [blueprint_dpdk_egress.md](blueprint_dpdk_egress.md), [blueprint_dpdk_ingress.md](blueprint_dpdk_ingress.md), [blueprint_af_xdp_ingress.md](blueprint_af_xdp_ingress.md), [blueprint_baremetal_egress.md](blueprint_baremetal_egress.md)
