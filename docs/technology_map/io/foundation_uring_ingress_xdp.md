# Foundation: uring_ingress_xdp.hpp

**Header:** [`include/slabflux/io/uring_ingress_xdp.hpp`](../../../include/slabflux/io/uring_ingress_xdp.hpp)

## 1. Theoretical & Hardware Foundation

`uring_ingress_xdp` provides an AF_XDP (`XSK`) kernel-bypass ingress pipeline that maps NIC hardware descriptor rings directly onto a caller-owned UMEM slab:

- **Compile-Time UMEM & POD Contracts:** `SovereignXdpResource` constrains the memory pool at compile time to expose contiguous raw backing memory (`get_raw_ptr()`, `get_raw_ptr_size()`, `capacity()`). `uring_ingress_xdp` additionally enforces `core::POD<T>` via `static_assert` so NIC DMA writes can be interpreted directly as `T` without deserialization.
- **Zero-Copy Address Rematerialization:** `DATA_OFFSET` is computed at compile time (`offsetof(T, data)`, `offsetof(T, payload)`, or `0`). On ingress, `poll()` peeks up to `BATCH_SIZE` (`32`) descriptors from `rx_ring` via `xdp_shim::rx_peek` and reconstructs each frame pointer in registers as `umem_base + desc->addr - offset_const`.
- **Vectorized vs. Scalar Dispatch & Immediate Fill-Ring Refill:** After optional `validate_resonance()` filtering, `poll()` dispatches either a contiguous pointer batch (`logic_.on_vector_batch(batch, valid_count)`) or per-frame callbacks (`logic_.on_raw_frame(frame_ptr, desc->len)`). It then releases `rx_ring`, reserves and refills `fill_ring` with the consumed UMEM addresses, and issues a non-blocking `::recvmsg(..., MSG_DONTWAIT)` wakeup only if `xdp_shim::fill_needs_wakeup(&fill_ring)` is true.
- **TX Completion Recycling:** `drain_tx_completion()` peeks `comp_ring` in bursts of `BATCH_SIZE` (`32`) and returns completed UMEM addresses directly to `fill_ring`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_ingress_xdp.hpp`](../../../include/slabflux/io/uring_ingress_xdp.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <typename Pool, typename FrameT> concept SovereignXdpResource` — Validates `get_raw_ptr()`, `get_raw_ptr_size()`, and `capacity()`.
  - `enum class io_backend { io_uring_kernel, af_xdp_bypass }` — Backend selector enum (default `io_backend::af_xdp_bypass`).
  - `template <typename T, std::size_t RingEntries, typename Logic, io_backend Backend = io_backend::af_xdp_bypass> class alignas(64) uring_ingress_xdp` — Cache-line aligned AF_XDP ingress class (`BATCH_SIZE = 32`, `DATA_OFFSET`).
  - `bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept` — Registers UMEM (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`) and binds the XSK socket (`rx_size = 2048`, `tx_size = 2048`) via `xdp_shim`.
  - `poll(PoolType&) noexcept` (`SLAB_HOT`), `poll_rx(void** out_frames) noexcept`, `drain_tx_completion() noexcept` — Batch RX polling, fill-ring replenishment, and TX completion recycling.

## 3. References

1. Høiland-Jørgensen, Jesper, et al. "The eBPF/XDP Express Data Path", ACM, 2018.
2. Linux Kernel Documentation. "AF_XDP", kernel.org.
