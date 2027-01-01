# Blueprint: uring_egress_xdp.hpp

**Header:** [`include/slabflux/io/uring_egress_xdp.hpp`](../../../include/slabflux/io/uring_egress_xdp.hpp)

## 1. Architectural Role
`slabflux::io::uring_egress_xdp` is a zero-copy `AF_XDP` network egress boundary engine (implemented via `xdp_shim`, without `io_uring`). It bridges a core-local SPSC interconnect conduit and a page-locked UMEM `PoolType` directly to an `AF_XDP` socket's TX and completion descriptor rings, amortizing hardware doorbell kicks across bursts.

## 2. Core Components & API Quick-Reference

### `template <typename TargetConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_egress_xdp`
- **Compile-time constraint:** `static_assert((RingEntries & (RingEntries - 1)) == 0, ...)` — `RingEntries` must be a power of 2.
- **Internal burst bound:** `static constexpr std::size_t MAX_BURST_SIZE = 32`.
- **Constructor:**
  ```cpp
  explicit uring_egress_xdp(
      ::xsk_socket* xsk,
      ::xsk_ring_prod tx,
      ::xsk_ring_cons comp,
      TargetConduit& conduit,
      PoolType& pool,
      std::atomic<bool>& running
  ) noexcept;
  ```
  Non-copyable (`uring_egress_xdp(const uring_egress_xdp&) = delete`, `operator= = delete`). Caches `cached_umem_base_ = reinterpret_cast<char*>(mem_pool_.get_ptr(0))`.
- **Key Method:**
  - `inline void poll_egress() noexcept` — Single-pass egress poll loop:
    1. **TX completion reclamation:** If `inflight_count_ > 0`, peeks up to `MAX_BURST_SIZE` entries from `comp_ring_` via `xdp_shim::rx_peek`, converts UMEM offsets back to pointers using `cached_umem_base_`, releases them via `mem_pool_.release_batch(...)` (or `mem_pool_.release(...)` fallback), and advances `comp_ring_` via `xdp_shim::rx_release`.
    2. **Ring capacity check:** If `inflight_count_ >= RingEntries`, executes `_mm_pause()` (on x86_64) and returns.
    3. **Conduit pop:** Pops up to `min(RingEntries - inflight_count_, MAX_BURST_SIZE)` items via `interconnect_conduit_.pop_batch(...)`.
    4. **TX reservation:** Reserves slots via `xdp_shim::fill_reserve(&tx_ring_, count, &tx_idx)`. Reverts excess/unreserved items via `interconnect_conduit_.revert_batch(...)`.
    5. **Descriptor population:** Supports conduit items with `extract_and_decouple(...)`, `extract_via_subsumption(...)`, raw pointers, or `.get_address()`, plus optional `validate_chrysalis()` checks. Resolves payload pointer/length from `frame->data`/`frame->payload_length`, `frame->payload`/`frame->length`, or `sizeof(FrameType)`. Writes `tx_desc->addr` (offset from `cached_umem_base_`) and `tx_desc->len` (sets `len = 0` on invalid/null frames to preserve ring alignment).
    6. **Submit & Doorbell:** Calls `xdp_shim::fill_submit(&tx_ring_, count)`, increments `inflight_count_`, and calls `xdp_shim::socket_kick(xsk_)` only if `xdp_shim::fill_needs_wakeup(&tx_ring_)`.

## 3. Integration & Constraints
- **Alignment & Threading:** `alignas(64)` class and `alignas(64) std::size_t inflight_count_` to keep tracking state in L1D. `poll_egress()` must run exclusively on the pinned egress network core.
- **UMEM Offset Invariant:** `PoolType` must support `get_ptr(0)`, `make_raw()`, `value_type`, and `release(...)` (or `release_batch(...)`). All transmitted frame data pointers must reside within the contiguous UMEM region starting at `mem_pool_.get_ptr(0)`.
- **Header:** [`include/slabflux/io/uring_egress_xdp.hpp`](../../../include/slabflux/io/uring_egress_xdp.hpp)
- **Dependencies:** `slabflux/io/xdp_shim.hpp`, `slabflux/core/hot_path_alignment.hpp`, `slabflux/core/memory.hpp`, `slabflux/transport/wire_protocol.hpp`
