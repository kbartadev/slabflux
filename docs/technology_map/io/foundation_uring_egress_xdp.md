# Foundation: uring_egress_xdp.hpp

**Header:** [`include/slabflux/io/uring_egress_xdp.hpp`](../../../include/slabflux/io/uring_egress_xdp.hpp)

## 1. Theoretical & Hardware Foundation

`uring_egress_xdp` implements a zero-copy AF_XDP (`XSK`) network egress engine that bridges a core-local SPSC interconnect conduit directly to NIC transmit descriptor rings:

- **AF_XDP UMEM Zero-Copy DMA:** Packets reside in a pre-allocated, page-locked UMEM region. Instead of copying payloads across the kernel-user boundary, the egress path computes the 64-bit UMEM byte offset (`data_ptr - cached_umem_base_`) and writes it directly into `::xdp_desc` entries on the TX ring (`tx_ring_`).
- **Power-of-2 Ring Geometry & Cache-Line Isolation:** `RingEntries` (default `256`) is statically enforced to be a power of 2. The class itself and its hot tracking counter (`inflight_count_`) are `alignas(64)` to keep core-local state isolated on a single L1D cache line and prevent false sharing.
- **Batch Amortization & Backpressure:** Each `poll_egress()` call first reclaims completed TX descriptors from `comp_ring_` in bursts of up to `MAX_BURST_SIZE` (`32`), returning UMEM buffers to `mem_pool_` via `release_batch` (when supported) or scalar `release`. When `inflight_count_ >= RingEntries`, it yields the pipeline with `_mm_pause()` on x86-64. Otherwise, it pops a burst from `interconnect_conduit_`, reserves TX slots in bulk, and reverts unreserved items via `revert_batch` if the driver ring has fewer available slots than popped.
- **Hardware Ring Invariant & Amortized Doorbell:** Any null or validation-failed slot among the reserved TX descriptors is still populated with `tx_desc->len = 0` to maintain ring index consistency before a single `xdp_shim::fill_submit()` fence. Kernel wakeup (`xdp_shim::socket_kick(xsk_)`) is issued only when `xdp_shim::fill_needs_wakeup(&tx_ring_)` indicates the driver requires a doorbell.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_egress_xdp.hpp`](../../../include/slabflux/io/uring_egress_xdp.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <typename TargetConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_egress_xdp` — Non-copyable zero-copy AF_XDP egress engine (`static_assert((RingEntries & (RingEntries - 1)) == 0)`).
  - `MAX_BURST_SIZE = 32` — Maximum descriptor burst processed per completion/transmission pass.
  - `inflight_count_` (`alignas(64) std::size_t`) and `cached_umem_base_` (`char*`) — Core-local tracking state initialized from `mem_pool_.get_ptr(0)`.
  - `poll_egress() noexcept` — Reclaims `comp_ring_` entries via `xdp_shim::rx_peek` / `comp_addr` / `rx_release`, pops batches from `interconnect_conduit_.pop_batch`, reserves TX descriptors via `xdp_shim::fill_reserve`, resolves payload pointers/lengths (supporting `extract_and_decouple`, `extract_via_subsumption`, `validate_chrysalis`, raw pointers, `.get_address()`, `data`/`payload_length`, and `payload`/`length`), submits via `xdp_shim::fill_submit`, and kicks the socket only when `xdp_shim::fill_needs_wakeup(&tx_ring_)` holds.

## 3. References

1. Høiland-Jørgensen, Jesper, et al. "The eBPF/XDP Express Data Path", ACM, 2018.
