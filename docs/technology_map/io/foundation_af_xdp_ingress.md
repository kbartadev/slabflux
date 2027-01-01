# Foundation: af_xdp_ingress.hpp

**Header:** [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)

## 1. Theoretical & Hardware Foundation
`af_xdp_ingress` implements zero-copy userspace packet ingress over Linux `AF_XDP` sockets, bypassing the kernel `sk_buff` networking stack:

- **Shared UMEM Ring Architecture**: A single pre-allocated, physically contiguous/pinned memory region (`UMEM`) is shared between the NIC DMA engine and userspace via four lock-free single-producer/single-consumer ring buffers: `fill_ring` (userspace → kernel, supplying empty frame addresses), `rx_ring` (kernel → userspace, delivering received descriptors), `tx_ring`, and `comp_ring`.
- **RAII Frame Recycling**: Wrapping each received UMEM virtual address in a `std::unique_ptr` with a custom deleter (`xdp_frame_deleter`) binds buffer lifetime to scope exit, automatically returning the UMEM offset to `fill_ring_` in O(1) without heap allocation.
- **Batch Rematerialization & L1 Prefetching**: `poll_rx` peeks up to `BATCH_SIZE` (32) descriptors from `rx_ring_`, computes virtual addresses (`base_val + desc->addr`) into a 64-byte-aligned stack array, and issues `_mm_prefetch(..., _MM_HINT_T0)` so packet payloads are staged in L1-D cache before consumption.
- **Lazy Wakeup**: `recycle_frame` checks `xdp_shim::fill_needs_wakeup(&fill_ring_)` and invokes `::recvmsg(..., MSG_DONTWAIT)` only when the kernel driver requires an explicit kick.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
- **Namespace**: `slabflux::io`
- **Verified Symbols & Invariants**:
  - `concept SovereignUmemProvider<Pool>`: Requires `get_raw_ptr()`, `get_raw_ptr_size()`, `get_raw_ptr_by_id(uint32_t)`, and `capacity()`.
  - `struct xdp_frame_deleter` & `using xdp_frame_ptr = std::unique_ptr<char, xdp_frame_deleter>`: Smart handle that invokes `parent->recycle_frame(umem_addr)` on destruction.
  - `concept XdpFrame<T>`: Enforces `std::same_as<T, xdp_frame_ptr>`.
  - `class alignas(64) af_xdp_ingress`:
    - `BATCH_SIZE = 32`.
    - `bind_to_nic(const char* ifname, uint32_t queue_id, Pool& pool) noexcept`: Registers UMEM (`fill_size = 2048`, `comp_size = 2048`, `frame_size = 4096`, `headroom = 0`) and creates the `xsk_socket` (`rx_size = 2048`, `tx_size = 2048`) via `xdp_shim`.
    - `recycle_frame(uint64_t addr) noexcept`: Reserves and submits 1 slot on `fill_ring_`, waking via `::recvmsg` if needed.
    - `poll_rx(xdp_frame_ptr* out_frames) noexcept`: Peeks up to `BATCH_SIZE` frames, rematerializes pointers, prefetches with `_MM_HINT_T0`, and releases `rx_ring_`.

## 3. References
1. **Karlsson, J., Björek, M., & Fast, P.** (2018). *AF_XDP: Fast Programmable Packet Processing*. Linux Plumbers Conference.
2. **Høiland-Jørgensen, T., et al.** (2018). *The eXpress data path: fast programmable packet processing in the operating system kernel*. CoNEXT.
3. **Intel Corporation**. *Intel Ethernet Controller E810 Datasheet*.
