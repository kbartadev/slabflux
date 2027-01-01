# Blueprint: uring_ingress_xdp.hpp

**Header:** [`include/slabflux/io/uring_ingress_xdp.hpp`](../../../include/slabflux/io/uring_ingress_xdp.hpp)

## 1. Architectural Role
`slabflux::io::uring_ingress_xdp` is an `AF_XDP` zero-copy network ingress engine (using `xdp_shim`, without `io_uring` system calls on the data path). It binds a contiguous `SovereignXdpResource` memory pool as an `AF_XDP` UMEM, polls the hardware RX ring in bursts, dispatches POD frames to a `Logic` handler, and immediately refills the `AF_XDP` Fill Ring.

## 2. Core Components & API Quick-Reference

### Concepts & Enums
- `template <typename Pool, typename FrameT> concept SovereignXdpResource`
  Requires `p.get_raw_ptr()` (`void*`), `p.get_raw_ptr_size()` (`std::size_t`), and `p.capacity()` (`std::size_t`).
- `enum class io_backend { io_uring_kernel, af_xdp_bypass };`

### `template <typename T, std::size_t RingEntries, typename Logic, io_backend Backend = io_backend::af_xdp_bypass> class alignas(64) uring_ingress_xdp`
- **Compile-time constraints:**
  - `static_assert(core::POD<T>, ...)` — `T` must satisfy `core::POD`.
  - `DATA_OFFSET`: Compile-time offset of `T::data` or `T::payload` (defaults to `0` if neither exists).
  - `static constexpr uint32_t BATCH_SIZE = 32;`
- **Lifecycle:**
  - `explicit uring_ingress_xdp(Logic& logic) noexcept`
  - `~uring_ingress_xdp() noexcept` — Deletes `xsk_` (`xdp_shim::socket_delete`) and `umem_` (`xdp_shim::umem_delete`). Non-copyable.
- **Key Methods:**
  - `template <SovereignXdpResource<T> Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`
    Creates UMEM (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`) and `xsk_socket` (`rx_size = 2048`, `tx_size = 2048`) bound to `ifname` and `queue_id`.
  - `template <typename PoolType> SLAB_HOT void poll(PoolType& /*unused*/) noexcept`
    Peeks up to `BATCH_SIZE` descriptors from `rx_ring`, rematerializes `T*` via `buffer_area_ + desc->addr - DATA_OFFSET`, optionally checks `frame->validate_resonance()`, and dispatches either via `logic_.on_vector_batch(batch, valid_count)` (if supported) or `logic_.on_raw_frame(frame_ptr, desc->len)`. Releases `rx_ring`, refills `fill_ring` with the consumed UMEM addresses, and kicks `::recvmsg(xdp_shim::socket_fd(xsk_), nullptr, MSG_DONTWAIT)` if `xdp_shim::fill_needs_wakeup(&fill_ring)`.
  - `inline uint32_t poll_rx(void** out_frames) noexcept` — Lower-level RX poll that writes `buffer_area_ + desc->addr` into `out_frames`, releases `rx_ring`, and refills `fill_ring`.
  - `inline void drain_tx_completion() noexcept` — Peeks up to `BATCH_SIZE` addresses from `comp_ring`, releases `comp_ring`, and recycles them into `fill_ring`.

## 3. Integration & Constraints
- **UMEM Layout:** `bind_to_nic` configures `frame_size = 4096` and `fill_size = comp_size = rx_size = tx_size = 2048`; the supplied `Pool` must provide a UMEM-compatible contiguous buffer via `get_raw_ptr()` / `get_raw_ptr_size()`.
- **Synchronous Dispatch:** Consumed RX descriptors are immediately returned to `fill_ring` at the end of `poll()` / `poll_rx()`, so `Logic` must not retain `T*` pointers beyond the callback.
- **Alignment:** `alignas(64)` class and `alignas(64)` stack batch arrays.
- **Header:** [`include/slabflux/io/uring_ingress_xdp.hpp`](../../../include/slabflux/io/uring_ingress_xdp.hpp)
- **Dependencies:** `slabflux/io/xdp_shim.hpp`, `slabflux/core/hot_path_alignment.hpp`, `slabflux/core.hpp`
