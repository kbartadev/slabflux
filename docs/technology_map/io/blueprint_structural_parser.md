# Blueprint: structural_parser.hpp

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Architectural Role
Consolidated reference for SlabFlux's four zero-copy and kernel-bypass I/O transport endpoints: `AF_XDP` ingress (`slabflux::io::af_xdp_ingress`), `io_uring` write egress (`slabflux::io::baremetal_egress`), DPDK bidirectional duplex (`slabflux::transport::dpdk_duplex`), and DPDK external-buffer egress (`slabflux::io::dpdk_egress`).

## 2. Core Components & API Quick-Reference
### AF_XDP Ingress (`af_xdp_ingress.hpp`, `slabflux::io`)
- **`xdp_frame_deleter` & `using xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>;`** — RAII handle whose deleter calls `parent->recycle_frame(umem_addr)` to return frames to the NIC Fill Ring.
- **Concepts:** `SovereignUmemProvider<Pool>` (`get_raw_ptr()`, `get_raw_ptr_size()`, `get_raw_ptr_by_id(uint32_t)`, `capacity()`) and `XdpFrame<T>` (`std::same_as<T, xdp_frame_ptr>`).
- **`class alignas(64) af_xdp_ingress`** (`BATCH_SIZE = 32`, non-copyable):
  - `template <SovereignUmemProvider Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept` — Registers UMEM (`fill_size=2048, comp_size=2048, frame_size=4096, headroom=0`) and creates an XSK socket (`rx_size=2048, tx_size=2048`).
  - `SLAB_FORCE_INLINE void recycle_frame(uint64_t addr) noexcept` — Reserves and submits 1 Fill Ring slot; kicks via `::recvmsg` if `fill_needs_wakeup`.
  - `SLAB_FORCE_INLINE uint32_t poll_rx(xdp_frame_ptr* out_frames) noexcept` — Peeks up to 32 RX descriptors, rematerializes pointers from `buffer_area_ + desc->addr`, prefetches (`_MM_HINT_T0`), and releases the RX ring.

### Baremetal `io_uring` Egress (`baremetal_egress.hpp`, `slabflux::io`)
- **`template<typename EventType, size_t Capacity> class baremetal_egress`**
  - `baremetal_egress(int socket_fd, int sq_core_id)` — Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id`, falling back to `IORING_SETUP_SQPOLL` then `io_uring_queue_init` (throws `std::system_error` on total failure).
  - `inline void send(const EventType* ev) noexcept` — Acquires an SQE, calls `io_uring_prep_write(sqe, fd_, ev, sizeof(EventType), 0)`, and submits via `uring_shim::submit`.

### DPDK Duplex (`dpdk_duplex.hpp`, `slabflux::transport`)
- **Concept & Policy:** `HardwareBurstSource<FrameT>` (`rte_eth_rx_burst`) and `reclamation_policy<PoolType, T>::execute(void* addr, void* opaque)` (calls `pool->release`).
- **`template <typename InboundConduit, typename OutboundConduit, std::size_t MaxBurstSize = 32, typename ReclamationPool = void> class alignas(64) dpdk_duplex`**
  - Requires `core::Conduit` for both conduits and `0 < MaxBurstSize <= 64`.
  - `SLAB_HOT void poll_ingress() noexcept` — Calls `rte_eth_rx_burst`, `rte_prefetch0`, packs `core::tagged_pointer` (vectorized with AVX-512 when `__AVX512F__` is defined), pushes to `ingress_conduit_`, and frees overflow mbufs.
  - `SLAB_HOT void poll_egress() noexcept` — Pops from `egress_conduit_`, bulk-allocates `rte_mbuf`s (reverting batch on failure), attaches slab payloads via `rte_pktmbuf_attach_extbuf` with `shinfo_`, and transmits via `rte_eth_tx_burst`.

### DPDK Zero-Copy Egress (`dpdk_egress.hpp`, `slabflux::io`)
- **`template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`**
  - Pre-allocates `slot_meta_[Capacity]` holding per-slot `rte_mbuf_ext_shared_info` and `PoolType*` for `slab_free_callback`.
  - `SLAB_HOT void poll() noexcept` — Pops up to 32 `EventType*` from `tx_conduit_`, bulk-allocates `rte_mbuf* tx_pkts[32]` (reverting via `revert_batch` if available on failure), attaches slab slots with `rte_pktmbuf_attach_extbuf` (supporting `data`/`payload_length` members if present), and sends via `rte_eth_tx_burst`.

## 3. Integration & Constraints
- **Alignment & Ownership:** `af_xdp_ingress`, `dpdk_duplex`, and `dpdk_egress` are `alignas(64)`. UMEM/slab memory must remain pinned and valid for the lifetime of in-flight hardware descriptors.
- **Core Dependencies:** [`include/slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp), [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp), [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
