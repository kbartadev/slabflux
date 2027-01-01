# SlabFlux Net: Retransmission & NACK Recovery Flow

## Background & Purpose
- **Why It Exists (The Problem):** Standard reliable-UDP/multicast recovery implementations typically archive outbound frames in mutex-protected containers (`std::deque` or `std::map`) and allocate or copy buffers on each NACK request. Under high message rates, this introduces lock contention, heap allocation jitter, and cache-line bouncing, while naive immediate retransmission amplifies NACK storms and incurs blocking `send()` syscall overhead.
- **What It Is For & Where It Fits:** Combines `retransmission_buffer` (a power-of-two, seqlock-protected sliding-window archive) with `nack_handler` (an adaptive, zero-copy `io_uring` NACK responder) to recover dropped multicast/UDP frames without blocking or allocating on the hot path. Outbound producers archive frames via `retransmission_buffer::insert`, and recovery paths invoke `nack_handler::on_nack_received` using `slabflux::core::sf_node_ctx` horizon bounds and `io_uring_prep_send_zc`.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Headers:** [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp), [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- **Role:** Combines an $O(1)$ seqlock-protected sliding-window frame archive (`retransmission_buffer`) with an adaptive, zero-copy `io_uring` NACK responder (`nack_handler`) to recover dropped multicast/UDP frames without blocking the primary execution manifold or allocating memory on the hot path.

## 2. Data Structures & Memory Layout

### `retransmission_buffer<FrameType, WindowSize>` ([`retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp))
- **Compile-Time Invariant:** `static_assert((WindowSize & (WindowSize - 1)) == 0, ...)` ensures power-of-two bitmasking (`MASK = WindowSize - 1`) and wrap-around continuity.
- **Sentinel:** `static constexpr uint64_t BUSY_SENTINEL = 0xFFFFFFFFFFFFFFFE;`
- **Slot Layout (`struct retrans_slot`):**
  - `FrameType frame;` — Stored payload (requires `frame.sequence_id`).
  - `std::atomic<uint64_t> published_lsn{0xFFFFFFFFFFFFFFFF};` — Seqlock version (`0xFFFFFFFFFFFFFFFF` = empty; `BUSY_SENTINEL` = write in progress).
  - `alignas(64) uint64_t last_sent_tsc{0};` — Cache-line-isolated TSC timestamp for per-LSN squelching.
- **Storage:** `alignas(64) retrans_slot slots_[WindowSize];`

### `nack_request` & `nack_handler<FrameType, Window>` ([`nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp))
- **`struct nack_request`:** `uint64_t missing_lsn;` and `uint32_t requester_id;`.
- **`class nack_handler`:**
  - `retransmission_buffer<FrameType, Window>& buffer_;`
  - `const slabflux::core::sf_node_ctx& context_;`
  - `struct io_uring& ring_;`
  - `int buffer_index_;` (optional registered `io_uring` buffer index, default `-1`)
  - `uint64_t dynamic_squelch_cycles_{300'000};`

## 3. Algorithms & Invariants
1. **Frame Archival (`retransmission_buffer::insert`):**
   - Indexes `slots_[frame.sequence_id & MASK]`.
   - **Monotonicity Guard:** Loads `existing = slot.published_lsn.load(std::memory_order_relaxed)`; if `frame.sequence_id < existing && existing != 0xFFFFFFFFFFFFFFFF`, skips the write so backfill paths cannot overwrite newer frames.
   - **Seqlock Publication:** Stores `BUSY_SENTINEL` (`memory_order_relaxed`), issues `std::atomic_thread_fence(std::memory_order_release)`, copies `slot.frame = frame`, and publishes `frame.sequence_id` with `std::memory_order_release`.
2. **NACK Validation & Adaptive Squelch (`nack_handler::on_nack_received`):**
   - **Overrun Guard:** Returns immediately if `req.missing_lsn >= context_.horizon()`.
   - **Adaptive Squelch:** Reads `now = __rdtsc()`, computes `LSN_distance = context_.horizon() - req.missing_lsn`, clamps it to `1ULL << 40`, and evaluates:
     $$\text{adaptive\_squelch} = \text{dynamic\_squelch\_cycles\_} + (\text{clamped\_dist} \ll 8)$$
   - If `now >= last_sent && now - last_sent < adaptive_squelch`, demotes/prefetches `&last_sent` and returns without retransmitting.
3. **Seqlock Retrieval & Zero-Copy Dispatch:**
   - `buffer_.get(req.missing_lsn)` validates `v1 == lsn` (`memory_order_acquire`), issues `std::atomic_thread_fence(std::memory_order_acquire)`, and verifies `v1 == v2` before returning `&slot.frame` (or `nullptr` if evicted/torn).
   - For bulk recovery, `retransmission_buffer::extract_burst` prefetches `slots_[missing_lsns[i+2] & MASK]` (`_MM_HINT_T0`) two iterations ahead.
   - `nack_handler` acquires an SQE via `io_uring_get_sqe(&ring_)`, prepares `io_uring_prep_send_zc(sqe, client_fd, frame, sizeof(*frame), 0, 0)` (setting `sqe->buf_index` if `buffer_index_ >= 0`), updates `last_sent = now`, applies `_mm_cldemote` (when `__CLDEMOTE__` is defined, else `_mm_prefetch(..., _MM_HINT_T1)`) to `&last_sent` and `frame`, and calls `io_uring_submit(&ring_)` if `(*ring_.sq.kflags) & IORING_SQ_NEED_WAKEUP`.
4. **Submission Barrier (`nack_handler::sync_barrier`):** Calls `io_uring_submit_and_wait(&ring_, 0)` to flush pending retransmissions before buffer modification.

## 4. Public API & Usage
- `retransmission_buffer`: `insert(const FrameType&)`, `get(uint64_t lsn)`, `extract_burst(const uint64_t* missing_lsns, size_t count, const FrameType** out_frames)`, `last_sent(uint64_t lsn)`.
- `nack_handler`: `nack_handler(buf, ctx, ring, buf_idx = -1)`, `sync_barrier() noexcept`, `on_nack_received(const nack_request& req, int client_fd)`.

### Usage Example
```cpp
#include "slabflux/net/retransmission_buffer.hpp"
#include "slabflux/net/nack_handler.hpp"

// Archive outbound frame on producer path:
// retx_buf.insert(outbound_frame);

// Fulfill peer NACK on recovery path:
// handler.on_nack_received(req, client_fd);
```

## 5. Headers & Related Docs
- **Headers:**
  - [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)
  - [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
  - [`include/slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
  - [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
  - [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- **Related Docs:**
  - [Retransmission Buffer Docs](./retransmission_buffer.md)
  - [NACK Handler Docs](./nack_handler.md)
  - [Network Index](./net.index.md)
