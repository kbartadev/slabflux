# Blueprint: uring_stream.hpp

**Headers:**
- [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- [`include/slabflux/io/dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp)
- [`include/slabflux/io/dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)

## 1. Architectural Role
This blueprint covers four distinct zero-copy I/O transport modules across `AF_XDP`, `io_uring`, and `DPDK` (there is no `uring_stream.hpp` header in `include/slabflux/io/`):
- `slabflux::io::af_xdp_ingress` (`af_xdp_ingress.hpp`): Zero-copy `AF_XDP` ingress that binds a `SovereignUmemProvider` pool to a NIC queue and returns RAII `xdp_frame_ptr` (`std::unique_ptr<char, xdp_frame_deleter>`) handles that automatically recycle frames back to the Fill Ring on destruction.
- `slabflux::io::baremetal_egress` (`baremetal_egress.hpp`): `io_uring` (`IORING_SETUP_SQPOLL`) egress writer submitting `io_uring_prep_write` directly from pinned `EventType*` memory.
- `slabflux::transport::dpdk_duplex` (`dpdk_duplex.hpp`): Full-duplex DPDK poll-mode engine bridging `rte_eth_rx_burst` / `rte_eth_tx_burst` with `core::Conduit` queues and zero-copy `rte_pktmbuf_attach_extbuf`.
- `slabflux::io::dpdk_egress` (`dpdk_egress.hpp`): Dedicated zero-copy DPDK egress engine with per-slot `slot_meta` (`rte_mbuf_ext_shared_info`) reference tracking and `PoolType::release` reclamation callbacks.

## 2. Core Components & API Quick-Reference

### `af_xdp_ingress.hpp` (`namespace slabflux::io`)
- **Concepts & Types:**
  - `SovereignUmemProvider<Pool>`: Requires `get_raw_ptr()`, `get_raw_ptr_size()`, `get_raw_ptr_by_id(uint32_t)`, `capacity()`.
  - `xdp_frame_deleter` & `using xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>`: Calls `parent->recycle_frame(umem_addr)` on destruction.
  - `XdpFrame<T>`: `std::same_as<T, xdp_frame_ptr>`.
- **`class alignas(64) af_xdp_ingress`:**
  - `template <SovereignUmemProvider Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept` — Creates UMEM (`fill_size=2048`, `comp_size=2048`, `frame_size=4096`) and `xsk_socket` (`rx_size=2048`, `tx_size=2048`).
  - `SLAB_FORCE_INLINE void recycle_frame(uint64_t addr) noexcept` — Reserves 1 slot in `fill_ring_`, submits, and kicks `::recvmsg(..., MSG_DONTWAIT)` if `fill_needs_wakeup`.
  - `SLAB_FORCE_INLINE uint32_t poll_rx(xdp_frame_ptr* out_frames) noexcept` — Peeks up to `BATCH_SIZE` (32) descriptors, wraps each UMEM pointer in `xdp_frame_ptr`, prefetches `_MM_HINT_T0`, and releases `rx_ring_`.

### `baremetal_egress.hpp` (`namespace slabflux::io`)
- **`template<typename EventType, size_t Capacity> class baremetal_egress`:**
  - `baremetal_egress(int socket_fd, int sq_core_id)` — Initializes `io_uring` with `Capacity` entries, attempting `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` on `sq_core_id`, falling back to `IORING_SETUP_SQPOLL`, then standard `io_uring_queue_init`.
  - `inline void send(const EventType* ev) noexcept` — Calls `uring_shim::get_sqe`, `io_uring_prep_write(sqe, fd_, ev, sizeof(EventType), 0)`, and `uring_shim::submit`.

### `dpdk_duplex.hpp` (`namespace slabflux::transport`)
- **Concepts & Helpers:**
  - `HardwareBurstSource<FrameT>`: Requires `rte_eth_rx_burst(p, q, batch, max)`.
  - `template <typename PoolType, typename T> struct reclamation_policy` — Static `execute(void* addr, void* opaque)` calling `pool->release(static_cast<T*>(addr))`.
- **`template <typename InboundConduit, typename OutboundConduit, std::size_t MaxBurstSize = 32, typename ReclamationPool = void> class alignas(64) dpdk_duplex`:**
  - Requires `core::Conduit` on both conduits; `static_assert(MaxBurstSize > 0 && MaxBurstSize <= 64)`.
  - `explicit dpdk_duplex(uint16_t port, uint16_t queue, rte_mempool* mbuf_pool, InboundConduit& in_conduit, OutboundConduit& out_conduit, std::atomic<bool>& running, ReclamationPool* pool = nullptr) noexcept`
  - `SLAB_HOT void poll_ingress() noexcept` — Calls `rte_eth_rx_burst`, prefetches `rte_pktmbuf_mtod`, packs `core::tagged_pointer` (with `__AVX512F__` 8-wide path when `InboundConduit::value_type` is `core::tagged_pointer`), and pushes to `ingress_conduit_`; frees overflow mbufs via `rte_pktmbuf_free`.
  - `SLAB_HOT void poll_egress() noexcept` — Pops from `egress_conduit_`, allocates bulk mbufs (`rte_pktmbuf_alloc_bulk`, reverting batch on failure), attaches `raw_tcp_frame->data` via `rte_pktmbuf_attach_extbuf(..., &shinfo_)`, and transmits via `rte_eth_tx_burst`.

### `dpdk_egress.hpp` (`namespace slabflux::io`)
- **`template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) dpdk_egress`:**
  - `explicit dpdk_egress(ConduitType& tx_conduit, PoolType& pool, rte_mempool* mbuf_pool, uint16_t port, uint16_t queue) noexcept` — Pre-allocates `Capacity` `slot_meta` entries with `slab_free_callback` returning `EventType*` to `PoolType::release`.
  - `SLAB_HOT void poll() noexcept` — Pops up to 32 `EventType*` pointers from `tx_conduit_`, allocates bulk mbufs (reverting via `tx_conduit_.revert_batch` if supported), looks up `slot_meta_[mem_pool_.get_index(raw_packet) % Capacity]`, increments extbuf refcnt, attaches via `rte_pktmbuf_attach_extbuf`, sets `data_off`/`data_len`/`pkt_len`, and transmits via `rte_eth_tx_burst`.

## 3. Integration & Constraints
- **Memory & Lifetime:**
  - `af_xdp_ingress`: `xdp_frame_ptr` must not outlive the `af_xdp_ingress` instance.
  - `baremetal_egress`: Caller must keep `*ev` valid until the kernel completes the async write, as `send()` does not await CQEs.
  - `dpdk_duplex` / `dpdk_egress`: External slab buffers attached via `rte_pktmbuf_attach_extbuf` rely on DPDK `free_cb` to return ownership to `PoolType` once NIC TX completes.
- **Headers:** [`af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp), [`baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp), [`dpdk_duplex.hpp`](../../../include/slabflux/io/dpdk_duplex.hpp), [`dpdk_egress.hpp`](../../../include/slabflux/io/dpdk_egress.hpp)
