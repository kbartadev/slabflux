# Blueprint: af_xdp_ingress.hpp

**Header:** [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)

## 1. Architectural Role

`af_xdp_ingress` provides kernel-bypass packet reception on Linux via `AF_XDP` (`xdp_shim.hpp`). It registers a caller-owned memory pool directly as an XDP UMEM region, polls incoming descriptors in batches from the NIC RX ring, materializes virtual addresses with L1-D prefetching, and recycles frames back to the hardware Fill Ring automatically via RAII (`std::unique_ptr` custom deleter).

## 2. Core Components & API Quick-Reference

### Concepts (`slabflux::io`)
- `template <typename Pool> concept SovereignUmemProvider`: Requires `p.get_raw_ptr() -> void*`, `p.get_raw_ptr_size() -> std::size_t`, `p.get_raw_ptr_by_id(uint32_t{}) -> typename Pool::value_type*`, and `p.capacity() -> std::size_t`.
- `template <typename T> concept XdpFrame`: Satisfied when `T` is `xdp_frame_ptr`.

### RAII Frame Handle (`slabflux::io`)
- `struct xdp_frame_deleter { af_xdp_ingress* parent{ nullptr }; uint64_t umem_addr{ 0 }; inline void operator()(char*) noexcept; }`: Calls `parent->recycle_frame(umem_addr)` when `parent` is non-null.
- `using xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>`

### `class alignas(64) af_xdp_ingress` (`slabflux::io`)
- `static constexpr uint32_t BATCH_SIZE = 32`
- Non-copyable; destructor tears down `xsk_` (`xdp_shim::socket_delete`) and `umem_` (`xdp_shim::umem_delete`).
- `template <SovereignUmemProvider Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`:
  - Creates UMEM over `pool.get_raw_ptr()` / `pool.get_raw_ptr_size()` with `fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`, `flags = 0`.
  - Creates XSK socket on `ifname`, `queue_id` with `rx_size = 2048`, `tx_size = 2048`, `xdp_flags = 0`, `bind_flags = 0`.
- `SLAB_FORCE_INLINE void recycle_frame(uint64_t addr) noexcept`: Reserves 1 slot in `fill_ring_`, writes `addr`, submits, and triggers `::recvmsg(..., MSG_DONTWAIT)` if `xdp_shim::fill_needs_wakeup(&fill_ring_)`.
- `SLAB_FORCE_INLINE uint32_t poll_rx(xdp_frame_ptr* out_frames) noexcept`:
  - Peeks up to `BATCH_SIZE` (32) descriptors from `rx_ring_`.
  - Computes `reinterpret_cast<char*>(base_val + desc->addr)`, wraps each in `xdp_frame_ptr`, issues `_mm_prefetch(resolved_ptrs[i], _MM_HINT_T0)`, and releases `rx_ring_`.

## 3. Integration & Constraints

- **Buffer Lifetime**: The `Pool` passed to `bind_to_nic()` must remain valid and pinned for the entire lifetime of `af_xdp_ingress` and all outstanding `xdp_frame_ptr` handles.
- **Output Array Capacity**: Callers of `poll_rx(out_frames)` must provide an array of at least `BATCH_SIZE` (32) `xdp_frame_ptr` elements.
- **Single-Consumer Threading**: `poll_rx` and `recycle_frame` manipulate `rx_ring_` and `fill_ring_` without locks; keep RX polling and frame recycling on the owning thread or synchronize externally.
- **Header**: [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- **Sibling Docs**: [foundation_af_xdp_ingress.md](foundation_af_xdp_ingress.md), [af_xdp_ingress.md](af_xdp_ingress.md), [xdp_shim.md](xdp_shim.md)
