# Foundation: retransmission_buffer.hpp

**Header:** [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)

## 1. Theoretical & Hardware Foundation

`retransmission_buffer` implements a fixed-size, power-of-two circular sliding window of recent frames for O(1) LSN lookup and lock-free NACK fulfillment.

1. **Power-of-Two Bitmask Indexing**: `WindowSize` is statically asserted to be a power of two (`(WindowSize & (WindowSize - 1)) == 0`), allowing `lsn & (WindowSize - 1)` indexing without division and preserving index continuity across `2^64` wrap-around.
2. **Seqlock-Style Acquire/Release Protocol**: Each `retrans_slot` pairs `FrameType frame` with `std::atomic<uint64_t> published_lsn` (initialized to `0xFFFFFFFFFFFFFFFF`) and a 64-byte-aligned `last_sent_tsc`.
   - `insert(const FrameType& frame)` enforces monotonicity (ignoring `frame.sequence_id < existing` when `existing != 0xFFFFFFFFFFFFFFFF`), stores `BUSY_SENTINEL` (`0xFFFFFFFFFFFFFFFE`) with a `std::atomic_thread_fence(std::memory_order_release)` before copying `slot.frame = frame`, and publishes `frame.sequence_id` with `std::memory_order_release`.
   - `get(uint64_t lsn)` loads `v1` with `std::memory_order_acquire`, takes `&slot.frame`, issues `std::atomic_thread_fence(std::memory_order_acquire)`, and re-loads `v2` with `std::memory_order_acquire` to verify `v1 == v2`.
3. **Software-Pipelined Burst Extraction**: `extract_burst` prefetches `slots_[missing_lsns[i+2] & MASK]` two iterations ahead with `_mm_prefetch(..., _MM_HINT_T0)` to hide DRAM latency during NACK storms.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)
- **Primary Class:** `slabflux::net::retransmission_buffer<FrameType, WindowSize>`
- **Key Members & Methods:**
  - `BUSY_SENTINEL` (`0xFFFFFFFFFFFFFFFE`), `retrans_slot` (`frame`, `published_lsn`, `alignas(64) last_sent_tsc`), `alignas(64) slots_[WindowSize]`.
  - `last_sent(uint64_t lsn)`: Returns mutable reference to `last_sent_tsc`.
  - `insert(const FrameType& frame)`: Monotonic seqlock-protected write.
  - `get(uint64_t lsn) const`: Optimistic acquire-fenced lookup returning `const FrameType*` or `nullptr`.
  - `extract_burst(const uint64_t* missing_lsns, size_t count, const FrameType** out_frames) const`: Prefetched bulk lookup.

## 3. References

1. Boehm, H.-J. (2005). "Threads cannot be implemented as a library". ACM SIGPLAN Notices. (Memory ordering and SeqLock correctness).
2. Intel Corporation. "Intel 64 and IA-32 Architectures Optimization Reference Manual". (Software prefetching and cache demotion strategies).
3. Floyd, S., et al. (1997). "A Reliable Multicast Framework for Light-weight Sessions and Application Level Framing". IEEE/ACM Transactions on Networking.
