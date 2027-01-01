# Foundation: rio_duplex.hpp

**Header:** [`include/slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp)

## 1. Theoretical & Hardware Foundation

- **Registered I/O (RIO) Kernel Bypass Mechanics:** Traditional Windows Winsock I/O pins and unpins user-space buffers per operation. Winsock Registered I/O pre-registers a contiguous virtual memory region once (`RIORegisterBuffer`), allowing the kernel and NIC driver to reuse locked physical pages across completions via dedicated Completion Queues (`RIO_CQ`) and a Request Queue (`RIO_RQ`).
- **Large-Page Backing & Cache-Line Striding:** The buffer pool is allocated via `VirtualAlloc` with `MEM_LARGE_PAGES` (falling back to standard 4 KiB pages if privileges are unavailable) to reduce TLB pressure. Each slot uses a fixed 2048-byte stride (`BUFFER_SIZE = 2048`), partitioned into separate RX and TX regions (`MAX_SLOTS = 64` per direction).
- **Lock-Free Slot Lease State Machine & Doorbell Amortization:** Each RX slot has an `alignas(64) std::atomic<uint32_t>` lease entry (`0` = posted to NIC, `1` = leased to consumer core, `2` = ready for re-arm). On egress, `RIOSend` batches use `RIO_MSG_DONT_NOTIFY` on all requests and `RIO_MSG_DEFER` on all but the final descriptor in a burst to amortize kernel/NIC doorbell overhead.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/rio_duplex.hpp`](../../../include/slabflux/io/rio_duplex.hpp) (Windows-only, `#if defined(_WIN32) || defined(_WIN64)`, namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <typename InboundConduit, typename OutboundConduit> class alignas(64) rio_duplex`:
    - Constants: `BUFFER_SIZE = 2048`, `MAX_SLOTS = 64`, `RX_POOL_OFFSET = 0`, `TX_POOL_OFFSET = BUFFER_SIZE * MAX_SLOTS`, `TOTAL_POOL_SIZE = BUFFER_SIZE * MAX_SLOTS * 2`.
    - Constructor: allocates `buffer_pool_` via `VirtualAlloc`, registers it with `RIORegisterBuffer`, creates `ingress_cq_` and `egress_cq_` (`RIOCreateCompletionQueue`), creates `request_queue_` (`RIOCreateRequestQueue`), and pre-posts `MAX_SLOTS` `RIOReceive` descriptors with `ingress_leases_[i]` initialized to `0`.
    - `poll_ingress(RIO_EXTENSION_FUNCTION_TABLE& rio_table)`: re-arms slots in state `2`, polls `RIODequeueCompletion(ingress_cq_, ...)` (issuing `_mm_pause()` when idle on x86-64), overlays `transport::raw_tcp_frame*` in place on the RX slot, sets `ingress_leases_[slot_idx]` to `1`, packs `core::tagged_pointer::pack(static_cast<uint16_t>(slot_idx), frame)`, and pushes via `ingress_conduit_.push_batch`. Unpushed tail slots are marked `2` for immediate re-arm.
    - `poll_egress(RIO_EXTENSION_FUNCTION_TABLE& rio_table)`: reaps completed TX slots from `egress_cq_` to track `active_inflight_slots`, pops up to `MAX_SLOTS - active_inflight_slots` frames via `egress_conduit_.pop_batch`, copies payload bytes into the TX pool, and submits `RIOSend` with `RIO_MSG_DONT_NOTIFY` (plus `RIO_MSG_DEFER` when `i < read_count - 1`).

## 3. References

1. **Microsoft Corporation**. *Windows Dev Center: Registered I/O (RIO) API Extensions*. (High-speed networking and Completion Queue polling).
