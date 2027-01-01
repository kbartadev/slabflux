# SlabFlux I/O: io_uring Ingress XDP ([`slabflux/io/uring_ingress_xdp.hpp`](../../../include/slabflux/io/uring_ingress_xdp.hpp))

## 1. Architectural Overview
Kernel-stack ingress (`epoll` or `io_uring` `recv`) incurs `sk_buff` allocation, protocol stack traversal, and kernel-to-user memory copies before application logic sees a packet, degrading tail latency at high packet rates. `uring_ingress_xdp` (in `namespace slabflux::io`) solves this as SlabFlux's kernel-bypass `AF_XDP` ingress pipeline with zero-allocation UMEM ring management and compile-time-verified NIC binding (`SovereignXdpResource`), suited for line-rate, zero-copy packet ingestion directly from the NIC queue.

The engine binds a pre-allocated UMEM-backed pool directly to a NIC RX queue via `bind_to_nic()`. Incoming `rx_ring` descriptors are resolved in-place to typed POD frame pointers (`T*`) via register-local pointer arithmetic (`umem_base + desc->addr - DATA_OFFSET`) without copying, dispatched in vectorized batches (`on_vector_batch`) or per-frame (`on_raw_frame`) to the downstream `Logic` handler, and immediately recycled back to `fill_ring`. Each instance is non-copyable, `alignas(64)` cache-line aligned, and operates under a single-threaded polling model per `xsk_socket` queue binding.

## 2. Data Structures, Memory Layout & Alignment

### `SovereignXdpResource` Concept
```cpp
template <typename Pool, typename FrameT>
concept SovereignXdpResource = requires(Pool& p) {
    { p.get_raw_ptr() } -> std::same_as<void*>;
    { p.get_raw_ptr_size() } -> std::convertible_to<std::size_t>;
    { p.capacity() } -> std::convertible_to<std::size_t>;
};
```
Constrains the backing memory pool passed to `bind_to_nic()` so UMEM base address, byte size, and capacity are statically verified.

### `io_backend` Enum
```cpp
enum class io_backend {
    io_uring_kernel,
    af_xdp_bypass
};
```

### `uring_ingress_xdp` Class
```cpp
template <typename T, std::size_t RingEntries, typename Logic, io_backend Backend = io_backend::af_xdp_bypass>
class alignas(64) uring_ingress_xdp
```
- **Compile-Time Constraints:** `static_assert(core::POD<T>, "XDP Ingress requires bit-perfect POD payloads.");`
- **Alignment:** `alignas(64)` on the class and on stack-local `recycled_addrs`, `batch`, and `addrs` arrays (`BATCH_SIZE = 32`).
- **Constants:**
  - `static constexpr uint32_t BATCH_SIZE = 32;` (private)
  - `static constexpr size_t DATA_OFFSET`: evaluated at compile time—returns `offsetof(T, data)` if `T::data` exists, `offsetof(T, payload)` if `T::payload` exists, or `0` otherwise.
- **Private State:**
  - `::xsk_socket* xsk_{nullptr}`
  - `::xsk_umem* umem_{nullptr}`
  - `void* buffer_area_{nullptr}`
  - `std::size_t buffer_size_{0}`
  - `::xsk_ring_prod fill_ring{}`
  - `::xsk_ring_cons comp_ring{}`
  - `::xsk_ring_cons rx_ring{}`
  - `::xsk_ring_prod tx_ring{}`
  - `Logic& logic_`

## 3. Algorithms, Concurrency & Invariants
1. **Fused Vectorized Polling (`poll`):**
   - Early-exits if `xsk_ == nullptr`.
   - Peeks up to `BATCH_SIZE` (32) descriptors from `rx_ring` via `xdp_shim::rx_peek()`. Returns immediately if `rcvd == 0`.
   - Hoists `buffer_area_` (`const char* __restrict__ umem_base`) and `DATA_OFFSET` into local registers.
   - Iterates `0..rcvd` (with `#pragma GCC unroll 32` under GCC), recording `desc->addr` into `recycled_addrs[i]` and computing `T*` at `umem_base + desc->addr - offset_const`.
   - **Resonance Fencing:** If `T` defines `validate_resonance()`, frames failing validation are skipped (`[[unlikely]]`) before dispatch.
   - **Dispatch Path:** Calls `logic_.on_vector_batch(batch, valid_count)` if `Logic` supports it; otherwise falls back to per-frame `logic_.on_raw_frame(frame_ptr, desc->len)`.
   - **Ring Release & Refill:** Releases `rcvd` RX descriptors via `xdp_shim::rx_release()`, reserves up to `rcvd` slots in `fill_ring` via `xdp_shim::fill_reserve()`, writes `recycled_addrs`, and commits via `xdp_shim::fill_submit()`.
   - **Driver Wakeup:** If `xdp_shim::fill_needs_wakeup(&fill_ring)` is non-zero, issues `::recvmsg(xdp_shim::socket_fd(xsk_), nullptr, MSG_DONTWAIT)`.
2. **Raw Frame Polling (`poll_rx`):**
   - Peeks up to `BATCH_SIZE` RX descriptors and writes `static_cast<char*>(buffer_area_) + desc->addr` directly into `out_frames[i]` (without `DATA_OFFSET` adjustment), then releases RX and refills `fill_ring` with optional `recvmsg` wakeup.
3. **TX Completion Recycling (`drain_tx_completion`):**
   - Peeks up to `BATCH_SIZE` addresses from `comp_ring` via `xdp_shim::rx_peek(&comp_ring, ...)` and `xdp_shim::comp_addr()`, releases `comp_ring`, and returns completed UMEM addresses to `fill_ring`.
4. **NIC Binding (`bind_to_nic`):**
   - Configures `xdp_shim::umem_params` (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`, `flags = 0`) and `xdp_shim::socket_params` (`rx_size = 2048`, `tx_size = 2048`, `xdp_flags = 0`, `bind_flags = 0`). Returns `false` if `umem_create` or `socket_create` fails.

## 4. Public API & Signatures
- `explicit uring_ingress_xdp(Logic& logic) noexcept`
- `~uring_ingress_xdp() noexcept` (deletes `xsk_` and `umem_` if non-null)
- `uring_ingress_xdp(const uring_ingress_xdp&) = delete`
- `uring_ingress_xdp& operator=(const uring_ingress_xdp&) = delete`
- `static constexpr size_t DATA_OFFSET`
- `template<typename PoolType> SLAB_HOT void poll(PoolType&) noexcept`
- `template <SovereignXdpResource<T> Pool> [[nodiscard]] bool bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`
- `inline uint32_t poll_rx(void** out_frames) noexcept`
- `inline void drain_tx_completion() noexcept`

## 5. Internal Dependencies
- [`slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
