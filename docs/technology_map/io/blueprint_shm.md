# Blueprint: shm.hpp

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Architectural Role
This group provides kernel-bypass and bare-metal NIC/async-I/O ingress and egress adapters for SlabFlux:
- **`af_xdp_ingress`** (`slabflux::io`): Zero-copy Linux `AF_XDP` ingress that maps a sovereign memory pool directly as XDP UMEM and wraps received descriptors in RAII `xdp_frame_ptr` handles.
- **`baremetal_egress`** (`slabflux::io`): Non-blocking Linux `io_uring` egress using `IORING_SETUP_SQPOLL` (with optional `IORING_SETUP_SQ_AFF` core pinning) to submit writes without per-packet syscalls.
- **`dpdk_duplex`** (`slabflux::transport`): Bidirectional DPDK poll-mode driver (PMD) adapter bridging `rte_eth_rx_burst` / `rte_eth_tx_burst` with `core::Conduit` queues and zero-copy external mbuf attachment.
- **`dpdk_egress`** (`slabflux::io`): Unidirectional zero-copy DPDK egress with per-slot `rte_mbuf_ext_shared_info` metadata and slab pool reclamation callbacks.

## 2. Core Components & API Quick-Reference

### `af_xdp_ingress.hpp` (`slabflux::io`)
- **Concepts**:
  - `SovereignUmemProvider<Pool>`: requires `get_raw_ptr() -> void*`, `get_raw_ptr_size() -> convertible_to<std::size_t>`, `get_raw_ptr_by_id(uint32_t) -> typename Pool::value_type*`, and `capacity() -> convertible_to<std::size_t>`.
  - `XdpFrame<T>`: `std::same_as<T, xdp_frame_ptr>`.
- **Handles**: `xdp_frame_deleter` (calls `parent->recycle_frame(umem_addr)` on destruction) and `using xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>`.
- **Class `alignas(64) af_xdp_ingress`** (non-copyable, `BATCH_SIZE = 32`):
  - `template <SovereignUmemProvider Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`: creates UMEM (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`) and XSK socket (`rx_size = 2048`, `tx_size = 2048`).
  - `SLAB_FORCE_INLINE void recycle_frame(uint64_t addr) noexcept`: reserves 1 fill-ring slot, writes `addr`, submits, and wakes via `recvmsg(..., MSG_DONTWAIT)` if `fill_needs_wakeup`.
  - `SLAB_FORCE_INLINE uint32_t poll_rx(xdp_frame_ptr* out_frames) noexcept`: peeks up to `BATCH_SIZE` RX descriptors, computes virtual addresses from `buffer_area_ + desc->addr`, prefetches (`_MM_HINT_T0`), populates `out_frames`, and releases RX ring.

### `baremetal_egress.hpp` (`slabflux::io`)
- **Class `baremetal_egress<EventType, Capacity>`**:
  - `baremetal_egress(int socket_fd, int sq_core_id)`: initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id`, falling back to `IORING_SETUP_SQPOLL` and then default `io_uring_queue_init`, throwing `std::system_error` on failure.
  - `~baremetal_egress()`: calls `io_uring_queue_exit(&ring_)` if initialized.
  - `inline void send(const EventType* ev) noexcept`: acquires an SQE via `uring_shim::get_sqe(&ring_)`, prepares `io_uring_prep_write(sqe, fd_, ev, sizeof(EventType), 0)`, and calls `uring_shim::submit(&ring_)`.

### `dpdk_duplex.hpp` (`slabflux::transport`)
- **Concepts & Helpers**:
  - `HardwareBurstSource<FrameT>`: requires `rte_eth_rx_burst(p, q, batch, max)` returning `convertible_to<uint16_t>`.
  - `reclamation_policy<PoolType, T>`: static `execute(void* addr, void* opaque)` calling `pool->release(static_cast<T*>(addr))`.
- **Class `alignas(64) dpdk_duplex<InboundConduit, OutboundConduit, MaxBurstSize = 32, ReclamationPool = void>`** (requires `core::Conduit` on both conduits; `0 < MaxBurstSize <= 64`; non-copyable):
  - `explicit dpdk_duplex(uint16_t port, uint16_t queue, rte_mempool* mbuf_pool, InboundConduit& in_conduit, OutboundConduit& out_conduit, std::atomic<bool>& running, ReclamationPool* pool = nullptr) noexcept`
  - `SLAB_HOT void poll_ingress() noexcept`: calls `rte_eth_rx_burst`, prefetches `rte_pktmbuf_mtod`, packs `core::tagged_pointer` (AVX-512 vectorized when `__AVX512F__` is defined and `value_type` is `core::tagged_pointer`), pushes to `ingress_conduit_`, and frees any unpushed mbufs.
  - `SLAB_HOT void poll_egress() noexcept`: pops up to `MaxBurstSize` from `egress_conduit_`, bulk-allocates `rte_mbuf*` (calling `revert_batch` on allocation failure), attaches `raw_packet->data` via `rte_pktmbuf_attach_extbuf` with `shinfo_`, calls `rte_eth_tx_burst`, and frees unsent mbufs.

### `dpdk_egress.hpp` (`slabflux::io`)
- **Class `alignas(64) dpdk_egress<EventType, Capacity, ConduitType, PoolType>`**:
  - `explicit dpdk_egress(ConduitType& tx_conduit, PoolType& pool, rte_mempool* mbuf_pool, uint16_t port, uint16_t queue) noexcept`: pre-allocates `Capacity` `slot_meta` entries with `slab_free_callback`.
  - `SLAB_HOT void poll() noexcept`: pops up to `32` `EventType*` pointers from `tx_conduit_`, bulk-allocates `rte_mbuf*` (reverting if supported on failure), looks up `slot_meta_[mem_pool_.get_index(raw_packet) % Capacity]`, increments its refcount, attaches the slot via `rte_pktmbuf_attach_extbuf`, and transmits via `rte_eth_tx_burst` (freeing unsent mbufs).

## 3. Integration & Constraints
- **Cache-Line Alignment**: `af_xdp_ingress`, `dpdk_duplex`, and `dpdk_egress` are `alignas(64)` to prevent false sharing across cores.
- **Burst Limits**: `dpdk_duplex` enforces `MaxBurstSize > 0 && MaxBurstSize <= 64` at compile time; `af_xdp_ingress` and `dpdk_egress` use fixed batch sizes of `32`.
- **Pool Reclamation**: `dpdk_egress` requires `PoolType::get_index(EventType*)` and `PoolType::release(EventType*)`, with `Capacity` matching the pool capacity so `pool_idx % Capacity` maps uniquely to in-flight slots.
- **Headers**:
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
  - [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
  - [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
