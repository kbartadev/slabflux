# Blueprint: hardware_aux (Kernel-Bypass & Hardware I/O)

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

> **Note:** No standalone `hardware_aux.hpp` header exists; this blueprint consolidates the hardware-facing kernel-bypass ingress/egress primitives across the four headers above.

## 1. Architectural Role

These modules bridge NIC/storage hardware descriptor rings and SlabFlux's pre-allocated memory pools without intermediate kernel copies or per-packet allocations on the hot path, spanning AF_XDP (`af_xdp_ingress`), `io_uring` SQPOLL (`baremetal_egress`), and DPDK PMD burst/extbuf rings (`dpdk_duplex`, `dpdk_egress`).

## 2. Core Components & API Quick-Reference

- **AF_XDP Ingress (`slabflux::io::af_xdp_ingress`):**
  - Concepts: `SovereignUmemProvider<Pool>` (requires `get_raw_ptr()`, `get_raw_ptr_size()`, `get_raw_ptr_by_id(uint32_t)`, `capacity()`) and `XdpFrame<T>`.
  - Handle: `xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>` (RAII recycling to the NIC Fill Ring).
  - Class `alignas(64) af_xdp_ingress` (`BATCH_SIZE = 32`, non-copyable):
    - `template <SovereignUmemProvider Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`
    - `SLAB_FORCE_INLINE void recycle_frame(uint64_t addr) noexcept`
    - `SLAB_FORCE_INLINE uint32_t poll_rx(xdp_frame_ptr* out_frames) noexcept`
- **`io_uring` Baremetal Egress (`slabflux::io::baremetal_egress`):**
  - `template<typename EventType, size_t Capacity> class baremetal_egress`
  - Constructor `baremetal_egress(int socket_fd, int sq_core_id)`: initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (falling back to `IORING_SETUP_SQPOLL`, then standard init).
  - `inline void send(const EventType* ev) noexcept`: prepares `io_uring_prep_write` and submits via `uring_shim::submit`.
- **DPDK Duplex (`slabflux::transport::dpdk_duplex`):**
  - Concept `HardwareBurstSource<FrameT>`; helper `reclamation_policy<PoolType, T>::execute(void* addr, void* opaque)`.
  - `template <typename InboundConduit, typename OutboundConduit, std::size_t MaxBurstSize = 32, typename ReclamationPool = void> class alignas(64) dpdk_duplex` (requires `core::Conduit` on both conduits; `MaxBurstSize` in `(0, 64]`, non-copyable).
  - `SLAB_HOT void poll_ingress() noexcept`: `rte_eth_rx_burst`, `rte_prefetch0`, packs `rte_mbuf*` into `core::tagged_pointer` (vectorized under `__AVX512F__`), pushes batch to `ingress_conduit_`.
  - `SLAB_HOT void poll_egress() noexcept`: pops batch from `egress_conduit_`, bulk-allocates `rte_mbuf`, attaches external slab buffers via `rte_pktmbuf_attach_extbuf`, and transmits via `rte_eth_tx_burst`.
- **DPDK Egress (`slabflux::io::dpdk_egress`):**
  - `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`
  - Per-slot `slot_meta` array of size `Capacity` holding `rte_mbuf_ext_shared_info` and `slab_free_callback`.
  - `SLAB_HOT void poll() noexcept`: pops up to 32 `EventType*` items, attaches external buffers, and calls `rte_eth_tx_burst`.

## 3. Integration & Constraints

- **Caller-Managed Buffers:** `af_xdp_ingress::poll_rx` expects `out_frames` to hold at least `BATCH_SIZE` (`32`) `xdp_frame_ptr` slots; `dpdk_egress::poll` indexes `slot_meta_` by `mem_pool_.get_index(raw_packet) % Capacity`.
- **Single-Queue / Non-Copyable:** All four components are designed for single-core queue ownership; `af_xdp_ingress` and `dpdk_duplex` explicitly delete copy operations.
- **Related Files:**
  - Headers: [`af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp), [`baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp), [`dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp), [`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
  - Foundation: [`foundation_hardware_aux.md`](foundation_hardware_aux.md)
